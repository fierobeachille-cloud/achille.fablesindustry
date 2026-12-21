// Benchmarks : coût de chaque effet et des presets, comparé au budget du brief
// (moins de 2 % d'un cœur par instance à 48 kHz / 256 échantillons, Fables masquée).

#include "PluginProcessor.h"

#include <catch2/benchmark/catch_benchmark_all.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{
    constexpr double rate = 48000.0;
    constexpr int blockSize = 256;
    constexpr double budgetPercent = 2.0;

    std::unique_ptr<ChrysalisProcessor> prepared (const std::function<void (ChrysalisProcessor&)>& setup)
    {
        auto p = std::make_unique<ChrysalisProcessor>();
        p->setRateAndBufferSizeDetails (rate, blockSize);
        p->prepareToPlay (rate, blockSize);
        setup (*p);
        return p;
    }

    void set (ChrysalisProcessor& p, const char* id, float value)
    {
        auto* param = p.apvts.getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (value));
    }

    void loadPreset (ChrysalisProcessor& p, const juce::String& name)
    {
        for (int i = 0; i < p.getPresets().getNumPresets(); ++i)
            if (p.getPresets().getName (i) == name)
                p.getPresets().load (i);
    }

    // Remplit un bloc avec des dents de scie (accord), comme un vrai son de synthé.
    void fillSaw (juce::AudioBuffer<float>& buffer, double& phase)
    {
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            phase += 261.63 / rate;
            phase -= std::floor (phase);
            const auto v = (float) (0.3 * (2.0 * phase - 1.0));
            buffer.setSample (0, i, v);
            buffer.setSample (1, i, v * 0.8f);
        }
    }

    // Pourcentage d'un cœur : temps de calcul d'un bloc / durée audio du bloc.
    double percentOfCore (ChrysalisProcessor& p)
    {
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;
        double phase = 0.0;
        constexpr int blocks = (int) (20.0 * rate / blockSize);  // 20 s d'audio

        for (int b = 0; b < 200; ++b)  // mise en route
        {
            fillSaw (buffer, phase);
            p.processBlock (buffer, midi);
        }

        // Médiane des temps par bloc (Suite 1) : sur un PC occupé, la moyenne suit les à-coups des autres
        // programmes (jusqu'à x2 d'une mesure à l'autre) ; la médiane donne le coût habituel d'un bloc.
        std::vector<double> times ((size_t) blocks);

        for (int b = 0; b < blocks; ++b)
        {
            fillSaw (buffer, phase);
            const auto start = juce::Time::getHighResolutionTicks();
            p.processBlock (buffer, midi);
            times[(size_t) b] = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start);
        }

        std::nth_element (times.begin(), times.begin() + blocks / 2, times.end());
        return 100.0 * times[(size_t) blocks / 2] / (blockSize / rate);
    }

    struct Case
    {
        const char* name;
        std::function<void (ChrysalisProcessor&)> setup;
    };

    const std::vector<Case> cases {
        { "Rien d'allumé", [] (ChrysalisProcessor&) {} },
        { "Chorus (Classic, 2 voix)", [] (ChrysalisProcessor& p) { set (p, "chorus_on", 1.0f); p.selectMode (p.getRack().indexOf ("chorus"), 0); } },
        { "Chorus (Wide, 4 voix)", [] (ChrysalisProcessor& p) { set (p, "chorus_on", 1.0f); p.selectMode (p.getRack().indexOf ("chorus"), 1); } },
        { "Chorus (Ensemble, 6 voix)", [] (ChrysalisProcessor& p) { set (p, "chorus_on", 1.0f); p.selectMode (p.getRack().indexOf ("chorus"), 2); } },
        { "Phaser (Liquid, 8 étages)", [] (ChrysalisProcessor& p) { set (p, "phaser_on", 1.0f); p.selectMode (p.getRack().indexOf ("phaser"), 1); } },
        { "Phaser (Resonant, 12 étages)", [] (ChrysalisProcessor& p) { set (p, "phaser_on", 1.0f); p.selectMode (p.getRack().indexOf ("phaser"), 2); } },
        { "Tone EQ", [] (ChrysalisProcessor& p) { set (p, "eq_on", 1.0f); set (p, "eq_low", 3.0f); } },
        { "Distortion (2x + ADAA)", [] (ChrysalisProcessor& p) { set (p, "dist_on", 1.0f); } },
        { "Distortion (option Eco, sans ADAA)", [] (ChrysalisProcessor& p) { set (p, "dist_on", 1.0f); set (p, "opt_eco", 1.0f); } },
        { "Halftime (Tape)", [] (ChrysalisProcessor& p) { set (p, "halftime_on", 1.0f); } },
        { "Delay (Digital)", [] (ChrysalisProcessor& p) { set (p, "delay_on", 1.0f); } },
        { "Reverb (Hall)", [] (ChrysalisProcessor& p) { set (p, "reverb_on", 1.0f); } },
        { "Reverb (Shimmer, modulation 100 %)", [] (ChrysalisProcessor& p) {
              set (p, "reverb_on", 1.0f); p.selectMode (p.getRack().indexOf ("reverb"), 4); set (p, "reverb_modulation", 100.0f); } },
        { "Reverb (Hall, Size 100 %)", [] (ChrysalisProcessor& p) { set (p, "reverb_on", 1.0f); set (p, "reverb_macro", 100.0f); } },
        { "Pumper (Classic)", [] (ChrysalisProcessor& p) { set (p, "pumper_on", 1.0f); } },
        { "Flanger (Smooth)", [] (ChrysalisProcessor& p) { set (p, "flanger_on", 1.0f); } },
        { "Flanger (Vortex)", [] (ChrysalisProcessor& p) { set (p, "flanger_on", 1.0f); p.selectMode (p.getRack().indexOf ("flanger"), 1); } },
        { "Granular (Dust, 45 grains/s)", [] (ChrysalisProcessor& p) { set (p, "granular_on", 1.0f); p.selectMode (p.getRack().indexOf ("granular"), 4); } },
        { "Pitch Shift (Octave Up)", [] (ChrysalisProcessor& p) { set (p, "pitch_on", 1.0f); } },
        { "Reverse (Classic)", [] (ChrysalisProcessor& p) { set (p, "reverse_on", 1.0f); } },
        { "Lo-Fi (Broken Tape)", [] (ChrysalisProcessor& p) { set (p, "lofi_on", 1.0f); p.selectMode (p.getRack().indexOf ("lofi"), 4); } },
        { "Bitcrusher (8-Bit)", [] (ChrysalisProcessor& p) { set (p, "bitcrusher_on", 1.0f); p.selectMode (p.getRack().indexOf ("bitcrusher"), 1); } },
        { "Doubler (Thick, 4 prises)", [] (ChrysalisProcessor& p) { set (p, "doubler_on", 1.0f); p.selectMode (p.getRack().indexOf ("doubler"), 3); } },
        { "Splinter (CHAOS, 1/32, Amount 100 %)", [] (ChrysalisProcessor& p) {
              set (p, "scatter_on", 1.0f); set (p, "scatter_chaos", 1.0f); set (p, "scatter_division", 3.0f); set (p, "scatter_macro", 100.0f); } },
        { "Mutation (Molt, Mutate 100 %)", [] (ChrysalisProcessor& p) {
              set (p, "mutation_on", 1.0f); p.selectMode (p.getRack().indexOf ("mutation"), 1); set (p, "mutation_macro", 100.0f); } },
        { "Modulation (Vibrato)", [] (ChrysalisProcessor& p) { set (p, "modulation_on", 1.0f); p.selectMode (p.getRack().indexOf ("modulation"), 2); } },
        { "Preset Dark Orchidae", [] (ChrysalisProcessor& p) { loadPreset (p, "Dark Orchidae"); } },
        { "Preset Midnight Bloom", [] (ChrysalisProcessor& p) { loadPreset (p, "Midnight Bloom"); } },
        { "Preset Neon Dahlia", [] (ChrysalisProcessor& p) { loadPreset (p, "Neon Dahlia"); } },
    };
}

TEST_CASE ("Bilan CPU par rapport au budget (48 kHz / 256)", "[budget]")
{
    for (const auto& c : cases)
    {
        auto p = prepared (c.setup);
        const auto percent = percentOfCore (*p);
        WARN (c.name << " : " << juce::String (percent, 2).toStdString() << " % d'un cœur"
                     << (percent > budgetPercent ? "   <-- au-dessus du budget de 2 %" : ""));

        // Garde-fou contre les régressions (le budget de 2 % est l'objectif de l'étape 4).
        CHECK (percent < 9.0);
    }

    // v15 : chaque preset FLIP (effets les plus lourds : Granular, Reverb Shimmer, HalfTime).
    ChrysalisProcessor reference;

    for (int i = 0; i < reference.getPresets().getNumPresets(); ++i)
    {
        if (! reference.getPresets().isFlip (i))
            continue;

        const auto name = reference.getPresets().getName (i);
        auto p = prepared ([name] (ChrysalisProcessor& q) { loadPreset (q, name); });
        const auto percent = percentOfCore (*p);
        WARN ("FLIP " << name << " : " << juce::String (percent, 2).toStdString() << " % d'un cœur"
                      << (percent > budgetPercent ? "   <-- au-dessus du budget de 2 %" : ""));
        CHECK (percent < 9.0);
    }
}

TEST_CASE ("Benchmarks Catch2 : un bloc de 256 échantillons", "[process]")
{
    for (const auto& c : cases)
    {
        auto p = prepared (c.setup);
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;
        double phase = 0.0;

        BENCHMARK (c.name)
        {
            fillSaw (buffer, phase);
            p->processBlock (buffer, midi);
            return buffer.getSample (0, 0);
        };
    }
}

TEST_CASE ("Démarrage", "[boot]")
{
    BENCHMARK ("Construction + destruction du processeur")
    {
        ChrysalisProcessor p;
        return p.getTotalNumOutputChannels();
    };

    BENCHMARK ("Ouverture + fermeture de l'éditeur")
    {
        ChrysalisProcessor p;
        auto* editor = p.createEditorAndMakeActive();
        p.editorBeingDeleted (editor);
        delete editor;
        return p.getActiveEditor() == nullptr;
    };
}
