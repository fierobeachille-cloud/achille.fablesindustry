#pragma once

#include "../DspUtils.h"

#include <juce_core/juce_core.h>

#include <array>
#include <vector>

// Réverbération à réseau de lignes rebouclées (FDN, Jot 1991) sur 8 canaux, écrite à partir de la théorie publiée
// (Signalsmith, « Let's Write A Reverb » : l'article, pas son code, qui n'a pas de licence affichée).
//   entrée stéréo -> pré-délai -> 8 canaux -> diffuseur (4 étapes : retards, inversions de polarité, Hadamard)
//   -> 8 lignes rebouclées par une matrice de Householder, amorties (passe-bas une pôle) et modulées
//   -> sortie : lignes paires à gauche, impaires à droite (décorrélées), plus les premières réflexions (diffuseur).
// Shimmer : la somme des lignes passe par un transpositeur à l'octave (deux têtes de lecture en fondu) et revient
// dans le réseau. Freeze : gain de boucle 1, plus d'amortissement ni d'entrée, la queue tient.
// Stabilité : Householder et Hadamard sont orthogonaux, l'interpolation linéaire et le passe-bas n'amplifient jamais,
// le chemin Shimmer n'apporte jamais plus d'énergie que la boucle (contrôle de gain), et un limiteur doux borne
// chaque retour (|x| < 2) : rien ne peut s'emballer, même Freeze et Shimmer à fond.
// Traitement par paquets de 32 échantillons (plus courts que la plus courte des lignes rebouclées) : lectures en blocs
// contigus et matrices appliquées sur des tableaux, que le compilateur vectorise. Tout est alloué dans prepare().
class ReverbNetwork
{
public:
    static constexpr int channels = 8;
    static constexpr int diffuserSteps = 4;
    static constexpr int maxChunk = 32;
    static constexpr double maxRoomSeconds = 0.25;      // Room 100 % + macro Size à fond (v12)
    static constexpr double minRoomSeconds = 0.012;     // Room 0 %
    static constexpr double maxPreDelaySeconds = 0.25;
    static constexpr double maxModulationSeconds = 0.0025;  // Modulation 100 % : ± 2,5 ms
    static constexpr double shimmerWindowSeconds = 0.08;
    static constexpr double preDelayFadeSeconds = 0.05;
    // Shimmer 100 % : rotation de 30 degrés (un quart de l'énergie passe à l'octave à chaque tour de boucle). Plus,
    // et la queue grimperait d'une octave tous les 50 ms : un sifflement, plus une reverb.
    static constexpr float maxShimmerTurns = 30.0f / 360.0f;

    // Réglages de contrôle (déjà lissés), posés au plus une fois par paquet.
    struct Control
    {
        float roomSeconds = 0.04f;    // taille : longueur moyenne des lignes
        float decaySeconds = 2.5f;    // RT60 : temps pour perdre 60 dB
        float dampingHz = 8000.0f;    // passe-bas d'entrée et d'amortissement (aigus qui meurent plus vite)
        float modulation = 0.2f;      // 0..1
    };

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        const auto sr = sampleRate;

        for (auto& line : preDelay)
            line.prepare ((int) std::ceil (maxPreDelaySeconds * sr) + 4);

        // Diffuseur : l'étape k couvre 2^k / 15 de 0,75 x Room (les étapes doublent, la somme vaut 0,75 x Room).
        for (int k = 0; k < diffuserSteps; ++k)
            for (auto& line : diffuser[(size_t) k])
                line.prepare ((int) std::ceil (maxRoomSeconds * 0.75 * (double) (1 << k) / 15.0 * sr) + 4);

        for (auto& line : loop)
            line.prepare ((int) std::ceil ((maxRoomSeconds * 2.0 + maxModulationSeconds) * sr) + 4);

        shifterLine.prepare ((int) std::ceil (shimmerWindowSeconds * sr) + 8);
        energyCoeff = 1.0f - std::exp (-1.0f / (0.05f * (float) sr));
        shimmerWindow = (float) (shimmerWindowSeconds * sr);
        preDelayFadeStep = (float) (1.0 / (preDelayFadeSeconds * sr));

        // Phases et vitesses des LFO : réparties, jamais deux lignes ensemble.
        for (int i = 0; i < channels; ++i)
        {
            lfoRate[(size_t) i] = (0.25f + 0.55f * (float) i / (float) (channels - 1)) / (float) sr;
            lfoStart[(size_t) i] = (float) i / (float) channels;
        }

        reset();
    }

    void reset() noexcept
    {
        for (auto& line : preDelay)
            line.clear();

        for (auto& step : diffuser)
            for (auto& line : step)
                line.clear();

        for (auto& line : loop)
            line.clear();

        shifterLine.clear();
        damped.fill (0.0f);
        inputLowPass = { 0.0f, 0.0f };
        loopEnergy = shimmerEnergy = 0.0f;
        shifterPhase = 0.0f;
        lfoPhase = lfoStart;
        lfoValue.fill (0.0f);
        preDelayCurrent = preDelayNext = preDelayTarget;
        preDelayFading = false;
    }

    // Pré-délai (secondes). Un changement passe par un fondu de 50 ms entre l'ancienne et la nouvelle lecture :
    // pas de glissé de hauteur, pas de clic.
    void setPreDelay (float seconds) noexcept
    {
        preDelayTarget = juce::jlimit (0.0f, (float) (maxPreDelaySeconds * sampleRate), seconds * (float) sampleRate);
    }

    // Recalcule les longueurs, gains et coefficients (taux de contrôle). glide : les longueurs rejoignent les nouvelles
    // valeurs pendant le paquet suivant, échantillon par échantillon (sinon la lecture sauterait : clic).
    void setControl (const Control& c, bool glide = true) noexcept
    {
        const auto sr = (float) sampleRate;
        const auto room = juce::jlimit ((float) minRoomSeconds, (float) maxRoomSeconds, c.roomSeconds) * sr;

        for (int k = 0; k < diffuserSteps; ++k)
        {
            const auto range = room * 0.75f * (float) (1 << k) / 15.0f;

            for (int j = 0; j < channels; ++j)
            {
                diffuserGoal[(size_t) k][(size_t) j] = juce::jmax (1.0f, range * spread (j, k));
            }
        }

        // Lignes rebouclées entre 1 et 2 fois Room (espacement exponentiel, légèrement irrégulier).
        const auto decay = juce::jmax (0.05f, c.decaySeconds);

        for (int i = 0; i < channels; ++i)
        {
            const auto length = room * std::exp2 (((float) i + spread (i, 7) - 0.5f) / (float) channels);
            loopGoal[(size_t) i] = length;
            loopGain[(size_t) i] = std::pow (10.0f, -3.0f * length / (decay * sr));  // -60 dB en « decay » secondes
        }

        dampingCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * juce::jlimit (200.0f, 0.45f * sr, c.dampingHz) / sr);
        modulationDepth = juce::jlimit (0.0f, 1.0f, c.modulation) * (float) maxModulationSeconds * sr;

        // Le niveau de la queue monte avec la durée : on en compense la moitié (en dB), pour qu'un réglage plus long
        // reste plus ample sans sauter de 14 dB.
        auto meanGain = 0.0f;

        for (auto g : loopGain)
            meanGain += g / (float) channels;

        outputScale = 0.6f * std::sqrt (std::sqrt (juce::jmax (1.0e-4f, 1.0f - meanGain * meanGain)));
        lengthsMoving = glide && (diffuserGoal != diffuserNow || loopGoal != loopNow);

        if (! glide)
        {
            diffuserNow = diffuserGoal;
            loopNow = loopGoal;
        }
    }

    // Un paquet de n <= maxChunk échantillons. diffusion, early, shimmer, freeze : 0..1, lissés par l'appelant.
    void processChunk (const float* inL, const float* inR, float* outL, float* outR, int n,
                       float diffusion, float early, float shimmer, float freeze) noexcept
    {
        jassert (n > 0 && n <= maxChunk);
        using Block = std::array<float, maxChunk>;

        // --- Pré-délai (fondu entre deux lectures quand il change), puis passe-bas d'entrée.
        const int preStart = preDelay[0].pos;
        preDelay[0].write (inL, n);
        preDelay[1].write (inR, n);
        const auto inputGain = 1.0f - freeze;
        std::array<Block, 2> input;

        for (int t = 0; t < n; ++t)
        {
            if (preDelayFading)
            {
                preDelayFade += preDelayFadeStep;

                if (preDelayFade >= 1.0f)
                {
                    preDelayFading = false;
                    preDelayCurrent = preDelayNext;
                }
            }

            if (! preDelayFading && std::abs (preDelayTarget - preDelayCurrent) > 0.5f)
            {
                preDelayNext = preDelayTarget;
                preDelayFade = 0.0f;
                preDelayFading = true;
            }

            const auto oldGain = preDelayFading ? DspUtils::fastSin2Pi (0.25f * preDelayFade + 0.25f) : 1.0f;
            const auto newGain = preDelayFading ? DspUtils::fastSin2Pi (0.25f * preDelayFade) : 0.0f;

            for (int c = 0; c < 2; ++c)
            {
                auto delayed = oldGain * preDelay[(size_t) c].readMasked (preStart + t, preDelayCurrent);

                if (preDelayFading)
                    delayed += newGain * preDelay[(size_t) c].readMasked (preStart + t, preDelayNext);

                auto& state = inputLowPass[(size_t) c];
                state += dampingCoeff * (delayed * inputGain - state);
                input[(size_t) c][(size_t) t] = state;
            }
        }

        // --- 8 canaux : gauche sur les pairs, droite sur les impairs, polarités alternées.
        std::array<Block, channels> x, d, h;

        for (int j = 0; j < channels; ++j)
        {
            const auto sign = (j & 2) != 0 ? -1.0f : 1.0f;

            for (int t = 0; t < n; ++t)
                x[(size_t) j][(size_t) t] = sign * input[(size_t) (j & 1)][(size_t) t];
        }

        // --- Diffuseur : chaque étape retarde chaque canal d'une durée différente, inverse certaines polarités et
        // mélange tout (Hadamard). Diffusion 0 = retards seuls (échos distincts), 1 = mélange complet (dense).
        for (int k = 0; k < diffuserSteps; ++k)
        {
            for (int j = 0; j < channels; ++j)
            {
                auto& line = diffuser[(size_t) k][(size_t) j];
                const int start = line.pos;
                line.write (x[(size_t) j].data(), n);
                const auto from = diffuserNow[(size_t) k][(size_t) j];

                if (lengthsMoving)
                    line.readRamped (start, from, diffuserGoal[(size_t) k][(size_t) j], flip (j, k), d[(size_t) j].data(), n);
                else
                    line.readBlock (start, (int) from, from - (float) (int) from, flip (j, k), d[(size_t) j].data(), n);
            }

            h = d;
            hadamard (h, n);

            for (int j = 0; j < channels; ++j)
                for (int t = 0; t < n; ++t)
                    x[(size_t) j][(size_t) t] = d[(size_t) j][(size_t) t] + diffusion * (h[(size_t) j][(size_t) t] - d[(size_t) j][(size_t) t]);
        }

        // --- Lignes rebouclées : lecture modulée (lus avant d'écrire : le paquet est plus court que chaque ligne).
        // Modulation lente (moins de 1 Hz) : un point par paquet, rampe linéaire entre deux points.
        std::array<Block, channels>& y = d;
        Block sum {};

        for (int i = 0; i < channels; ++i)
        {
            DspUtils::advancePhase (lfoPhase[(size_t) i], lfoRate[(size_t) i] * (float) n);
            const auto next = modulationDepth * DspUtils::fastSin2Pi (lfoPhase[(size_t) i]);
            const auto start = loopNow[(size_t) i] + lfoValue[(size_t) i];
            const auto step = (loopGoal[(size_t) i] + next - start) / (float) n;
            loop[(size_t) i].readModulated (start + step, step, y[(size_t) i].data(), n);
            lfoValue[(size_t) i] = next;

            for (int t = 0; t < n; ++t)
                sum[(size_t) t] += y[(size_t) i][(size_t) t];
        }

        // --- Householder puis amortissement (passe-bas une pôle). Freeze : plus d'amortissement.
        const auto damping = dampingCoeff + freeze * (1.0f - dampingCoeff);
        std::array<Block, channels>& z = h;

        for (int i = 0; i < channels; ++i)
        {
            auto state = damped[(size_t) i];

            for (int t = 0; t < n; ++t)
            {
                state += damping * ((y[(size_t) i][(size_t) t] - 0.25f * sum[(size_t) t]) - state);
                z[(size_t) i][(size_t) t] = state;
            }

            damped[(size_t) i] = state;
        }

        // --- Shimmer : la somme des lignes passe à l'octave au-dessus et revient dans chaque ligne. Rotation à
        // puissance constante entre la boucle directe (cos) et la boucle transposée (sin) : la queue garde sa durée.
        // Un contrôle de gain (50 ms) ramène l'énergie du chemin transposé à celle de la boucle, jamais au-dessus.
        const auto angle = shimmer * (1.0f - freeze) * maxShimmerTurns;
        const auto direct = angle > 0.0f ? DspUtils::fastSin2Pi (angle + 0.25f) : 1.0f;
        const auto transposed = angle > 0.0f ? DspUtils::fastSin2Pi (angle) : 0.0f;
        Block shimmerIn {};

        // Shimmer à zéro (le cas courant) : rien à faire ; la ligne du transpositeur se remplit en 80 ms au retour,
        // pendant que son gain remonte depuis zéro.
        for (int t = 0; t < n && angle > 0.0f; ++t)
        {
            auto zSum = 0.0f, zEnergy = 0.0f;

            for (int i = 0; i < channels; ++i)
            {
                const auto value = z[(size_t) i][(size_t) t];
                zSum += value;
                zEnergy += value * value;
            }

            shifterLine.write (&zSum, 1);

            {
                const auto shifted = invSqrtChannels * shiftOctaveUp();
                loopEnergy += energyCoeff * (zEnergy - loopEnergy);
                shimmerEnergy += energyCoeff * ((float) channels * shifted * shifted - shimmerEnergy);
                const auto gain = shimmerEnergy > loopEnergy ? std::sqrt (loopEnergy / shimmerEnergy) : 1.0f;
                shimmerIn[(size_t) t] = transposed * gain * shifted;
            }
        }

        // --- Retour dans les lignes : gain de décroissance (1 en Freeze), limiteur doux, entrée du diffuseur.
        for (int i = 0; i < channels; ++i)
        {
            const auto g = loopGain[(size_t) i] + freeze * (1.0f - loopGain[(size_t) i]);
            const auto gDirect = g * direct;
            const auto gShimmer = (i & 1) != 0 ? -g : g;
            auto& feedback = z[(size_t) i];
            auto peak = 0.0f;

            for (int t = 0; t < n; ++t)
            {
                feedback[(size_t) t] = gDirect * feedback[(size_t) t] + gShimmer * shimmerIn[(size_t) t];
                peak = juce::jmax (peak, std::abs (feedback[(size_t) t]));
            }

            // Limiteur doux : seulement si un retour dépasse 1 (jamais en usage normal).
            if (peak > 1.0f)
                for (int t = 0; t < n; ++t)
                    feedback[(size_t) t] = softLimit (feedback[(size_t) t]);

            for (int t = 0; t < n; ++t)
                feedback[(size_t) t] += inputGain * x[(size_t) i][(size_t) t];

            loop[(size_t) i].write (feedback.data(), n);
        }

        if (lengthsMoving)
        {
            diffuserNow = diffuserGoal;
            loopNow = loopGoal;
            lengthsMoving = false;
        }

        // --- Sortie : lignes paires à gauche, impaires à droite ; premières réflexions = sortie du diffuseur.
        const auto earlyGain = 0.25f * early, lateGain = 0.5f * outputScale;

        for (int t = 0; t < n; ++t)
        {
            const auto lateL = y[0][(size_t) t] - y[2][(size_t) t] + y[4][(size_t) t] - y[6][(size_t) t];
            const auto lateR = y[1][(size_t) t] - y[3][(size_t) t] + y[5][(size_t) t] - y[7][(size_t) t];
            const auto earlyL = x[0][(size_t) t] + x[2][(size_t) t] - x[4][(size_t) t] - x[6][(size_t) t];
            const auto earlyR = x[1][(size_t) t] + x[3][(size_t) t] - x[5][(size_t) t] - x[7][(size_t) t];
            outL[t] = lateGain * lateL + earlyGain * earlyL;
            outR[t] = lateGain * lateR + earlyGain * earlyR;
        }
    }

private:
    // Ligne à retard « miroir » : chaque échantillon est écrit deux fois (i et i + size), ce qui permet de lire un
    // paquet entier d'un seul tenant, sans masque. Lecture linéaire : n'amplifie jamais, sûre dans une boucle.
    struct Line
    {
        std::vector<float> data;
        int size = 0, mask = 0, pos = 0;  // pos : index de la prochaine écriture

        void prepare (int minimumLength)
        {
            size = juce::nextPowerOfTwo (juce::jmax (4, minimumLength + maxChunk + 2));
            data.assign ((size_t) (2 * size), 0.0f);
            mask = size - 1;
            pos = 0;
        }

        void clear() noexcept
        {
            std::fill (data.begin(), data.end(), 0.0f);
            pos = 0;
        }

        void write (const float* source, int n) noexcept
        {
            for (int t = 0; t < n; ++t)
            {
                data[(size_t) pos] = data[(size_t) (pos + size)] = source[t];
                pos = (pos + 1) & mask;
            }
        }

        // Après l'écriture d'un paquet commencé à « start » : le paquet retardé de whole + frac (>= 1), multiplié par
        // gain. Lecture contiguë (vectorisable).
        void readBlock (int start, int whole, float frac, float gain, float* destination, int n) const noexcept
        {
            const auto* older = data.data() + ((start - whole - 1) & mask);
            const auto* newer = older + 1;

            for (int t = 0; t < n; ++t)
                destination[t] = gain * (newer[t] + frac * (older[t] - newer[t]));
        }

        // Avant l'écriture du paquet : retard de « delay » (fractionnaire) pour le premier échantillon, qui varie de
        // « step » par échantillon. Le retard doit dépasser la longueur du paquet.
        void readModulated (float delay, float step, float* destination, int n) const noexcept
        {
            // L'échantillon t du paquet est à l'index pos + t ; + size : on reste dans la copie miroir, sans masque.
            const auto* base = data.data() + pos + size;

            for (int t = 0; t < n; ++t)
            {
                const auto d = juce::jlimit ((float) (t + 2), (float) (size - 2), delay + step * (float) t);
                const auto whole = (int) d;
                const auto frac = d - (float) whole;
                const auto* newer = base + t - whole;
                destination[t] = newer[0] + frac * (newer[-1] - newer[0]);
            }
        }

        // Comme readBlock, mais le retard passe de « from » à « to » au fil du paquet (glissé de Room).
        void readRamped (int start, float from, float to, float gain, float* destination, int n) const noexcept
        {
            const auto step = (to - from) / (float) n;

            for (int t = 0; t < n; ++t)
            {
                const auto delay = from + step * (float) (t + 1);
                const auto whole = (int) delay;
                const auto frac = delay - (float) whole;
                const auto newer = data[(size_t) ((start + t - whole) & mask)];
                const auto older = data[(size_t) ((start + t - whole - 1) & mask)];
                destination[t] = gain * (newer + frac * (older - newer));
            }
        }

        // Valeur écrite « delay » échantillons avant l'index « reference » (masque : n'importe où dans la ligne).
        float readMasked (int reference, float delay) const noexcept
        {
            const auto whole = (int) delay;
            const auto frac = delay - (float) whole;
            const auto newer = data[(size_t) ((reference - whole) & mask)];
            const auto older = data[(size_t) ((reference - whole - 1) & mask)];
            return newer + frac * (older - newer);
        }
    };

    // Transpositeur à l'octave : deux têtes qui se rapprochent de l'écriture deux fois plus vite que le temps,
    // en fondu sinus / cosinus (puissance constante), fenêtre de 80 ms.
    float shiftOctaveUp() noexcept
    {
        shifterPhase += 1.0f / shimmerWindow;
        shifterPhase -= std::floor (shifterPhase);
        const auto other = shifterPhase + 0.5f - std::floor (shifterPhase + 0.5f);
        const auto latest = (shifterLine.pos - 1) & shifterLine.mask;
        auto head = [this, latest] (float phase)
        {
            return DspUtils::fastSin2Pi (0.5f * phase) * shifterLine.readMasked (latest, 2.0f + shimmerWindow * (1.0f - phase));
        };
        return head (shifterPhase) + head (other);
    }

    // Identité sous 1, puis courbe douce jusqu'à 2 (continue, pente 1 au raccord) : borne de sécurité de la boucle.
    static float softLimit (float x) noexcept
    {
        const auto magnitude = std::abs (x);
        const auto over = juce::jmax (0.0f, magnitude - 1.0f);
        return std::copysign (juce::jmin (magnitude, 1.0f) + over / (1.0f + over), x);
    }

    // Hadamard 8 x 8 normalisée, appliquée à chaque échantillon du paquet (papillons sur des tableaux).
    static void hadamard (std::array<std::array<float, maxChunk>, channels>& v, int n) noexcept
    {
        for (int width = 1; width < channels; width *= 2)
            for (int i = 0; i < channels; i += 2 * width)
                for (int j = i; j < i + width; ++j)
                {
                    auto& a = v[(size_t) j];
                    auto& b = v[(size_t) (j + width)];

                    for (int t = 0; t < n; ++t)
                    {
                        const auto sum = a[(size_t) t] + b[(size_t) t];
                        b[(size_t) t] = a[(size_t) t] - b[(size_t) t];
                        a[(size_t) t] = sum;
                    }
                }

        for (auto& row : v)
            for (int t = 0; t < n; ++t)
                row[(size_t) t] *= invSqrtChannels;
    }

    // Position d'un canal dans sa plage (0..1), répartie puis décalée au nombre d'or : pas de nombres magiques,
    // pas deux retards égaux.
    static float spread (int channel, int step) noexcept
    {
        const auto golden = 0.61803398875f * (float) ((channel + 1) * (step + 3));
        const auto jitter = golden - std::floor (golden) - 0.5f;
        return ((float) channel + 0.5f + 0.6f * jitter) / (float) channels;
    }

    static float flip (int channel, int step) noexcept { return ((channel * 3 + step * 5) % 4) < 2 ? 1.0f : -1.0f; }

    static constexpr float invSqrtChannels = 0.35355339059f;

    double sampleRate = 44100.0;
    std::array<Line, 2> preDelay;
    std::array<std::array<Line, channels>, diffuserSteps> diffuser;
    std::array<Line, channels> loop;
    Line shifterLine;

    std::array<std::array<float, channels>, diffuserSteps> diffuserNow {}, diffuserGoal {};
    std::array<float, channels> loopNow {}, loopGoal {};
    bool lengthsMoving = false;
    std::array<float, channels> loopGain {}, damped {}, lfoPhase {}, lfoStart {}, lfoRate {}, lfoValue {};
    std::array<float, 2> inputLowPass {};
    float preDelayTarget = 0.0f, preDelayCurrent = 0.0f, preDelayNext = 0.0f, preDelayFade = 0.0f, preDelayFadeStep = 0.01f;
    bool preDelayFading = false;
    float dampingCoeff = 1.0f, modulationDepth = 0.0f, outputScale = 0.5f;
    float shimmerWindow = 1.0f, shifterPhase = 0.0f;
    float energyCoeff = 0.001f, loopEnergy = 0.0f, shimmerEnergy = 0.0f;
};
