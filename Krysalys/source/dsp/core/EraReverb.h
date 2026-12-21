#pragma once

#include "../DspUtils.h"

#include <juce_core/juce_core.h>

#include <array>
#include <cmath>
#include <vector>

// Réverbérations d'époque, reprises de Reflekt (suite The Mix x Fables, notre code) et rendues commandables par le module
// Reverb du rack :
//  - Plate : réservoir en huit de J. Dattorro (« Effect Design, Part 1 », JAES 1997), réécrit depuis l'article ;
//  - Hall, Cloud : réseau de 8 lignes, matrice de Householder, modulation aléatoire lissée par ligne (pas de sinus, donc pas
//    de battement audible sur les longues queues) et déclin en trois bandes (grave < 250 Hz, médium, aigu > 4 kHz).
// Époque : 1978 (bande étroite à 9 kHz, grain des premiers convertisseurs), 1986 (12,5 kHz, chorus marqué), Now (pleine bande).
// Gains de boucle toujours sous 1 : jamais d'auto-oscillation. Tout est alloué dans prepare() ; aucune latence.
class EraReverb
{
public:
    enum class Space { plate = 0, hall, cloud };
    enum class Era { y1978 = 0, y1986, now };

    struct Settings
    {
        Space space = Space::plate;
        Era era = Era::now;
        float decaySeconds = 2.5f;   // RT60 du médium
        float lowDecay = 1.0f;       // x decaySeconds, grave
        float highDecay = 0.5f;      // x decaySeconds, aigu
        float size = 0.6f;           // 0..1
        float modulation = 0.3f;     // 0..1
        float preDelaySeconds = 0.0f;
        bool freeze = false;
    };

    static constexpr double maxPreDelaySeconds = 0.25;

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        const auto sr = sampleRate;
        preDelay.prepare ((int) (maxPreDelaySeconds * sr) + 8);

        for (auto& d : inputDiffusers)
            d.line.prepare ((int) (0.0127 * 1.5 * sr) + 8);

        for (size_t i = 0; i < lines.size(); ++i)
        {
            baseLength[i] = networkMs[i] * 0.001f * (float) sr;
            lines[i].prepare ((int) (baseLength[i] * maxNetworkScale) + (int) (0.006 * sr) + 8);
        }

        lowCoeff = onePole (250.0f);
        highCoeff = onePole (4000.0f);
        modulationCoeff = (float) (1.0 / (0.25 * sr));
        sizeCoeff = (float) (1.0 / (0.25 * sr));

        const auto scale = sr / plateRate * 1.35;
        auto length = [scale, sr] (int n) { return (int) (n * scale + 0.004 * sr) + 8; };
        const int tank[] { 4453, 3720, 4217, 3163 }, allpass[] { 672, 1800, 908, 2656 }, input[] { 142, 107, 379, 277 };

        for (size_t i = 0; i < 4; ++i)
        {
            plateLine[i].prepare (length (tank[i]));
            plateAllpass[i].line.prepare (length (allpass[i]));
            plateInput[i].line.prepare (length (input[i]));
        }

        reset();
    }

    void reset() noexcept
    {
        preDelay.clear();

        for (auto* group : { &inputDiffusers, &plateAllpass, &plateInput })
            for (auto& ap : *group)
                ap.line.clear();

        for (auto& l : lines)
            l.clear();

        for (auto& l : plateLine)
            l.clear();

        lowState = highState = modValue = modTarget = {};
        modCounter = {};
        plateBandwidth = plateDampA = plateDampB = plateReturn = 0.0f;
        plateLowA = plateLowB = 0.0f;
        eraState = {};
        phaseA = phaseB = 0.0f;
        seed = 0x5eed;
        sizeNow = -1.0f;
        preDelayNow = -1.0f;
        levelNow = -1.0f;
        depthNow = -1.0f;
    }

    // n échantillons, réverbération seule. outL / outR peuvent être inL / inR.
    void process (const float* inL, const float* inR, float* outL, float* outR, int n, const Settings& s) noexcept
    {
        const auto sr = (float) sampleRate;
        const auto sizeGoal = juce::jlimit (0.0f, 1.0f, s.size);
        const auto preGoal = juce::jlimit (0.0f, (float) maxPreDelaySeconds, s.preDelaySeconds) * sr;

        if (sizeNow < 0.0f)
        {
            sizeNow = sizeGoal;
            preDelayNow = preGoal;
        }

        const auto depthMs = (s.era == Era::y1978 ? 0.3f : s.era == Era::y1986 ? 1.1f : 0.6f)
                           * juce::jlimit (0.0f, 1.0f, s.modulation) * (s.space == Space::cloud ? 2.0f : 1.0f);
        const auto depthGoal = depthMs * 0.001f * sr;

        if (depthNow < 0.0f)
        {
            depthNow = depthGoal;
            lowFactor = s.lowDecay;
            highFactor = s.highDecay;
        }

        // Lissés : un saut de ces réglages pendant la queue claquerait.
        const auto blockCoeff = 1.0f - std::exp (-(float) n / (0.05f * sr));
        lowFactor += blockCoeff * (s.lowDecay - lowFactor);
        highFactor += blockCoeff * (s.highDecay - highFactor);

        // Déclin par ligne et par bande, une fois par paquet.
        const auto scaleNow = networkScale (s.space, sizeNow);

        if (s.space != Space::plate)
        {
            for (size_t i = 0; i < lines.size(); ++i)
            {
                const auto seconds = baseLength[i] * scaleNow / sr;
                gainLow[i] = s.freeze ? 1.0f : gainFor (seconds, s.decaySeconds * lowFactor);
                gainMid[i] = s.freeze ? 1.0f : gainFor (seconds, s.decaySeconds);
                gainHigh[i] = s.freeze ? 1.0f : gainFor (seconds, s.decaySeconds * highFactor);
            }
        }

        // Plaque : le gain est appliqué quatre fois par tour ; les graves et les aigus ont un gain en plus, une fois par moitié.
        const auto plateHalf = 0.5f * plateLoopSeconds * plateScale (sizeNow);
        const auto plateGain = s.freeze ? 1.0f : gainFor (0.5f * plateHalf, s.decaySeconds);
        const auto bandGain = [&] (float factor)
        {
            return s.freeze ? 1.0f : juce::jmin (0.9995f / (plateGain * plateGain),
                                                 gainFor (plateHalf, s.decaySeconds * factor) / gainFor (plateHalf, s.decaySeconds));
        };
        const auto plateLowGain = bandGain (lowFactor), plateHighGain = bandGain (highFactor);

        // Une queue plus longue sonne plus fort : la moitié (en dB) est compensée, comme dans ReverbNetwork.
        const auto loopGain = s.space == Space::plate ? plateGain * plateGain : gainFor (0.0507f * scaleNow, s.decaySeconds);
        const auto levelGoal = levels[(size_t) s.space] * std::sqrt (std::sqrt (juce::jmax (1.0e-4f, 1.0f - loopGain * loopGain)));

        if (levelNow < 0.0f)
            levelNow = levelGoal;

        const auto levelStep = s.freeze ? 0.0f : sizeCoeff * 4.0f;

        const auto eraHz = s.era == Era::y1978 ? 9000.0f : s.era == Era::y1986 ? 12500.0f : 0.0f;
        const auto eraCoeff = eraHz > 0.0f && eraHz < 0.45f * sr ? onePole (eraHz) : 1.0f;
        const auto grain = s.era == Era::y1978 ? 1.0f / 2048.0f : s.era == Era::y1986 ? 1.0f / 8192.0f : 0.0f;
        const auto diffuserScale = (s.space == Space::cloud ? 1.5f : 1.0f) * 0.001f * sr;
        const auto diffuserGain = s.space == Space::cloud ? 0.75f : 0.7f;
        const auto inputGain = s.freeze ? 0.0f : 1.0f;
        const auto preStep = 0.08f;  // le pré-délai glisse sans clic (8 % de hauteur au plus)

        for (int t = 0; t < n; ++t)
        {
            sizeNow += sizeCoeff * (sizeGoal - sizeNow);
            preDelayNow += juce::jlimit (-preStep, preStep, preGoal - preDelayNow);
            const auto l = inL[t] * inputGain, r = inR[t] * inputGain;
            preDelay.push (0.5f * (l + r));
            const auto x = preDelay.read (preDelayNow);
            const auto side = 0.25f * (l - r);
            float wet[2] {};
            depthNow += sizeCoeff * 2.0f * (depthGoal - depthNow);
            const auto depth = depthNow;
            levelNow += levelStep * (levelGoal - levelNow);

            if (s.space == Space::plate)
            {
                processPlate (x, plateScale (sizeNow) * (float) (sampleRate / plateRate), 0.5f * depth, plateGain, plateLowGain,
                              plateHighGain, wet);
            }
            else
            {
                auto diffused = x;

                for (size_t k = 0; k < 4; ++k)
                    diffused = inputDiffusers[k].process (diffused, diffuserMs[k] * diffuserScale, diffuserGain);

                processNetwork (diffused, side, networkScale (s.space, sizeNow), depth, wet);
            }

            for (size_t c = 0; c < 2; ++c)
            {
                auto v = wet[c] * levelNow;

                if (eraCoeff < 1.0f)
                {
                    eraState[c][0] += eraCoeff * (v - eraState[c][0]);
                    eraState[c][1] += eraCoeff * (eraState[c][0] - eraState[c][1]);
                    v = eraState[c][1];
                }

                // Grain des premiers convertisseurs : pas fixe, avec un léger bruit de décision proportionnel au signal
                // (silence en entrée = silence en sortie).
                if (grain > 0.0f && std::abs (v) > 0.25f * grain)
                    v = grain * std::round (v / grain + 0.5f * (noise() - noise()));
                else if (grain > 0.0f)
                    v = 0.0f;

                (c == 0 ? outL : outR)[t] = v;
            }
        }
    }

private:
    struct Line
    {
        std::vector<float> data;
        int mask = 0, pos = 0;

        void prepare (int minimum)
        {
            data.assign ((size_t) juce::nextPowerOfTwo (juce::jmax (8, minimum)), 0.0f);
            mask = (int) data.size() - 1;
            pos = 0;
        }

        void clear() noexcept { std::fill (data.begin(), data.end(), 0.0f); }

        void push (float x) noexcept
        {
            pos = (pos + 1) & mask;
            data[(size_t) pos] = x;
        }

        // Retard fractionnaire (0 = le dernier échantillon écrit), interpolation linéaire : n'amplifie jamais.
        float read (float delay) const noexcept
        {
            const auto d = juce::jlimit (0.0f, (float) (mask - 1), delay);
            const auto whole = (int) d;
            const auto a = data[(size_t) ((pos - whole) & mask)], b = data[(size_t) ((pos - whole - 1) & mask)];
            return a + (d - (float) whole) * (b - a);
        }
    };

    struct Allpass
    {
        Line line;

        float process (float x, float delay, float g) noexcept
        {
            const auto delayed = line.read (delay - 1.0f);
            const auto v = x + g * delayed;
            line.push (v);
            return delayed - g * v;
        }
    };

    static constexpr double plateRate = 29761.0;                 // fréquence de l'article : longueurs données pour elle
    static constexpr float plateLoopSeconds = 21589.0f / 29761.0f;
    static constexpr float maxNetworkScale = 1.8f;
    static constexpr std::array<float, 3> levels { 0.32f, 1.35f, 1.3f };  // Plate, Hall, Cloud
    static constexpr std::array<float, 8> networkMs { 29.7f, 37.1f, 41.1f, 43.7f, 53.1f, 59.3f, 67.9f, 73.3f };
    static constexpr std::array<float, 4> diffuserMs { 4.7f, 3.6f, 12.7f, 9.3f };

    static float plateScale (float size) noexcept { return 0.7f + 0.6f * size; }
    static float networkScale (Space space, float size) noexcept { return space == Space::cloud ? 0.9f + 0.9f * size : 0.6f + size; }

    static float gainFor (float seconds, float t60) noexcept
    {
        return juce::jmin (0.9995f, std::pow (10.0f, -3.0f * seconds / juce::jmax (0.05f, t60)));
    }

    float onePole (float hz) const noexcept
    {
        return 1.0f - std::exp (-juce::MathConstants<float>::twoPi * hz / (float) sampleRate);
    }

    float noise() noexcept
    {
        seed = seed * 1664525u + 1013904223u;
        return (float) (seed >> 8) / 16777216.0f;
    }

    void processNetwork (float mono, float side, float scale, float depth, float* wet) noexcept
    {
        std::array<float, 8> x, y;
        auto sum = 0.0f;

        for (size_t i = 0; i < 8; ++i)
        {
            if (--modCounter[i] <= 0)
            {
                modTarget[i] = 2.0f * noise() - 1.0f;
                modCounter[i] = (int) ((float) sampleRate * (0.15f + 0.25f * noise()));
            }

            modValue[i] += modulationCoeff * (modTarget[i] - modValue[i]);
            x[i] = lines[i].read (baseLength[i] * scale + depth * (1.0f + modValue[i]));
            lowState[i] += lowCoeff * (x[i] - lowState[i]);
            highState[i] += highCoeff * (x[i] - highState[i]);
            const auto low = lowState[i], high = x[i] - highState[i];
            y[i] = gainLow[i] * low + gainMid[i] * (x[i] - low - high) + gainHigh[i] * high;
            sum += y[i];
        }

        const auto mixed = 0.25f * sum;  // Householder : 2 / 8

        for (size_t i = 0; i < 8; ++i)
        {
            constexpr std::array<float, 8> sign { 1, -1, 1, 1, -1, 1, -1, -1 };
            lines[i].push (y[i] - mixed + 0.35f * (mono * sign[i] + (i % 2 == 0 ? side : -side)));
        }

        wet[0] = 0.35f * (x[0] + x[1] - x[2] - x[3] + x[4] - x[5] + x[6] - x[7]);
        wet[1] = 0.35f * (x[0] - x[1] + x[2] - x[3] - x[4] + x[5] + x[6] - x[7]);
    }

    void processPlate (float input, float scale, float depth, float gain, float lowGain, float highGain, float* wet) noexcept
    {
        auto length = [scale] (int n) { return (float) n * scale; };
        plateBandwidth += 0.7f * (input - plateBandwidth);
        auto x = plateBandwidth;
        x = plateInput[0].process (x, length (142), 0.75f);
        x = plateInput[1].process (x, length (107), 0.75f);
        x = plateInput[2].process (x, length (379), 0.625f);
        x = plateInput[3].process (x, length (277), 0.625f);

        DspUtils::advancePhase (phaseA, 0.9f / (float) sampleRate);
        DspUtils::advancePhase (phaseB, 0.73f / (float) sampleRate);

        // Une moitié du réservoir : passe-tout modulé, ligne, déclin par bande, passe-tout, ligne.
        auto half = [&] (float in, size_t first, int modulated, int lineA, int allpass, int lineB, float mod, float& damp, float& low)
        {
            plateLine[first].push (plateAllpass[first].process (in, length (modulated) + mod, -0.7f));
            const auto v = plateLine[first].read (length (lineA));
            damp += highCoeff * (v - damp);
            low += lowCoeff * (v - low);
            const auto banded = lowGain * low + (damp - low) + highGain * (v - damp);
            plateLine[first + 1].push (plateAllpass[first + 1].process (banded * gain, length (allpass), 0.5f));
            return plateLine[first + 1].read (length (lineB));
        };

        const auto left = half (x + gain * plateReturn, 0, 672, 4453, 1800, 3720, depth * DspUtils::fastSin2Pi (phaseA), plateDampA, plateLowA);
        plateReturn = half (x + gain * left, 2, 908, 4217, 2656, 3163, depth * DspUtils::fastSin2Pi (phaseB), plateDampB, plateLowB);

        // Prises de sortie de l'article (tableau 2) : chaque canal écoute surtout la moitié opposée du réservoir.
        const auto& d = plateLine;
        const auto& a = plateAllpass;
        wet[0] = d[2].read (length (266)) + d[2].read (length (2974)) - a[3].line.read (length (1913)) + d[3].read (length (1996))
               - d[0].read (length (1990)) - a[1].line.read (length (187)) - d[1].read (length (1066));
        wet[1] = d[0].read (length (353)) + d[0].read (length (3627)) - a[1].line.read (length (1228)) + d[1].read (length (2673))
               - d[2].read (length (2111)) - a[3].line.read (length (335)) - d[3].read (length (121));
    }

    double sampleRate = 44100.0;
    Line preDelay;
    std::array<Allpass, 4> inputDiffusers, plateAllpass, plateInput;
    std::array<Line, 8> lines;
    std::array<Line, 4> plateLine;
    std::array<float, 8> baseLength {}, gainLow {}, gainMid {}, gainHigh {}, lowState {}, highState {}, modValue {}, modTarget {};
    std::array<int, 8> modCounter {};
    std::array<std::array<float, 2>, 2> eraState {};
    float lowCoeff = 0.0f, highCoeff = 0.0f, modulationCoeff = 0.0f, sizeCoeff = 0.0f;
    float plateBandwidth = 0.0f, plateDampA = 0.0f, plateDampB = 0.0f, plateLowA = 0.0f, plateLowB = 0.0f, plateReturn = 0.0f;
    float phaseA = 0.0f, phaseB = 0.0f, sizeNow = -1.0f, preDelayNow = -1.0f, levelNow = -1.0f;
    float depthNow = -1.0f, lowFactor = 1.0f, highFactor = 0.5f;
    juce::uint32 seed = 0x5eed;
};
