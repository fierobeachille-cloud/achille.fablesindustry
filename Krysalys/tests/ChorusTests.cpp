// Chorus v13 P2 (spec d'Anis §1) : 3 modes (Classic 2 voix, Wide 4, Ensemble 6) ; Amount 0 % = sec exact pour chaque
// mode ; Amount ne touche pas aux réglages Advanced ; Low Cut Off transparent ; Width 0 % = wet au centre (L = R) ;
// réglages extrêmes sans NaN ni débordement ; anciens projets et anciens presets utilisateur convertis.

#include "helpers/AudioTestHelpers.h"
#include "dsp/modules/HyperChorus.h"
#include "state/UserPresets.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

namespace
{
    struct Host : juce::AudioProcessor
    {
        Host() : juce::AudioProcessor (BusesProperties()) {}
        const juce::String getName() const override { return "host"; }
        void prepareToPlay (double, int) override {}
        void releaseResources() override {}
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
        double getTailLengthSeconds() const override { return 0.0; }
        bool acceptsMidi() const override { return false; }
        bool producesMidi() const override { return false; }
        juce::AudioProcessorEditor* createEditor() override { return nullptr; }
        bool hasEditor() const override { return false; }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return {}; }
        void changeProgramName (int, const juce::String&) override {}
        void getStateInformation (juce::MemoryBlock&) override {}
        void setStateInformation (const void*, int) override {}
    };

    // Entrée : deux sinusoïdes (graves + médiums), différentes à gauche et à droite si stereo = true.
    float input (int n, int channel, bool stereo)
    {
        const auto t = (double) n / 48000.0;
        const auto shift = stereo && channel == 1 ? 0.7 : 0.0;
        return (float) (0.3 * std::sin (2.0 * juce::MathConstants<double>::pi * 110.0 * t + shift)
                        + 0.2 * std::sin (2.0 * juce::MathConstants<double>::pi * 1300.0 * t));
    }

    struct Rig
    {
        Host host;
        HyperChorus chorus;
        std::unique_ptr<juce::AudioProcessorValueTreeState> apvts;
        int position = 0;

        Rig()
        {
            juce::AudioProcessorValueTreeState::ParameterLayout layout;
            chorus.addParameters (layout);
            apvts = std::make_unique<juce::AudioProcessorValueTreeState> (host, nullptr, "State", std::move (layout));
            chorus.attach (*apvts);
            chorus.prepare ({ 48000.0, 256, 2 });
            set ("chorus_on", 1.0f);
        }

        void set (const juce::String& id, float value)
        {
            auto* p = apvts->getParameter (id);
            REQUIRE (p != nullptr);
            p->setValueNotifyingHost (p->convertTo0to1 (value));
        }

        float get (const juce::String& id) const { return apvts->getRawParameterValue (id)->load(); }

        void mode (int index)
        {
            set ("chorus_mode", (float) index);

            for (const auto& [key, value] : chorus.getInfo().modes[(size_t) index].values)
                set ("chorus_" + key, value);
        }

        // Fait passer l'entrée ; renvoie les deux canaux.
        std::array<std::vector<float>, 2> run (int blocks, bool stereo = true)
        {
            juce::AudioBuffer<float> buffer (2, 256);
            std::array<std::vector<float>, 2> out;

            for (int b = 0; b < blocks; ++b)
            {
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < 256; ++i)
                        buffer.setSample (ch, i, input (position + i, ch, stereo));

                chorus.process (juce::dsp::AudioBlock<float> (buffer));
                position += 256;

                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < 256; ++i)
                        out[(size_t) ch].push_back (buffer.getSample (ch, i));
            }

            return out;
        }
    };
}

TEST_CASE ("Chorus : 3 modes, Advanced = 7 réglages, voix suivant le mode", "[chorus]")
{
    Rig rig;
    const auto& info = rig.chorus.getInfo();
    REQUIRE (info.modes.size() == 3);
    CHECK (info.modes[0].name == "Classic");
    CHECK (info.modes[1].name == "Wide");
    CHECK (info.modes[2].name == "Ensemble");
    CHECK (info.name == "Chorus");
    CHECK (info.macroName == "Amount");

    // Exactement les 7 contrôles de la spec dans les groupes Advanced.
    juce::StringArray shown;

    for (const auto& group : info.groups)
        for (const auto& id : group.paramIds)
            shown.add (id.fromFirstOccurrenceOf ("chorus_", false, false));

    shown.sort (false);
    CHECK (shown.joinIntoString (" ") == "delay depth lowcut mix output rate width");

    const float voices[] { 0.0f, 1.0f, 2.0f };

    for (int m = 0; m < 3; ++m)
    {
        rig.mode (m);
        CHECK (rig.get ("chorus_voices") == voices[m]);
        CHECK (rig.get ("chorus_lowcut") <= 20.5f);  // Low Cut Off dans les trois modes
    }
}

TEST_CASE ("Chorus : Amount 0 % = sec exact dans chaque mode, Amount ne touche pas à l'Advanced", "[chorus][amount]")
{
    for (int m = 0; m < 3; ++m)
    {
        Rig rig;
        rig.mode (m);
        rig.set ("chorus_macro", 0.0f);
        rig.chorus.reset();
        const auto start = rig.position;
        const auto out = rig.run (60);
        bool exact = true;

        for (int n = 4096; n < (int) out[0].size(); ++n)
            for (int ch = 0; ch < 2; ++ch)
                exact = exact && out[(size_t) ch][(size_t) n] == input (start + n, ch, true);

        INFO ("mode " << rig.chorus.getInfo().modes[(size_t) m].name);
        CHECK (exact);

        const auto depth = rig.get ("chorus_depth"), mix = rig.get ("chorus_mix"), rate = rig.get ("chorus_rate");

        for (const auto amount : { 10.0f, 55.0f, 100.0f })
        {
            rig.set ("chorus_macro", amount);
            rig.run (2);
            CHECK (rig.get ("chorus_depth") == depth);
            CHECK (rig.get ("chorus_mix") == mix);
            CHECK (rig.get ("chorus_rate") == rate);
        }
    }
}

TEST_CASE ("Chorus : Width 0 % = wet au centre (L = R), Low Cut Off transparent", "[chorus]")
{
    for (int m = 0; m < 3; ++m)
    {
        Rig rig;
        rig.mode (m);
        rig.set ("chorus_width", 0.0f);
        rig.set ("chorus_mix", 100.0f);
        rig.run (20, false);
        const auto out = rig.run (40, false);  // entrée mono
        float maxDiff = 0.0f;

        for (size_t i = 0; i < out[0].size(); ++i)
            maxDiff = juce::jmax (maxDiff, std::abs (out[0][i] - out[1][i]));

        INFO ("mode " << m);
        CHECK (maxDiff < 1.0e-6f);
    }

    // Low Cut Off : le wet garde ses graves (110 Hz) ; Low Cut 800 Hz : il les perd.
    auto lowLevel = [] (float lowCut)
    {
        Rig rig;
        rig.mode (0);
        rig.set ("chorus_mix", 100.0f);
        rig.set ("chorus_depth", 0.0f);
        rig.set ("chorus_lowcut", lowCut);
        rig.run (40);
        const auto out = rig.run (40);

        // Corrélation avec la sinusoïde de 110 Hz (amplitude à cette fréquence).
        double c = 0.0, s = 0.0;

        for (size_t i = 0; i < out[0].size(); ++i)
        {
            const auto t = (double) (rig.position - (int) out[0].size() + (int) i) / 48000.0;
            c += out[0][i] * std::cos (2.0 * juce::MathConstants<double>::pi * 110.0 * t);
            s += out[0][i] * std::sin (2.0 * juce::MathConstants<double>::pi * 110.0 * t);
        }

        return 2.0 * std::sqrt (c * c + s * s) / (double) out[0].size();
    };

    const auto off = lowLevel (20.0f), on = lowLevel (800.0f);
    INFO ("110 Hz : Off " << off << ", Low Cut 800 Hz " << on);
    CHECK (off > 0.3 * 0.85);   // pas d'atténuation (le wet passe tel quel : sans filtre)
    CHECK (on < 0.3 * 0.25);
}

TEST_CASE ("Chorus : réglages extrêmes sans NaN ni débordement de la ligne", "[chorus][fuzz]")
{
    for (int m = 0; m < 3; ++m)
        for (const auto delay : { 6.0f, 35.0f })
            for (const auto rate : { 0.05f, 5.0f })
            {
                Rig rig;
                rig.mode (m);
                rig.set ("chorus_delay", delay);
                rig.set ("chorus_rate", rate);
                rig.set ("chorus_depth", 100.0f);
                rig.set ("chorus_width", 100.0f);
                rig.set ("chorus_mix", 100.0f);
                rig.set ("chorus_output", 12.0f);
                const auto out = rig.run (200);
                float peak = 0.0f;
                bool finite = true;

                for (const auto& channel : out)
                    for (const auto v : channel)
                        finite = finite && std::isfinite (v), peak = juce::jmax (peak, std::abs (v));

                INFO ("mode " << m << ", delay " << delay << " ms, rate " << rate << " Hz : crête " << peak);
                CHECK (finite);
                CHECK (peak < 4.0f);  // entrée 0,5 crête, +12 dB = 2 : la somme normalisée reste du même ordre
            }
}

TEST_CASE ("Chorus : anciens projets et anciens presets utilisateur convertis", "[chorus][state]")
{
    // Projet (état < 5) : Lush, macro Wide 30 %, Spread 55.
    juce::ValueTree state ("CHRYSALIS");
    state.setProperty (StateIDs::version, 4, nullptr);

    auto add = [&state] (const char* id, float value)
    {
        juce::ValueTree node ("PARAM");
        node.setProperty ("id", id, nullptr);
        node.setProperty ("value", value, nullptr);
        state.appendChild (node, nullptr);
    };

    add ("chorus_on", 1.0f);
    add ("chorus_mode", 1.0f);
    add ("chorus_macro", 30.0f);
    add ("chorus_spread", 55.0f);
    add ("chorus_voices", 1.0f);

    juce::MemoryBlock block;
    juce::AudioProcessor::copyXmlToBinary (*state.createXml(), block);
    auto p = makeProcessor();
    p->setStateInformation (block.getData(), (int) block.getSize());
    auto value = [&p] (const char* id) { return p->apvts.getRawParameterValue (id)->load(); };
    CHECK (value ("chorus_mode") == 2.0f);    // Lush -> Ensemble
    CHECK (value ("chorus_voices") == 2.0f);  // 6 voix
    CHECK (std::abs (value ("chorus_macro") - 60.0f) < 0.05f);
    CHECK (std::abs (value ("chorus_width") - 55.0f) < 0.05f);

    // Preset utilisateur (format 2) : « Hyper Fast », macro 80 % (plafonnée à 100), Spread 20.
    juce::XmlElement xml ("ChrysalisPreset");
    xml.setAttribute ("formatVersion", 2);
    xml.setAttribute ("name", "Old");
    xml.createNewChildElement ("Chain")->setAttribute ("order", "chorus");
    auto* effect = xml.createNewChildElement ("Effect");
    effect->setAttribute ("id", "chorus");
    effect->setAttribute ("on", 1);
    effect->setAttribute ("mode", "Hyper Fast");

    for (const auto& [id, v] : { std::pair { "macro", 80.0 }, std::pair { "spread", 20.0 }, std::pair { "voices", 1.0 } })
    {
        auto* param = effect->createNewChildElement ("Param");
        param->setAttribute ("id", id);
        param->setAttribute ("value", v);
    }

    PresetFormat::Loaded loaded;
    REQUIRE (PresetFormat::read (xml, p->apvts, p->getRack(), loaded));
    std::map<juce::String, float> values;

    for (const auto& [id, v] : loaded.preset.values)
        values[id] = v;

    CHECK (values["chorus_mode"] == 1.0f);  // Hyper Fast -> Wide
    CHECK (values["chorus_voices"] == 1.0f);
    CHECK (values["chorus_macro"] == 100.0f);
    CHECK (values["chorus_width"] == 20.0f);
}
