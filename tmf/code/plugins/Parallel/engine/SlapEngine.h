#pragma once

#include "dsp/core/CaptureBuffer.h"
#include "dsp/core/Svf.h"

#include <array>
#include <cmath>
#include <cstdint>

// SLAP : le seul moteur d'effet neuf de PARALLEL (brief §4). Un écho court (55 à 180 ms) qui épaissit et place la voix,
// 100 % wet, sans latence. Trois caractères, fondus l'un dans l'autre sans clic :
//   Clean   : répétition nette et naturelle, juste nettoyée en haut et en bas.
//   Tape    : écho à bande. Enregistrement saturé avec pré-accentuation / désaccentuation (les aigus saturent plus tôt,
//             comme sur une bande), bosse de tête de lecture dans le bas, perte d'aigus à la lecture, wow et flutter
//             légers dont la vitesse suit l'amplitude de la voix.
//   Vintage : bande usée, plus sombre et plus texturée. Saturation asymétrique (harmoniques paires), bosse plus marquée,
//             lecture plus étroite, flutter plus vif avec un léger « scrape » (micro-modulation irrégulière), bruit de
//             modulation qui ne vit QUE sur le signal (silence = silence), et limitation de pente (biais de bande) qui
//             arrondit les fronts.
// Une répétition principale : la réinjection reste faible (6 à 17 %) et filtrée à chaque passage, les répétitions
// suivantes s'éteignent vite. La saturation n'amplifie jamais (gain unité en petit signal), la boucle reste < 1.
//
// Inspirations (idées, aucun code repris) : Airwindows TapeDelay2 et ToTape8 (Chris Johnson, licence MIT) — flutter
// dont la vitesse dépend de l'amplitude du signal, réinjection filtrée, bosse de tête, biais par limitation de pente,
// encodage / décodage d'aigus autour de la saturation. Saturation : tanh avec antialiasing par primitive (ADAA 1er ordre,
// Parker / Zavalishin / Le Bivic, DAFx 2016). Briques Chrysalis réutilisées : CaptureBuffer (ligne, lecture Hermite) et
// Svf (filtres TPT).
class SlapEngine
{
public:
    enum Mode { clean = 0, tape = 1, vintage = 2, numModes = 3 };

    static constexpr float minTimeMs = 55.0f, maxTimeMs = 180.0f;

    void prepare (double newSampleRate, int maxChannels)
    {
        sampleRate = newSampleRate;
        numChannels = juce::jlimit (1, 2, maxChannels);
        const auto maxDelaySeconds = maxTimeMs * 0.001 + maxModulationSeconds + 0.01;
        line.prepare (numChannels, (int) std::ceil (maxDelaySeconds * sampleRate) + 8);

        timeGlide = 1.0f - std::exp (-1.0f / (0.08f * (float) sampleRate));    // TIME : glisse en ~80 ms (pas de clic)
        modeGlide = 1.0f - std::exp (-1.0f / (0.06f * (float) sampleRate));    // changement de mode : fondu ~60 ms
        envAttack = 1.0f - std::exp (-1.0f / (0.001f * (float) sampleRate));
        envRelease = 1.0f - std::exp (-1.0f / (0.04f * (float) sampleRate));
        followerCoeff = 1.0f - std::exp (-1.0f / (0.12f * (float) sampleRate));
        emphasisCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 2500.0f / (float) sampleRate);
        vintageLpCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 4200.0f / (float) sampleRate);
        scrapeCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 45.0f / (float) sampleRate);
        slewScale = (float) (44100.0 / sampleRate);
        reset();
    }

    void reset() noexcept
    {
        line.reset();

        for (auto& c : channels)
            c = {};

        channels[1].seed = 0x85ebca6bu;  // bruits et scrape différents à gauche et à droite

        for (int m = 0; m < numModes; ++m)
            weights[(size_t) m] = targetMode == m ? 1.0f : 0.0f;

        currentDelay = targetTimeMs * 0.001f * (float) sampleRate;
        blend = blendFor (weights);
        updateFilters();
        wowPhase = 0.0f;
        flutterPhase = { 0.0f, 0.31f };
        controlCounter = 0;
    }

    // Réglages (thread audio, avant process). TIME en ms, mode 0..2.
    void setTimeMs (float ms) noexcept { targetTimeMs = juce::jlimit (minTimeMs, maxTimeMs, ms); }
    void setMode (int mode) noexcept { targetMode = juce::jlimit (0, numModes - 1, mode); }

    // Traite en place (100 % wet). Canaux : 1 ou 2.
    void process (float* const* data, int numChans, int numSamples) noexcept
    {
        const auto chans = juce::jmin (numChans, numChannels);
        const auto targetDelay = targetTimeMs * 0.001f * (float) sampleRate;

        for (int i = 0; i < numSamples; ++i)
        {
            // Contrôle (tous les 32 échantillons) : poids des modes et filtres qui en dépendent.
            if (controlCounter == 0)
            {
                bool moving = false;

                for (int m = 0; m < numModes; ++m)
                {
                    const auto goal = targetMode == m ? 1.0f : 0.0f;
                    const auto step = 1.0f - std::pow (1.0f - modeGlide, (float) controlInterval);
                    weights[(size_t) m] += step * (goal - weights[(size_t) m]);
                    moving = moving || std::abs (goal - weights[(size_t) m]) > 1.0e-4f;
                }

                if (moving || ! filtersReady)
                {
                    blend = blendFor (weights);
                    updateFilters();
                }
            }

            controlCounter = (controlCounter + 1) % controlInterval;

            currentDelay += timeGlide * (targetDelay - currentDelay);

            // Niveau de la voix (pour le flutter qui suit l'amplitude et pour le bruit de modulation).
            float inLevel = 0.0f;

            for (int c = 0; c < chans; ++c)
                inLevel = juce::jmax (inLevel, std::abs (data[c][i]));

            follower += followerCoeff * (inLevel - follower);
            const auto drive = juce::jmin (1.0f, follower * 4.0f);

            // Wow lent et flutter plus rapide ; leur vitesse monte avec le niveau (Airwindows TapeDelay2) : irrégulier.
            advance (wowPhase, (0.55f + 0.25f * drive) / (float) sampleRate);

            for (int c = 0; c < chans; ++c)
            {
                auto& ch = channels[(size_t) c];
                advance (flutterPhase[(size_t) c], (7.0f + 2.5f * drive + 0.6f * (float) c) / (float) sampleRate);

                // Scrape : bruit très lent (filtré à 45 Hz), micro-irrégularité de défilement.
                ch.scrape += scrapeCoeff * (noise (ch.seed) - ch.scrape);

                const auto modSeconds = blend.wowMs * 0.001f * sine (wowPhase + 0.17f * (float) c)
                                      + blend.flutterMs * 0.001f * sine (flutterPhase[(size_t) c])
                                      + blend.scrapeMs * 0.001f * ch.scrape * 6.0f;
                const auto readDelay = juce::jmax ((float) CaptureBuffer::minimumHermiteDelay + 1.0f,
                                                   currentDelay + modSeconds * (float) sampleRate
                                                       + (blend.wowMs + blend.flutterMs) * 0.001f * (float) sampleRate);

                // --- Tête de lecture ---------------------------------------------------------------------------------
                auto y = line.readHermite (c, (double) readDelay);

                // Coupe-bas de lecture, bosse de tête (cloche dans le grave), perte d'aigus (gap loss).
                y = ch.lowCut.highPass (y, lowCutCoeffs);
                {
                    float high = 0.0f;
                    const auto low = ch.bump.process (y, bumpCoeffs, high);
                    const auto band = (y - low - high) / bumpCoeffs.k;
                    y += (blend.bumpGain - 1.0f) * bumpCoeffs.k * band;
                }
                y = ch.gapLoss.lowPass (y, gapCoeffs);

                // Vintage : pente supplémentaire (lecture plus étroite).
                ch.vintageLp += vintageLpCoeff * (y - ch.vintageLp);
                y += blend.darken * (ch.vintageLp - y);

                // Biais de bande : limitation de pente (arrondit les fronts, grain doux). Neutre en Clean / Tape.
                if (blend.slew > 0.0f)
                {
                    const auto maxStep = (0.2f - 0.15f * blend.slew) * slewScale;
                    const auto delta = juce::jlimit (-maxStep, maxStep, y - ch.slewState);
                    ch.slewState += delta;
                    y += blend.slew * (ch.slewState - y);
                }
                else
                {
                    ch.slewState = y;
                }

                // Bruit de modulation : présent seulement quand le signal est là (suit l'enveloppe de l'écho).
                const auto level = std::abs (y);
                ch.env += (level > ch.env ? envAttack : envRelease) * (level - ch.env);
                ch.hiss += 0.35f * (noise (ch.seed) - ch.hiss);  // bruit adouci (pas de sifflement aigu)
                y += blend.grain * ch.env * ch.hiss;

                const auto echo = y * blend.outputGain;

                // --- Tête d'enregistrement ---------------------------------------------------------------------------
                // Entrée + réinjection faible, pré-accentuation, saturation (gain unité en petit signal), désaccentuation.
                auto rec = data[c][i] + blend.feedback * y;

                ch.preLp += emphasisCoeff * (rec - ch.preLp);
                rec += blend.emphasis * (rec - ch.preLp);

                rec = saturate (ch, rec);

                ch.postLp += emphasisCoeff * (rec - ch.postLp);
                rec -= (blend.emphasis / (1.0f + blend.emphasis)) * (rec - ch.postLp);

                line.write (c, rec);
                data[c][i] = echo;
            }

            // Mono -> rien d'autre à faire ; la ligne avance une fois par échantillon pour tous les canaux.
            line.advance();
        }

        // Garde-fou : un NaN / Inf (entrée corrompue) ne doit jamais rester dans la boucle.
        for (int c = 0; c < chans; ++c)
            for (int i = 0; i < numSamples; ++i)
                if (! std::isfinite (data[c][i]))
                {
                    reset();

                    for (int cc = 0; cc < chans; ++cc)
                        juce::FloatVectorOperations::clear (data[cc], numSamples);

                    return;
                }
    }

    // Valeurs internes, exposées pour les tests.
    struct Blend
    {
        float lowCutHz, highCutHz, bumpHz, bumpGain, darken, slew, grain, feedback, emphasis, drive, bias, satAmount,
              wowMs, flutterMs, scrapeMs, outputGain;
    };

    static Blend modeSettings (int mode) noexcept
    {
        //                    lowCut  highCut  bumpHz bumpG  darken slew  grain  fb     emph  drive bias  sat   wow    flutter scrape out
        static constexpr Blend table[numModes] {
            /* Clean   */ {  75.0f, 13000.0f, 110.0f, 1.0f,  0.0f, 0.0f, 0.0f,  0.06f, 0.0f, 1.0f, 0.0f,  0.0f, 0.0f,  0.0f,   0.0f,  1.0f  },
            /* Tape    */ {  60.0f,  4300.0f, 105.0f, 1.4f,  0.0f, 0.0f, 0.012f, 0.12f, 1.0f, 1.9f, 0.05f, 1.0f, 0.22f, 0.030f, 0.0f,  1.10f },
            /* Vintage */ {  90.0f,  3000.0f, 125.0f, 1.6f,  0.7f, 0.6f, 0.05f, 0.17f, 1.5f, 3.0f, 0.18f, 1.0f, 0.55f, 0.050f, 0.012f, 1.30f },
        };

        return table[juce::jlimit (0, numModes - 1, mode)];
    }

    int getLatencySamples() const noexcept { return 0; }
    float getCurrentDelayMs() const noexcept { return currentDelay * 1000.0f / (float) sampleRate; }

private:
    static constexpr int controlInterval = 32;
    static constexpr double maxModulationSeconds = 0.003;

    struct Channel
    {
        Svf lowCut, bump, gapLoss;
        float vintageLp = 0.0f, slewState = 0.0f, env = 0.0f, hiss = 0.0f, scrape = 0.0f;
        float preLp = 0.0f, postLp = 0.0f;
        float satPrev = 0.0f, satPrevF = 0.0f;  // ADAA : entrée et primitive précédentes
        bool satPrimed = false;
        std::uint32_t seed = 0x9e3779b9u;
    };

    static Blend blendFor (const std::array<float, numModes>& w) noexcept
    {
        Blend b {};
        auto* out = reinterpret_cast<float*> (&b);
        constexpr int fields = (int) (sizeof (Blend) / sizeof (float));

        for (int m = 0; m < numModes; ++m)
        {
            const auto s = modeSettings (m);
            const auto* in = reinterpret_cast<const float*> (&s);

            for (int f = 0; f < fields; ++f)
                out[f] += w[(size_t) m] * in[f];
        }

        return b;
    }

    void updateFilters() noexcept
    {
        lowCutCoeffs = Svf::coeffs (blend.lowCutHz, sampleRate);
        bumpCoeffs = Svf::coeffs (blend.bumpHz, sampleRate, 1.1f);
        gapCoeffs = Svf::coeffs (blend.highCutHz, sampleRate, 0.62f);
        filtersReady = true;
    }

    // Saturation de la tête d'enregistrement : tanh (asymétrique avec le biais), ADAA 1er ordre, gain unité en petit
    // signal, mêlée selon satAmount (0 en Clean : signal intact).
    float saturate (Channel& ch, float x) noexcept
    {
        if (blend.satAmount <= 1.0e-4f)
        {
            ch.satPrimed = false;
            return x;
        }

        const auto k = juce::jmax (1.0f, blend.drive), b = blend.bias;
        const auto u = k * x;
        const auto tb = std::tanh (b);
        const auto primitive = [b, tb] (float v) { return logCosh (v + b) - v * tb; };
        const auto F = primitive (u);
        float shaped;

        if (! ch.satPrimed)
        {
            shaped = std::tanh (u + b) - tb;
            ch.satPrimed = true;
        }
        else
        {
            const auto du = u - ch.satPrev;
            shaped = std::abs (du) > 1.0e-4f ? (F - ch.satPrevF) / du
                                             : std::tanh (0.5f * (u + ch.satPrev) + b) - tb;
        }

        ch.satPrev = u;
        ch.satPrevF = F;

        // Pente à l'origine de tanh(u + b) - tanh(b) : 1 - tanh²(b). On la compense : petit signal = gain unité.
        const auto y = shaped / (k * (1.0f - tb * tb));
        return x + blend.satAmount * (y - x);
    }

    static float logCosh (float v) noexcept
    {
        const auto a = std::abs (v);
        return a + std::log1p (std::exp (-2.0f * a)) - 0.69314718f;
    }

    static float sine (float phase) noexcept { return std::sin (juce::MathConstants<float>::twoPi * phase); }

    static void advance (float& phase, float step) noexcept
    {
        phase += step;
        phase -= std::floor (phase);
    }

    // Bruit blanc -1..1 (xorshift, sans allocation ni état global).
    static float noise (std::uint32_t& s) noexcept
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return (float) (s >> 8) * (2.0f / 16777216.0f) - 1.0f;
    }

    double sampleRate = 48000.0;
    int numChannels = 2;
    CaptureBuffer line;
    std::array<Channel, 2> channels {};
    std::array<float, numModes> weights { 1.0f, 0.0f, 0.0f };
    Blend blend = modeSettings (clean);
    Svf::Coeffs lowCutCoeffs, bumpCoeffs, gapCoeffs;
    bool filtersReady = false;

    float targetTimeMs = 95.0f, currentDelay = 0.0f;
    int targetMode = clean;
    float timeGlide = 0.001f, modeGlide = 0.001f, envAttack = 0.1f, envRelease = 0.001f, followerCoeff = 0.001f;
    float emphasisCoeff = 0.3f, vintageLpCoeff = 0.5f, scrapeCoeff = 0.005f, slewScale = 1.0f;
    float follower = 0.0f, wowPhase = 0.0f;
    std::array<float, 2> flutterPhase { 0.0f, 0.31f };
    int controlCounter = 0;
};
