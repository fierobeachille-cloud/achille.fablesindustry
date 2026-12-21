// Q7 : revue du son par la mesure. Pour chaque effet et chaque mode (réglages du mode, macro au milieu) :
//   - niveau par rapport à l'entrée (accord en dents de scie, 2 s) ;
//   - perte en sommation mono (L + R) / 2 par rapport au canal gauche ;
//   - déplacement du centre de gravité du spectre (plus sombre < 0 < plus brillant), en octaves.
// Test caché :  Tests.exe "[.q7]"  ->  docs/reports/Q7-mesures.md

#include "helpers/AudioTestHelpers.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

namespace
{
    struct Measure
    {
        double levelDb = 0.0, monoLossDb = 0.0, centroidHz = 0.0;
    };

    // Centre de gravité du spectre d'un signal (FFT de 4096 points, moyenne de fenêtres de Hann).
    double centroid (const std::vector<float>& s)
    {
        constexpr int order = 12, size = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<float> buffer ((size_t) (2 * size));
        std::vector<double> power ((size_t) (size / 2), 0.0);

        for (size_t start = 0; start + (size_t) size <= s.size(); start += (size_t) size / 2)
        {
            for (int i = 0; i < size; ++i)
            {
                const auto w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) size);
                buffer[(size_t) i] = s[start + (size_t) i] * w;
            }

            std::fill (buffer.begin() + size, buffer.end(), 0.0f);
            fft.performFrequencyOnlyForwardTransform (buffer.data());

            for (int k = 0; k < size / 2; ++k)
                power[(size_t) k] += (double) buffer[(size_t) k] * buffer[(size_t) k];
        }

        double weighted = 0.0, total = 0.0;

        for (int k = 1; k < size / 2; ++k)
        {
            weighted += power[(size_t) k] * k * defaultRate / size;
            total += power[(size_t) k];
        }

        return total > 0.0 ? weighted / total : 0.0;
    }

    Measure measure (const std::function<void (ChrysalisProcessor&)>& setup)
    {
        auto p = makeProcessor();
        setup (*p);
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        Source saw;
        saw.saw = true;
        std::vector<float> left, mono, input;

        for (int b = 0; b < blocksFor (2.5); ++b)
        {
            saw.fill (buffer, defaultBlock);
            std::vector<float> in ((size_t) defaultBlock);

            for (int i = 0; i < defaultBlock; ++i)
                in[(size_t) i] = buffer.getSample (0, i);

            p->processBlock (buffer, midi);

            if (b < blocksFor (0.5))
                continue;

            for (int i = 0; i < defaultBlock; ++i)
            {
                left.push_back (buffer.getSample (0, i));
                mono.push_back (0.5f * (buffer.getSample (0, i) + buffer.getSample (1, i)));
                input.push_back (in[(size_t) i]);
            }
        }

        auto rms = [] (const std::vector<float>& v)
        {
            double e = 0.0;

            for (auto x : v)
                e += (double) x * x;

            return 10.0 * std::log10 (e / (double) v.size() + 1.0e-30);
        };

        Measure m;
        m.levelDb = rms (left) - rms (input);
        m.monoLossDb = rms (left) - rms (mono);
        m.centroidHz = centroid (left);
        return m;
    }
}

TEST_CASE ("Q7 : niveau, mono et couleur de chaque mode", "[.q7]")
{
    const auto dry = measure ([] (ChrysalisProcessor&) {});
    juce::String md;
    md << "# Q7 : mesures par effet et par mode\n\n"
       << "Accord en dents de scie (262 à 494 Hz), 2 s, réglages du mode, macro au milieu, Mix du mode. Couleur : déplacement "
       << "du centre de gravité du spectre par rapport à l'entrée (en octaves, + = plus brillant). Signalé (!) : niveau hors "
       << "± 3 dB, perte mono > 3 dB.\n\n"
       << "| Effet | Mode | Niveau (dB) | Perte mono (dB) | Couleur (oct.) |\n|---|---|---|---|---|\n";

    auto reference = makeProcessor();
    int flagged = 0;

    for (int m = 0; m < (int) reference->getRack().getModules().size(); ++m)
    {
        const auto& info = reference->getRack().getModules()[(size_t) m]->getInfo();

        for (int mode = 0; mode < (int) info.modes.size(); ++mode)
        {
            const auto r = measure ([&] (ChrysalisProcessor& p)
            {
                set (p, info.onParamId, 1.0f);
                p.selectMode (m, mode);
            });

            const auto colour = std::log2 (juce::jmax (1.0, r.centroidHz) / juce::jmax (1.0, dry.centroidHz));
            const bool flag = std::abs (r.levelDb) > 3.0 || r.monoLossDb > 3.0;
            flagged += flag ? 1 : 0;

            md << "| " << info.name << " | " << info.modes[(size_t) mode].name << " | " << juce::String (r.levelDb, 1)
               << (std::abs (r.levelDb) > 3.0 ? " (!)" : "") << " | " << juce::String (r.monoLossDb, 1)
               << (r.monoLossDb > 3.0 ? " (!)" : "") << " | " << (colour >= 0.0 ? "+" : "") << juce::String (colour, 2) << " |\n";
        }
    }

    md << "\nModes signalés : " << flagged << ".\n";
    const auto file = juce::File (__FILE__).getParentDirectory().getParentDirectory().getChildFile ("docs/reports/Q7-mesures.md");
    file.replaceWithText (md, false, false, "\n");
    WARN ("Q7 : " << file.getFullPathName().toStdString() << " (" << flagged << " modes signalés)");
}
