// Phaser v13 P3 (spec d'Anis §2) : 3 modes (Vintage 4 étages, Liquid 8, Resonant 12) ; Amount 0 % = sec exact ; Amount ne
// touche pas à l'Advanced ; N étages réels = N / 2 creux au mélange 50 % ; 12 étages stables à 44,1 / 48 / 96 kHz avec
// feedback ±70 % ; somme mono sans trou avec Stereo élevé ; anciens projets et presets convertis.

#include "helpers/AudioTestHelpers.h"
#include "dsp/modules/VintagePhaser.h"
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
        VintagePhaser phaser;
        std::unique_ptr<juce::AudioProcessorValueTreeState> apvts;
        double rate;

        explicit Rig (double sampleRate = 48000.0) : rate (sampleRate)
        {
            juce::AudioProcessorValueTreeState::ParameterLayout layout;
            phaser.addParameters (layout);
            apvts = std::make_unique<juce::AudioProcessorValueTreeState> (host, nullptr, "State", std::move (layout));
            phaser.attach (*apvts);
            phaser.prepare ({ sampleRate, 256, 2 });
            set ("phaser_on", 1.0f);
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
            set ("phaser_mode", (float) index);

            for (const auto& [key, value] : phaser.getInfo().modes[(size_t) index].values)
                set ("phaser_" + key, value);
        }

        // Traite un signal (gauche, droite) par blocs de 256 ; renvoie les deux canaux.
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

                phaser.process (juce::dsp::AudioBlock<float> (buffer));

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
        return (float) (0.3 * std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * t + (ch == 1 ? 0.3 : 0.0))
                        + 0.2 * std::sin (2.0 * juce::MathConstants<double>::pi * 1700.0 * t));
    }

    // Nombre de creux profonds du mélange 50 % (balayage figé, sans feedback) : réponse à une impulsion, puis DFT.
    int notchCount (int stagesIndex)
    {
        Rig rig;
        rig.mode (0);
        rig.set ("phaser_stages", (float) stagesIndex);
        rig.set ("phaser_depth", 0.0f);
        rig.set ("phaser_feedback", 0.0f);
        rig.set ("phaser_stereo", 0.0f);
        rig.set ("phaser_mix", 50.0f);
        rig.set ("phaser_center", 1000.0f);
        rig.phaser.reset();
        rig.run ([] (int, int) { return 0.0f; }, 48000);  // les fondus d'allumage et d'étages se terminent

        constexpr int length = 8192;
        const auto ir = rig.run ([] (int n, int) { return n == 0 ? 1.0e-3f : 0.0f; }, length)[0];

        // Magnitude sur 20 Hz - 20 kHz, en échelle log (200 points).
        std::vector<double> db;

        for (int k = 0; k < 200; ++k)
        {
            const auto hz = 20.0 * std::pow (1000.0, k / 199.0);
            double re = 0.0, im = 0.0;

            for (int n = 0; n < length; ++n)
            {
                const auto w = 2.0 * juce::MathConstants<double>::pi * hz * n / 48000.0;
                re += ir[(size_t) n] * std::cos (w);
                im -= ir[(size_t) n] * std::sin (w);
            }

            db.push_back (20.0 * std::log10 (std::sqrt (re * re + im * im) / 1.0e-3 + 1.0e-9));
        }

        int notches = 0;

        for (size_t k = 1; k + 1 < db.size(); ++k)
            if (db[k] < db[k - 1] && db[k] <= db[k + 1] && db[k] < -12.0)
                ++notches;

        return notches;
    }
}

TEST_CASE ("Phaser : 3 modes, Advanced = 8 réglages, plages de la spec", "[phaser]")
{
    Rig rig;
    const auto& info = rig.phaser.getInfo();
    REQUIRE (info.modes.size() == 3);
    CHECK (info.modes[0].name == "Vintage");
    CHECK (info.modes[1].name == "Liquid");
    CHECK (info.modes[2].name == "Resonant");
    CHECK (info.name == "Phaser");
    CHECK (info.macroName == "Amount");

    juce::StringArray shown;

    for (const auto& group : info.groups)
        for (const auto& id : group.paramIds)
            shown.add (id.fromFirstOccurrenceOf ("phaser_", false, false));

    shown.sort (false);
    CHECK (shown.joinIntoString (" ") == "center depth feedback mix output rate stages stereo");

    auto range = [&rig] (const char* id) { return rig.apvts->getParameterRange (id); };
    CHECK (range ("phaser_feedback").start == -70.0f);
    CHECK (range ("phaser_feedback").end == 70.0f);
    CHECK (range ("phaser_center").start == 80.0f);
    CHECK (range ("phaser_center").end == 8000.0f);
    CHECK (range ("phaser_rate").start == 0.05f);
    CHECK (range ("phaser_rate").end == 8.0f);

    const float stages[] { 0.0f, 2.0f, 3.0f };

    for (int m = 0; m < 3; ++m)
    {
        rig.mode (m);
        CHECK (rig.get ("phaser_stages") == stages[m]);
    }
}

TEST_CASE ("Phaser : Amount 0 % = sec exact dans chaque mode, Advanced jamais modifié", "[phaser][amount]")
{
    for (int m = 0; m < 3; ++m)
    {
        Rig rig;
        rig.mode (m);
        rig.set ("phaser_macro", 0.0f);
        rig.phaser.reset();
        const auto out = rig.run ([] (int n, int ch) { return tone (n, ch, 48000.0); }, 30000);
        bool exact = true;

        for (int n = 4096; n < (int) out[0].size(); ++n)
            for (int ch = 0; ch < 2; ++ch)
                exact = exact && out[(size_t) ch][(size_t) n] == tone (n, ch, 48000.0);

        INFO ("mode " << rig.phaser.getInfo().modes[(size_t) m].name);
        CHECK (exact);

        const auto depth = rig.get ("phaser_depth"), feedback = rig.get ("phaser_feedback"), mix = rig.get ("phaser_mix");

        for (const auto amount : { 20.0f, 70.0f, 100.0f })
        {
            rig.set ("phaser_macro", amount);
            rig.run ([] (int n, int ch) { return tone (n, ch, 48000.0); }, 512);
            CHECK (rig.get ("phaser_depth") == depth);
            CHECK (rig.get ("phaser_feedback") == feedback);
            CHECK (rig.get ("phaser_mix") == mix);
        }
    }
}

TEST_CASE ("Phaser : 4 / 6 / 8 / 12 étages réels = 2 / 3 / 4 / 6 creux au mélange 50 %", "[phaser]")
{
    const int expected[] { 2, 3, 4, 6 };

    for (int s = 0; s < 4; ++s)
    {
        const auto notches = notchCount (s);
        INFO ("Stages index " << s << " : " << notches << " creux");
        CHECK (notches == expected[s]);
    }
}

TEST_CASE ("Phaser : 12 étages stables à 44,1 / 48 / 96 kHz, feedback ±70 % et passage par zéro", "[phaser][fuzz]")
{
    for (const auto sampleRate : { 44100.0, 48000.0, 96000.0 })
        for (const auto feedback : { -70.0f, 0.0f, 70.0f })
        {
            Rig rig (sampleRate);
            rig.mode (2);
            rig.set ("phaser_feedback", feedback);
            rig.set ("phaser_depth", 100.0f);
            rig.set ("phaser_rate", 8.0f);
            rig.set ("phaser_center", 8000.0f);
            const auto out = rig.run ([sampleRate] (int n, int ch) { return tone (n, ch, sampleRate); }, (int) sampleRate);

            // Le feedback traverse zéro pendant le son.
            rig.set ("phaser_feedback", -feedback);
            const auto second = rig.run ([sampleRate] (int n, int ch) { return tone (n, ch, sampleRate); }, (int) sampleRate);
            float peak = 0.0f;
            bool finite = true;

            for (const auto* part : { &out, &second })
                for (const auto& channel : *part)
                    for (const auto v : channel)
                        finite = finite && std::isfinite (v), peak = juce::jmax (peak, std::abs (v));

            INFO (sampleRate << " Hz, feedback " << feedback << " % : crête " << peak);
            CHECK (finite);
            CHECK (peak < 2.5f);
        }
}

TEST_CASE ("Phaser : somme mono avec Stereo 100 % sans trou de niveau", "[phaser]")
{
    for (int m = 0; m < 3; ++m)
    {
        Rig rig;
        rig.mode (m);
        rig.set ("phaser_stereo", 100.0f);
        const auto out = rig.run ([] (int n, int) { return tone (n, 0, 48000.0); }, 96000);
        double in = 0.0, mono = 0.0;

        for (size_t i = 24000; i < out[0].size(); ++i)
        {
            const auto x = tone ((int) i, 0, 48000.0);
            const auto s = 0.5f * (out[0][i] + out[1][i]);
            in += x * x;
            mono += s * s;
        }

        const auto db = 10.0 * std::log10 (mono / in);
        INFO ("mode " << m << " : somme mono " << db << " dB");
        CHECK (db > -6.0);
    }
}

TEST_CASE ("Phaser : anciens projets et anciens presets utilisateur convertis", "[phaser][state]")
{
    juce::ValueTree state ("CHRYSALIS");
    state.setProperty (StateIDs::version, 5, nullptr);

    auto add = [&state] (const char* id, float value)
    {
        juce::ValueTree node ("PARAM");
        node.setProperty ("id", id, nullptr);
        node.setProperty ("value", value, nullptr);
        state.appendChild (node, nullptr);
    };

    add ("phaser_on", 1.0f);
    add ("phaser_mode", 3.0f);  // Glass
    add ("phaser_macro", 40.0f);
    add ("phaser_feedback", -90.0f);

    juce::MemoryBlock block;
    juce::AudioProcessor::copyXmlToBinary (*state.createXml(), block);
    auto p = makeProcessor();
    p->setStateInformation (block.getData(), (int) block.getSize());
    auto value = [&p] (const char* id) { return p->apvts.getRawParameterValue (id)->load(); };
    CHECK (value ("phaser_mode") == 1.0f);  // Glass -> Liquid
    CHECK (std::abs (value ("phaser_macro") - 80.0f) < 0.05f);
    CHECK (value ("phaser_feedback") == -70.0f);  // ramené dans la plage

    juce::XmlElement xml ("ChrysalisPreset");
    xml.setAttribute ("formatVersion", 3);
    xml.createNewChildElement ("Chain")->setAttribute ("order", "phaser");
    auto* effect = xml.createNewChildElement ("Effect");
    effect->setAttribute ("id", "phaser");
    effect->setAttribute ("on", 1);
    effect->setAttribute ("mode", "Deep");
    auto* param = effect->createNewChildElement ("Param");
    param->setAttribute ("id", "macro");
    param->setAttribute ("value", 30.0);

    PresetFormat::Loaded loaded;
    REQUIRE (PresetFormat::read (xml, p->apvts, p->getRack(), loaded));
    std::map<juce::String, float> values;

    for (const auto& [id, v] : loaded.preset.values)
        values[id] = v;

    CHECK (values["phaser_mode"] == 2.0f);  // Deep -> Resonant
    CHECK (values["phaser_macro"] == 60.0f);
}
