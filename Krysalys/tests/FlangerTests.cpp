// Flanger v13 P4 (spec d'Anis §3) : 3 modes (Smooth, Vortex, Metallic) ; Amount 0 % = sec exact ; Amount ne touche pas à
// l'Advanced ; Vortex plus intense que Smooth (peigne plus résonant, pas seulement plus de Mix) ; 100 % wet sans feedback =
// pas de peigne (un vibrato) ; réglages extrêmes stables à 44,1 / 48 / 96 kHz, passage du feedback par zéro ; anciens
// projets et presets convertis (modes, Stereo en degrés -> %).

#include "helpers/AudioTestHelpers.h"
#include "dsp/modules/Flanger.h"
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

    struct Rig
    {
        Host host;
        Flanger flanger;
        std::unique_ptr<juce::AudioProcessorValueTreeState> apvts;

        explicit Rig (double sampleRate = 48000.0)
        {
            juce::AudioProcessorValueTreeState::ParameterLayout layout;
            flanger.addParameters (layout);
            apvts = std::make_unique<juce::AudioProcessorValueTreeState> (host, nullptr, "State", std::move (layout));
            flanger.attach (*apvts);
            flanger.prepare ({ sampleRate, 256, 2 });
            set ("flanger_on", 1.0f);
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
            set ("flanger_mode", (float) index);

            for (const auto& [key, value] : flanger.getInfo().modes[(size_t) index].values)
                set ("flanger_" + key, value);
        }

        std::array<std::vector<float>, 2> run (const std::function<float (int, int)>& source, int length)
        {
            juce::AudioBuffer<float> buffer (2, 256);
            std::array<std::vector<float>, 2> out;

            for (int start = 0; start < length; start += 256)
            {
                const auto n = juce::jmin (256, length - start);
                buffer.setSize (2, n, false, false, true);

                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < n; ++i)
                        buffer.setSample (ch, i, source (start + i, ch));

                flanger.process (juce::dsp::AudioBlock<float> (buffer));

                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < n; ++i)
                        out[(size_t) ch].push_back (buffer.getSample (ch, i));
            }

            return out;
        }
    };

    float tone (int n, int ch, double rate)
    {
        const auto t = (double) n / rate;
        return (float) (0.3 * std::sin (2.0 * juce::MathConstants<double>::pi * 180.0 * t + (ch == 1 ? 0.4 : 0.0))
                        + 0.2 * std::sin (2.0 * juce::MathConstants<double>::pi * 2300.0 * t));
    }

    // Réponse en fréquence du peigne figé (Depth 0) entre 100 Hz et 10 kHz, en dB (400 points linéaires).
    std::vector<double> combResponse (Rig& rig)
    {
        rig.set ("flanger_depth", 0.0f);
        rig.flanger.reset();
        rig.run ([] (int, int) { return 0.0f; }, 48000);  // fondus terminés

        constexpr int length = 8192;
        const auto ir = rig.run ([] (int n, int) { return n == 0 ? 1.0e-3f : 0.0f; }, length)[0];
        std::vector<double> db;

        for (int k = 0; k < 400; ++k)
        {
            const auto hz = 100.0 + 9900.0 * k / 399.0;
            double re = 0.0, im = 0.0;

            for (int n = 0; n < length; ++n)
            {
                const auto w = 2.0 * juce::MathConstants<double>::pi * hz * n / 48000.0;
                re += ir[(size_t) n] * std::cos (w);
                im -= ir[(size_t) n] * std::sin (w);
            }

            db.push_back (20.0 * std::log10 (std::sqrt (re * re + im * im) / 1.0e-3 + 1.0e-9));
        }

        return db;
    }

    // Hauteur des crêtes du peigne au-dessus de la médiane (résonance).
    double peakAboveMedian (std::vector<double> db)
    {
        const auto peak = *std::max_element (db.begin(), db.end());
        std::nth_element (db.begin(), db.begin() + (std::ptrdiff_t) db.size() / 2, db.end());
        return peak - db[db.size() / 2];
    }
}

TEST_CASE ("Flanger : 3 modes, Advanced = 7 réglages, plages de la spec", "[flanger]")
{
    Rig rig;
    const auto& info = rig.flanger.getInfo();
    REQUIRE (info.modes.size() == 3);
    CHECK (info.modes[0].name == "Smooth");
    CHECK (info.modes[1].name == "Vortex");
    CHECK (info.modes[2].name == "Metallic");
    CHECK (info.macroName == "Amount");

    juce::StringArray shown;

    for (const auto& group : info.groups)
        for (const auto& id : group.paramIds)
            shown.add (id.fromFirstOccurrenceOf ("flanger_", false, false));

    shown.sort (false);
    CHECK (shown.joinIntoString (" ") == "depth feedback manual mix output rate stereo");

    auto range = [&rig] (const char* id) { return rig.apvts->getParameterRange (id); };
    CHECK (range ("flanger_manual").start == 0.25f);
    CHECK (range ("flanger_manual").end == 6.0f);
    CHECK (range ("flanger_feedback").start == -70.0f);
    CHECK (range ("flanger_feedback").end == 70.0f);
    CHECK (range ("flanger_rate").start == 0.05f);
    CHECK (range ("flanger_rate").end == 5.0f);
    CHECK (range ("flanger_stereo").end == 100.0f);
    CHECK (rig.apvts->getParameter ("flanger_manual")->getName (20) == "Flanger Delay");
}

TEST_CASE ("Flanger : Amount 0 % = sec exact dans chaque mode, Advanced jamais modifié", "[flanger][amount]")
{
    for (int m = 0; m < 3; ++m)
    {
        Rig rig;
        rig.mode (m);
        rig.set ("flanger_macro", 0.0f);
        rig.flanger.reset();
        const auto out = rig.run ([] (int n, int ch) { return tone (n, ch, 48000.0); }, 30000);
        bool exact = true;

        for (int n = 4096; n < (int) out[0].size(); ++n)
            for (int ch = 0; ch < 2; ++ch)
                exact = exact && out[(size_t) ch][(size_t) n] == tone (n, ch, 48000.0);

        INFO ("mode " << rig.flanger.getInfo().modes[(size_t) m].name);
        CHECK (exact);

        const auto depth = rig.get ("flanger_depth"), feedback = rig.get ("flanger_feedback"), mix = rig.get ("flanger_mix");

        for (const auto amount : { 15.0f, 60.0f, 100.0f })
        {
            rig.set ("flanger_macro", amount);
            rig.run ([] (int n, int ch) { return tone (n, ch, 48000.0); }, 512);
            CHECK (rig.get ("flanger_depth") == depth);
            CHECK (rig.get ("flanger_feedback") == feedback);
            CHECK (rig.get ("flanger_mix") == mix);
        }
    }
}

TEST_CASE ("Flanger : Vortex plus intense que Smooth, même à Mix égal ; 100 % wet sans feedback = pas de peigne", "[flanger]")
{
    auto intensity = [] (int mode, bool sameMix)
    {
        Rig rig;
        rig.mode (mode);

        if (sameMix)
            rig.set ("flanger_mix", 50.0f);

        return peakAboveMedian (combResponse (rig));
    };

    const auto smooth = intensity (0, true), vortex = intensity (1, true);
    INFO ("crêtes au-dessus de la médiane : Smooth " << smooth << " dB, Vortex " << vortex << " dB");
    CHECK (vortex > smooth + 3.0);

    // 100 % wet, feedback 0 : un simple retard, réponse plate (le peigne n'existe qu'au mélange avec le sec).
    Rig rig;
    rig.mode (0);
    rig.set ("flanger_mix", 100.0f);
    rig.set ("flanger_feedback", 0.0f);
    const auto db = combResponse (rig);
    const auto [low, high] = std::minmax_element (db.begin(), db.end());
    INFO ("100 % wet : écart " << (*high - *low) << " dB");
    CHECK (*high - *low < 1.5);
}

TEST_CASE ("Flanger : réglages extrêmes stables, passage du feedback par zéro", "[flanger][fuzz]")
{
    for (const auto sampleRate : { 44100.0, 48000.0, 96000.0 })
        for (const auto feedback : { -70.0f, 70.0f })
            for (const auto delay : { 0.25f, 6.0f })
            {
                Rig rig (sampleRate);
                rig.mode (1);
                rig.set ("flanger_feedback", feedback);
                rig.set ("flanger_manual", delay);
                rig.set ("flanger_depth", 100.0f);
                rig.set ("flanger_rate", 5.0f);
                rig.set ("flanger_stereo", 100.0f);
                rig.set ("flanger_mix", 100.0f);
                const auto first = rig.run ([sampleRate] (int n, int ch) { return tone (n, ch, sampleRate); }, (int) sampleRate);
                rig.set ("flanger_feedback", -feedback);
                const auto second = rig.run ([sampleRate] (int n, int ch) { return tone (n, ch, sampleRate); }, (int) sampleRate);
                float peak = 0.0f;
                bool finite = true;

                for (const auto* part : { &first, &second })
                    for (const auto& channel : *part)
                        for (const auto v : channel)
                            finite = finite && std::isfinite (v), peak = juce::jmax (peak, std::abs (v));

                INFO (sampleRate << " Hz, feedback " << feedback << " %, delay " << delay << " ms : crête " << peak);
                CHECK (finite);
                CHECK (peak < 2.5f);
            }
}

TEST_CASE ("Flanger : anciens projets et anciens presets utilisateur convertis", "[flanger][state]")
{
    juce::ValueTree state ("CHRYSALIS");
    state.setProperty (StateIDs::version, 6, nullptr);

    auto add = [&state] (const char* id, float value)
    {
        juce::ValueTree node ("PARAM");
        node.setProperty ("id", id, nullptr);
        node.setProperty ("value", value, nullptr);
        state.appendChild (node, nullptr);
    };

    add ("flanger_on", 1.0f);
    add ("flanger_mode", 3.0f);  // Jet
    add ("flanger_macro", 45.0f);
    add ("flanger_stereo", 90.0f);  // degrés
    add ("flanger_feedback", -90.0f);

    juce::MemoryBlock block;
    juce::AudioProcessor::copyXmlToBinary (*state.createXml(), block);
    auto p = makeProcessor();
    p->setStateInformation (block.getData(), (int) block.getSize());
    auto value = [&p] (const char* id) { return p->apvts.getRawParameterValue (id)->load(); };
    CHECK (value ("flanger_mode") == 1.0f);  // Vortex
    CHECK (std::abs (value ("flanger_macro") - 90.0f) < 0.05f);
    CHECK (std::abs (value ("flanger_stereo") - 50.0f) < 0.05f);
    CHECK (value ("flanger_feedback") == -70.0f);

    juce::XmlElement xml ("ChrysalisPreset");
    xml.setAttribute ("formatVersion", 4);
    xml.createNewChildElement ("Chain")->setAttribute ("order", "flanger");
    auto* effect = xml.createNewChildElement ("Effect");
    effect->setAttribute ("id", "flanger");
    effect->setAttribute ("on", 1);
    effect->setAttribute ("mode", "Extreme");

    for (const auto& [id, v] : { std::pair { "macro", 20.0 }, std::pair { "stereo", 180.0 } })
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

    CHECK (values["flanger_mode"] == 2.0f);  // Extreme -> Metallic
    CHECK (values["flanger_macro"] == 40.0f);
    CHECK (std::abs (values["flanger_stereo"] - 100.0f) < 0.01f);
}
