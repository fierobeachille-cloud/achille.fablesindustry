#include "helpers/AudioTestHelpers.h"

#include <catch2/catch_test_macros.hpp>

#include <set>

using namespace TestAudio;

namespace
{
    // Erreur max entre la sortie et l'entrée retardée de la latence du plugin.
    float maxErrorAgainstDelayedInput (ChrysalisProcessor& p, int blocks)
    {
        const auto latency = p.getLatencySamples();
        Source saw;
        saw.saw = true;
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        std::vector<float> history;
        float maxError = 0.0f;

        for (int b = 0; b < blocks; ++b)
        {
            saw.fill (buffer, defaultBlock);

            for (int i = 0; i < defaultBlock; ++i)
                history.push_back (buffer.getSample (0, i));

            p.processBlock (buffer, midi);

            // On ignore les premiers blocs (fondu de bypass).
            if (b < 10)
                continue;

            for (int i = 0; i < defaultBlock; ++i)
            {
                const auto index = (size_t) (b * defaultBlock + i - latency);
                maxError = juce::jmax (maxError, std::abs (buffer.getSample (0, i) - history[index]));
            }
        }

        return maxError;
    }
}

TEST_CASE ("Bypass global : la sortie est exactement l'entrée (latence comprise)", "[bypass]")
{
    auto p = makeProcessor();
    loadPreset (*p, "Midnight Bloom");
    set (*p, ParamIDs::bypass, 1.0f);
    CHECK (p->getBypassParameter() != nullptr);
    CHECK (maxErrorAgainstDelayedInput (*p, 60) < 1.0e-6f);
}

TEST_CASE ("Bypass global : activer et couper sans clic", "[bypass][clicks]")
{
    for (auto preset : { "Dark Orchidae", "Midnight Bloom", "Neon Dahlia" })
    {
        bool finite = true;
        const auto on = transitionRatio ([preset] (ChrysalisProcessor& q) { loadPreset (q, preset); },
                                         [] (ChrysalisProcessor& q) { set (q, ParamIDs::bypass, 1.0f); }, finite);
        const auto off = transitionRatio ([preset] (ChrysalisProcessor& q) { loadPreset (q, preset); set (q, ParamIDs::bypass, 1.0f); },
                                          [] (ChrysalisProcessor& q) { set (q, ParamIDs::bypass, 0.0f); }, finite);
        INFO (preset << " : bypass x" << on << ", retour x" << off);
        CHECK (finite);
        CHECK (on < clickThreshold);
        CHECK (off < clickThreshold);
    }
}

TEST_CASE ("Charger un preset ne touche pas au bypass", "[bypass][presets]")
{
    auto p = makeProcessor();
    set (*p, ParamIDs::bypass, 1.0f);
    loadPreset (*p, "Glass Iris");
    CHECK (p->apvts.getRawParameterValue (ParamIDs::bypass)->load() >= 0.5f);
}

TEST_CASE ("Dry / Wet à 0 : l'entrée exacte, latence comprise, même avec la distorsion", "[macros]")
{
    for (auto preset : { "Glass Iris", "Dark Orchidae" })  // sans puis avec latence (distorsion suréchantillonnée)
    {
        auto p = makeProcessor();
        loadPreset (*p, preset);
        set (*p, ParamIDs::amount, 0.0f);
        INFO (preset);
        CHECK (maxErrorAgainstDelayedInput (*p, 60) < 1.0e-4f);
    }
}

TEST_CASE ("Dry / Wet : mélange de toute la chaîne, sans toucher au Mix des modules", "[macros]")
{
    // À 50 %, la sortie est exactement la moyenne de l'entrée (alignée) et de la sortie à 100 %.
    auto render = [] (float dryWet)
    {
        auto p = makeProcessor();
        loadPreset (*p, "Neon Dahlia");
        set (*p, ParamIDs::amount, dryWet);
        Source saw;
        saw.saw = true;
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        std::vector<float> out;

        for (int b = 0; b < 40; ++b)
        {
            saw.fill (buffer, defaultBlock);
            p->processBlock (buffer, midi);

            for (int i = 0; i < defaultBlock; ++i)
                out.push_back (buffer.getSample (0, i));
        }

        return std::make_pair (out, p->getLatencySamples());
    };

    const auto [wet, latency] = render (100.0f);
    const auto [dry, unused] = render (0.0f);
    const auto [half, unused2] = render (50.0f);
    juce::ignoreUnused (latency, unused, unused2);

    float maxError = 0.0f;

    for (size_t i = (size_t) defaultBlock * 10; i < wet.size(); ++i)
        maxError = juce::jmax (maxError, std::abs (half[i] - 0.5f * (wet[i] + dry[i])));

    CHECK (maxError < 1.0e-4f);
}

TEST_CASE ("Anciens projets : Amount et Color convertis", "[state]")
{
    auto oldState = [] (float amount, float color, bool eqOn)
    {
        juce::ValueTree state ("CHRYSALIS");
        state.setProperty (StateIDs::chain, "chorus phaser eq dist halftime", nullptr);

        auto add = [&state] (const char* id, float value)
        {
            juce::ValueTree node ("PARAM");
            node.setProperty ("id", id, nullptr);
            node.setProperty ("value", value, nullptr);
            state.appendChild (node, nullptr);
        };

        add ("amount", amount);
        add ("color", color);
        add ("chorus_on", 1.0f);
        add ("chorus_mix", 60.0f);
        add ("eq_on", eqOn ? 1.0f : 0.0f);
        add ("eq_tilt", eqOn ? 2.0f : 0.0f);

        juce::MemoryBlock block;
        juce::AudioProcessor::copyXmlToBinary (*state.createXml(), block);
        return block;
    };

    auto value = [] (ChrysalisProcessor& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); };

    SECTION ("Amount 50 % : reporté dans les Mix, Dry / Wet à 100 %")
    {
        auto p = makeProcessor();
        const auto block = oldState (50.0f, 50.0f, false);
        p->setStateInformation (block.getData(), (int) block.getSize());
        CHECK (std::abs (value (*p, "chorus_mix") - 30.0f) < 0.1f);
        CHECK (std::abs (value (*p, "amount") - 100.0f) < 0.01f);
        CHECK (value (*p, "eq_on") < 0.5f);  // Color neutre : rien d'autre ne change
    }

    SECTION ("Color 100 %, EQ éteint : EQ allumé neutre avec la pente, en fin de chaîne")
    {
        auto p = makeProcessor();
        const auto block = oldState (100.0f, 100.0f, false);
        p->setStateInformation (block.getData(), (int) block.getSize());
        CHECK (value (*p, "eq_on") >= 0.5f);
        CHECK (std::abs (value (*p, "eq_tilt") - 6.0f) < 0.05f);
        CHECK (p->apvts.state.getProperty (StateIDs::chain).toString().endsWith ("eq"));
        CHECK ((int) p->apvts.state.getProperty (StateIDs::version) == currentStateVersion);
    }

    SECTION ("Color 0 %, EQ allumé : la pente s'ajoute au Tilt existant")
    {
        auto p = makeProcessor();
        const auto block = oldState (100.0f, 0.0f, true);
        p->setStateInformation (block.getData(), (int) block.getSize());
        CHECK (std::abs (value (*p, "eq_tilt") - (2.0f - 6.0f)) < 0.05f);
    }

    SECTION ("un état à jour n'est pas modifié")
    {
        auto p = makeProcessor();
        set (*p, ParamIDs::amount, 40.0f);
        juce::MemoryBlock block;
        p->getStateInformation (block);
        auto q = makeProcessor();
        q->setStateInformation (block.getData(), (int) block.getSize());
        CHECK (std::abs (value (*q, "amount") - 40.0f) < 0.01f);
    }
}

TEST_CASE ("Tone EQ : la pente (Tilt) bascule autour de 1 kHz", "[eq]")
{
    // Sinus pur à travers l'EQ avec Tilt +6 dB : ~0 dB à 1 kHz, graves plus bas, aigus plus hauts.
    auto gainAt = [] (double frequency)
    {
        auto p = makeProcessor();
        set (*p, "eq_on", 1.0f);
        set (*p, "eq_tilt", 6.0f);
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        double phase = 0.0, inSquares = 0.0, outSquares = 0.0;

        for (int b = 0; b < blocksFor (1.0); ++b)
        {
            for (int i = 0; i < defaultBlock; ++i)
            {
                phase += frequency / defaultRate;
                const auto v = (float) (0.25 * std::sin (juce::MathConstants<double>::twoPi * phase));
                buffer.setSample (0, i, v);
                buffer.setSample (1, i, v);

                if (b > 10)
                    inSquares += v * v;
            }

            p->processBlock (buffer, midi);

            if (b > 10)
                for (int i = 0; i < defaultBlock; ++i)
                    outSquares += buffer.getSample (0, i) * buffer.getSample (0, i);
        }

        return 10.0 * std::log10 (outSquares / inSquares);
    };

    const auto atPivot = gainAt (1000.0);
    const auto low = gainAt (100.0);
    const auto high = gainAt (10000.0);
    INFO ("100 Hz " << low << " dB, 1 kHz " << atPivot << " dB, 10 kHz " << high << " dB");
    CHECK (std::abs (atPivot) < 0.6);
    CHECK (low < -1.5);
    CHECK (high > 1.5);
}

TEST_CASE ("Modes crantés : chaque mode pose ses réglages et sonne propre", "[modes]")
{
    auto p = makeProcessor();
    const auto& modules = p->getRack().getModules();

    for (int m = 0; m < (int) modules.size(); ++m)
    {
        const auto& info = modules[(size_t) m]->getInfo();
        REQUIRE (! info.modes.empty());

        for (int mode = 0; mode < (int) info.modes.size(); ++mode)
        {
            auto q = makeProcessor();
            set (*q, info.onParamId, 1.0f);
            q->selectMode (m, mode);

            CHECK ((int) q->apvts.getRawParameterValue (info.modeParamId)->load() == mode);

            for (const auto& [suffix, value] : info.modes[(size_t) mode].values)
            {
                auto* parameter = q->apvts.getParameter (info.id + "_" + suffix);
                REQUIRE (parameter != nullptr);
                CHECK (std::abs (parameter->convertFrom0to1 (parameter->getValue()) - value) < 0.05f);
            }

            Source saw;
            saw.saw = true;
            Stats warm, s;
            process (*q, &saw, blocksFor (0.3), warm);
            process (*q, &saw, blocksFor (1.0), s);
            INFO (info.name.toStdString() << " / " << info.modes[(size_t) mode].name.toStdString() << " : " << s.gainDb() << " dB");
            CHECK (s.finite);
            CHECK (std::abs (s.gainDb()) < 6.0);
            CHECK (s.peak < 2.0f);
        }
    }
}

TEST_CASE ("Macros nommées : sans clic d'un bout à l'autre", "[macros][clicks]")
{
    auto p = makeProcessor();

    for (const auto& module : p->getRack().getModules())
    {
        const auto info = module->getInfo();

        if (info.macroParamId.isEmpty())
            continue;  // halftime : pas de macro (division, vitesse et caractère seulement)

        bool finite = true;
        const auto ratio = transitionRatio ([info] (ChrysalisProcessor& q) { set (q, info.onParamId, 1.0f); set (q, info.macroParamId, 0.0f); },
                                            [info] (ChrysalisProcessor& q) { set (q, info.macroParamId, 100.0f); }, finite);
        INFO (info.macroName.toStdString() << " 0 -> 100 : x" << ratio);
        CHECK (finite);
        CHECK (ratio < clickThreshold);
    }
}

namespace
{
    // Aides pour les tests du dé (brief v12 §1).
    struct DiceProbe
    {
        ChrysalisProcessor& p;

        const std::vector<std::unique_ptr<EffectModule>>& modules() const { return p.getRack().getModules(); }

        bool isOn (size_t i) const { return p.apvts.getRawParameterValue (modules()[i]->getInfo().onParamId)->load() >= 0.5f; }

        int countOn() const
        {
            int on = 0;

            for (size_t i = 0; i < modules().size(); ++i)
                on += isOn (i) ? 1 : 0;

            return on;
        }

        // Tous les réglages d'un module (valeurs normalisées).
        std::vector<float> snapshot (size_t i) const
        {
            std::vector<float> values;
            const auto prefix = modules()[i]->getInfo().id + "_";

            for (auto* parameter : p.getParameters())
                if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter))
                    if (ranged->getParameterID().startsWith (prefix))
                        values.push_back (std::isfinite (ranged->getValue()) ? ranged->getValue() : -1.0f);

            return values;
        }

        int slotOf (int index) const
        {
            const auto order = p.getRack().getOrder();
            return (int) (std::find (order.begin(), order.end(), index) - order.begin());
        }
    };
}

TEST_CASE ("Dé : deux types seulement, anciens types convertis (v12 §1.1)", "[macros][dice]")
{
    using Mode = ChrysalisProcessor::DiceMode;
    CHECK (ChrysalisProcessor::diceModeName (Mode::activeOnly) == "Active FX Only");
    CHECK (ChrysalisProcessor::diceModeName (Mode::allFx) == "All FX");

    // Anciennes valeurs : 0 Active, 1 All effects, 2 Shuffle, 3 Total, 4 Gentle.
    CHECK (ChrysalisProcessor::diceModeFromLegacy (0) == Mode::activeOnly);
    CHECK (ChrysalisProcessor::diceModeFromLegacy (1) == Mode::allFx);
    CHECK (ChrysalisProcessor::diceModeFromLegacy (2) == Mode::activeOnly);
    CHECK (ChrysalisProcessor::diceModeFromLegacy (3) == Mode::allFx);
    CHECK (ChrysalisProcessor::diceModeFromLegacy (4) == Mode::activeOnly);

    // Le type est mémorisé par instance, avec le projet.
    auto p = makeProcessor();
    p->setDiceMode (Mode::allFx);
    juce::MemoryBlock data;
    p->getStateInformation (data);
    auto q = makeProcessor();
    q->setStateInformation (data.getData(), (int) data.getSize());
    CHECK (q->getDiceMode() == Mode::allFx);
}

TEST_CASE ("Dé Active FX Only : ordre intact, effets éteints intacts, colonne = effets allumés", "[macros][dice]")
{
    using Mode = ChrysalisProcessor::DiceMode;
    auto p = makeProcessor();
    DiceProbe probe { *p };
    juce::Random random (11);
    loadPreset (*p, "Midnight Bloom");

    const auto order = p->getRack().getOrder();
    std::vector<bool> wasOn;
    std::vector<std::vector<float>> offSettings;

    for (size_t i = 0; i < probe.modules().size(); ++i)
    {
        wasOn.push_back (probe.isOn (i));
        offSettings.push_back (probe.snapshot (i));
    }

    bool settingsChanged = false;

    for (int roll = 0; roll < 100; ++roll)
    {
        p->randomize (Mode::activeOnly, random);
        CHECK (p->getRack().getOrder() == order);

        const auto visible = p->getVisibleModules();

        for (size_t i = 0; i < probe.modules().size(); ++i)
        {
            CHECK (probe.isOn (i) == wasOn[i]);
            CHECK (visible[i] == (wasOn[i] || probe.modules()[i]->getInfo().featured));  // Mutation : toujours affichée

            if (! wasOn[i])
                CHECK (probe.snapshot (i) == offSettings[i]);
            else
                settingsChanged = settingsChanged || probe.snapshot (i) != offSettings[i];
        }
    }

    CHECK (settingsChanged);
}

TEST_CASE ("Dé All FX : 2 à 4 effets, verrous respectés, colonne et undo (v12 §1.2 à 1.4)", "[macros][dice]")
{
    using Mode = ChrysalisProcessor::DiceMode;
    auto p = makeProcessor();
    DiceProbe probe { *p };
    juce::Random random (22);
    loadPreset (*p, "Midnight Bloom");

    const auto phaser = p->getRack().indexOf ("phaser");
    p->setModuleLocked (phaser, true);
    const auto lockedSettings = probe.snapshot ((size_t) phaser);
    const bool lockedOn = probe.isOn ((size_t) phaser);
    const auto lockedSlot = probe.slotOf (phaser);
    const bool lockedVisible = p->getVisibleModules()[(size_t) phaser];

    for (int roll = 0; roll < 200; ++roll)
    {
        p->randomize (Mode::allFx, random);

        CHECK (probe.countOn() >= 2);
        CHECK (probe.countOn() <= 4);
        CHECK (probe.snapshot ((size_t) phaser) == lockedSettings);
        CHECK (probe.isOn ((size_t) phaser) == lockedOn);
        CHECK (probe.slotOf (phaser) == lockedSlot);

        const auto visible = p->getVisibleModules();

        for (size_t i = 0; i < probe.modules().size(); ++i)
        {
            INFO ("module " << probe.modules()[i]->getInfo().id);
            CHECK (visible[i] == ((int) i == phaser ? lockedVisible : probe.isOn (i) || probe.modules()[i]->getInfo().featured));
        }
    }

    // Un seul undo annule tout le tirage : réglages, effets allumés, ordre et affichage.
    const auto before = p->apvts.copyState();
    p->getHistory().beginGesture();
    p->randomize (Mode::allFx, random);
    p->getHistory().endGesture();
    p->getHistory().undo();
    CHECK (p->apvts.copyState().isEquivalentTo (before));
}

TEST_CASE ("Dé All FX : un seul effet d'espace, en fin de chaîne ; jamais Chorus + Phaser + Flanger (v12 §1.5)", "[macros][dice]")
{
    using Mode = ChrysalisProcessor::DiceMode;
    auto p = makeProcessor();
    DiceProbe probe { *p };
    juce::Random random (33);
    const auto& modules = probe.modules();
    auto isSpace = [&] (int index) { return modules[(size_t) index]->getInfo().category == ModuleCategory::space; };

    const auto& family = ChrysalisProcessor::diceFamilies().front();
    std::set<int> familyCountsSeen;

    for (int roll = 0; roll < 1000; ++roll)
    {
        p->randomize (Mode::allFx, random);

        int spaceOn = 0, familyOn = 0;

        for (int i = 0; i < (int) modules.size(); ++i)
        {
            if (! probe.isOn ((size_t) i))
                continue;

            spaceOn += isSpace (i) ? 1 : 0;
            familyOn += family.ids.contains (modules[(size_t) i]->getInfo().id) ? 1 : 0;
        }

        CHECK (spaceOn <= 1);
        CHECK (familyOn <= family.maxOn);
        familyCountsSeen.insert (familyOn);

        // Les effets d'espace après tous les autres dans la chaîne (rien n'est verrouillé ici).
        bool seenSpace = false;

        for (auto index : p->getRack().getOrder())
        {
            if (isSpace (index))
                seenSpace = true;
            else if (seenSpace && ! p->getRack().getModules()[(size_t) index]->getInfo().featured)  // Mutation garde sa place
                FAIL_CHECK ("effet d'espace avant un autre effet");
        }
    }

    // Les chaînes à 0, 1 et 2 effets de la famille apparaissent toutes.
    CHECK (familyCountsSeen.count (0) == 1);
    CHECK (familyCountsSeen.count (1) == 1);
    CHECK (familyCountsSeen.count (2) == 1);
}

TEST_CASE ("Dé : Active FX Only n'éteint pas une famille déjà toute allumée ; All FX respecte les verrous", "[macros][dice]")
{
    using Mode = ChrysalisProcessor::DiceMode;
    auto p = makeProcessor();
    DiceProbe probe { *p };
    juce::Random random (44);
    const auto chorus = (size_t) p->getRack().indexOf ("chorus");
    const auto phaser = (size_t) p->getRack().indexOf ("phaser");

    // Active FX Only : ce qui est allumé reste allumé (la règle ne vaut que pour ce que le dé allume).
    set (*p, "chorus_on", 1.0f);
    set (*p, "phaser_on", 1.0f);
    p->randomize (Mode::activeOnly, random);
    CHECK (probe.isOn (chorus));
    CHECK (probe.isOn (phaser));

    // All FX : deux effets de la famille verrouillés allumés : le troisième (s'il existe) ne peut pas s'allumer.
    p->setModuleLocked ((int) chorus, true);
    p->setModuleLocked ((int) phaser, true);

    for (int roll = 0; roll < 100; ++roll)
    {
        p->randomize (Mode::allFx, random);
        CHECK (probe.isOn (chorus));
        CHECK (probe.isOn (phaser));

        if (const auto flanger = p->getRack().indexOf ("flanger"); flanger >= 0)
            CHECK_FALSE (probe.isOn ((size_t) flanger));
    }
}

TEST_CASE ("Dé : vingt tirages All FX de suite restent stables", "[macros][dice]")
{
    auto p = makeProcessor();
    juce::Random random (55);
    loadPreset (*p, "Dark Orchidae");
    Source saw;
    saw.saw = true;
    Stats s;

    for (int i = 0; i < 20; ++i)
    {
        p->randomize (ChrysalisProcessor::DiceMode::allFx, random);
        process (*p, &saw, 20, s);
    }

    CHECK (s.finite);
    CHECK (s.peak < 2.5f);
}
