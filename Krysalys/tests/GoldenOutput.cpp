// Garde-fou des optimisations CPU (suite 1) : la sortie de chaque effet, dans chaque mode, et de chaque preset doit
// rester la même après une réécriture « sans changer le son ».
//   Tests.exe "[.golden-write]"   avant la réécriture : écrit les sorties de référence dans %TEMP%\chrysalis-golden
//   Tests.exe "[.golden-check]"   après : compare (écart maximal par cas, en dB sous le signal)
// Les références ne sont pas suivies par git : elles ne servent qu'à comparer deux versions du code sur une machine.

#include "helpers/AudioTestHelpers.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

namespace
{
    struct GoldenCase
    {
        juce::String name;
        std::function<void (ChrysalisProcessor&)> setup;
        juce::String macroId;  // macro balayée pendant le rendu (réglages en mouvement), vide si aucune
    };

    std::vector<GoldenCase> goldenCases()
    {
        std::vector<GoldenCase> cases;
        auto reference = makeProcessor();
        const auto& modules = reference->getRack().getModules();

        for (int m = 0; m < (int) modules.size(); ++m)
        {
            const auto& info = modules[(size_t) m]->getInfo();

            for (int mode = 0; mode < juce::jmax (1, (int) info.modes.size()); ++mode)
                cases.push_back ({ info.name + " / " + (info.modes.empty() ? juce::String ("-") : info.modes[(size_t) mode].name),
                                   [m, mode, on = info.onParamId, hasModes = ! info.modes.empty()] (ChrysalisProcessor& p)
                                   {
                                       set (p, on, 1.0f);

                                       if (hasModes)
                                           p.selectMode (m, mode);
                                   },
                                   info.macroParamId });
        }

        for (int i = 0; i < reference->getPresets().getNumPresets(); ++i)
        {
            const auto name = reference->getPresets().getName (i);
            cases.push_back ({ "Preset " + name, [name] (ChrysalisProcessor& p) { loadPreset (p, name); }, {} });
        }

        return cases;
    }

    // 1,5 s d'accord en dents de scie ; la macro passe de 50 % à 90 % à 0,5 s puis à 20 % à 1 s.
    std::vector<float> render (const GoldenCase& c)
    {
        auto p = makeProcessor();
        c.setup (*p);
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        Source saw;
        saw.saw = true;
        std::vector<float> out;

        for (int b = 0; b < blocksFor (1.5); ++b)
        {
            if (c.macroId.isNotEmpty() && b == blocksFor (0.5))
                set (*p, c.macroId, 90.0f);

            if (c.macroId.isNotEmpty() && b == blocksFor (1.0))
                set (*p, c.macroId, 20.0f);

            saw.fill (buffer, defaultBlock);
            p->processBlock (buffer, midi);

            for (int ch = 0; ch < 2; ++ch)
                out.insert (out.end(), buffer.getReadPointer (ch), buffer.getReadPointer (ch) + defaultBlock);
        }

        return out;
    }

    juce::File goldenFolder() { return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("chrysalis-golden"); }

    juce::File goldenFile (const juce::String& name)
    {
        return goldenFolder().getChildFile (juce::File::createLegalFileName (name.replace ("/", "-")) + ".f32");
    }
}

TEST_CASE ("Sorties de référence : écriture", "[.golden-write]")
{
    goldenFolder().createDirectory();

    for (const auto& c : goldenCases())
    {
        const auto out = render (c);
        REQUIRE (goldenFile (c.name).replaceWithData (out.data(), out.size() * sizeof (float)));
    }

    WARN ("Références : " << goldenFolder().getFullPathName().toStdString());
}

TEST_CASE ("Sorties de référence : comparaison", "[.golden-check]")
{
    int changed = 0;

    for (const auto& c : goldenCases())
    {
        juce::MemoryBlock data;
        REQUIRE (goldenFile (c.name).loadFileAsData (data));
        const auto out = render (c);
        REQUIRE (data.getSize() == out.size() * sizeof (float));
        const auto* ref = static_cast<const float*> (data.getData());

        double maxDiff = 0.0, peak = 1.0e-9;

        for (size_t i = 0; i < out.size(); ++i)
        {
            maxDiff = juce::jmax (maxDiff, (double) std::abs (out[i] - ref[i]));
            peak = juce::jmax (peak, (double) std::abs (ref[i]));
        }

        // -100 dB sous la crête : inaudible (arrondis, ordre des calculs).
        const auto belowDb = 20.0 * std::log10 (juce::jmax (maxDiff, 1.0e-12) / peak);
        INFO (c.name << " : écart maximal " << belowDb << " dB sous la crête");
        CHECK (belowDb < -100.0);

        if (maxDiff > 0.0)
            ++changed;
    }

    WARN ("Cas qui ne sont plus identiques au bit près (mais sous -100 dB) : " << changed);
}
