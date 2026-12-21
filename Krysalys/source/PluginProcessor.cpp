#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "state/ParameterWrite.h"

#include <random>

namespace
{
    constexpr float minGainDb = -60.0f; // en dessous : silence
    constexpr float maxGainDb = 12.0f;
}

ChrysalisProcessor::ChrysalisProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "CHRYSALIS", createParameterLayout())
{
    outputGainDb = apvts.getRawParameterValue (ParamIDs::outputGain);
    amountParam = apvts.getRawParameterValue (ParamIDs::amount);
    bypassParam = apvts.getRawParameterValue (ParamIDs::bypass);
    matchParam = apvts.getRawParameterValue (ParamIDs::optionMatch);
    limiterParam = apvts.getRawParameterValue (ParamIDs::optionLimiter);
    monoParam = apvts.getRawParameterValue (ParamIDs::optionMono);
    ecoParam = apvts.getRawParameterValue (ParamIDs::optionEco);
    bypassParameter = apvts.getParameter (ParamIDs::bypass);
    rack.attach (apvts);

    apvts.state.setProperty (StateIDs::chain, rack.orderToString (rack.getDefaultOrder()), nullptr);
    apvts.state.setProperty (StateIDs::version, currentStateVersion, nullptr);
    apvts.state.addListener (this);

    startTimerHz (5);

    if (diagnostics.isActive())
    {
        addListener (&diagnostics);
        presets.onBeforeLoad = [this] (const juce::String& name) { diagnostics.event ("preset : " + name); };
    }
}

ChrysalisProcessor::~ChrysalisProcessor()
{
    stopTimer();

    if (diagnostics.isActive())
        removeListener (&diagnostics);

    apvts.state.removeListener (this);
}

double ChrysalisProcessor::getTailLengthSeconds() const
{
    // 10 s au moins (delay, halftime) ; plus si une reverb longue est allumée.
    auto tail = 10.0;

    for (const auto& module : rack.getModules())
        if (module->isProcessing())
            tail = juce::jmax (tail, module->getTailSeconds());

    return tail;
}

void ChrysalisProcessor::releaseResources()
{
    diagnostics.event ("releaseResources");
}

void ChrysalisProcessor::valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& property)
{
    if (tree == apvts.state && property == StateIDs::chain)
        updateChainFromState();
}

void ChrysalisProcessor::updateChainFromState()
{
    // Un projet sans ordre enregistré (ancienne version) garde l'ordre par défaut.
    rack.setOrder (rack.orderFromString (apvts.state.getProperty (StateIDs::chain).toString()));
}

void ChrysalisProcessor::moveModule (int moduleIndex, int delta)
{
    auto order = rack.getOrder();
    const auto it = std::find (order.begin(), order.end(), moduleIndex);

    if (it == order.end())
        return;

    const auto from = (int) std::distance (order.begin(), it);
    const auto to = from + delta;

    if (! juce::isPositiveAndBelow (to, (int) order.size()))
        return;

    std::swap (order[(size_t) from], order[(size_t) to]);
    apvts.state.setProperty (StateIDs::chain, rack.orderToString (order), nullptr);
}

void ChrysalisProcessor::setParameter (const juce::String& id, float value)
{
    ParameterWrite::real (apvts, id, value);
}

void ChrysalisProcessor::selectMode (int moduleIndex, int modeIndex)
{
    if (! juce::isPositiveAndBelow (moduleIndex, (int) rack.getModules().size()))
        return;

    const auto& info = rack.getModules()[(size_t) moduleIndex]->getInfo();

    if (! juce::isPositiveAndBelow (modeIndex, (int) info.modes.size()))
        return;

    setParameter (info.modeParamId, (float) modeIndex);

    for (const auto& [suffix, value] : info.modes[(size_t) modeIndex].values)
        setParameter (info.id + "_" + suffix, value);
}

void ChrysalisProcessor::setChainOrder (const std::vector<int>& order)
{
    apvts.state.setProperty (StateIDs::chain, rack.orderToString (order), nullptr);
}

std::vector<bool> ChrysalisProcessor::getVisibleModules() const
{
    const auto& modules = rack.getModules();
    std::vector<bool> visible;

    // Pas encore de liste dans l'état : les effets « visibles par défaut ».
    if (! apvts.state.hasProperty (StateIDs::visible))
    {
        for (const auto& m : modules)
            visible.push_back (m->getInfo().visibleByDefault || m->getInfo().featured);

        return visible;
    }

    const auto ids = ModuleSets::parse (apvts.state.getProperty (StateIDs::visible));

    // Effet vedette : toujours affiché (son panneau ne se masque pas), jamais coupé parce que masqué.
    for (const auto& m : modules)
        visible.push_back (m->getInfo().featured || ids.contains (m->getInfo().id));

    return visible;
}

void ChrysalisProcessor::setModuleVisible (int moduleIndex, bool shouldBeVisible)
{
    const auto& modules = rack.getModules();

    if (! juce::isPositiveAndBelow (moduleIndex, (int) modules.size()) || modules[(size_t) moduleIndex]->getInfo().featured)
        return;

    const auto visible = getVisibleModules();
    juce::StringArray ids;

    for (size_t i = 0; i < modules.size(); ++i)
        if ((int) i == moduleIndex ? shouldBeVisible : visible[i])
            ids.add (modules[i]->getInfo().id);

    apvts.state.setProperty (StateIDs::visible, ModuleSets::format (ids), nullptr);

    // Masqué = éteint (fondu du module, sans clic) : il ne coûte plus rien.
    if (! shouldBeVisible)
        setParameter (modules[(size_t) moduleIndex]->getInfo().onParamId, 0.0f);
}

juce::StringArray ChrysalisProcessor::getVisibleIds() const
{
    juce::StringArray ids;
    const auto visible = getVisibleModules();

    for (size_t i = 0; i < visible.size(); ++i)
        if (visible[i])
            ids.add (rack.getModules()[i]->getInfo().id);

    return ids;
}

bool ChrysalisProcessor::loadUserPreset (const UserPresetLibrary::Entry& entry)
{
    PresetFormat::Loaded loaded;

    if (! userPresets.load (entry, apvts, rack, loaded))
        return false;

    loaded.preset.name = entry.name;
    presets.apply (loaded.preset, &loaded.visible);
    return true;
}

UserPresetLibrary::SaveResult ChrysalisProcessor::saveUserPreset (const juce::String& name, const juce::String& category,
                                                                  const juce::StringArray& tags, bool overwrite)
{
    const auto result = userPresets.save (name, category, tags, apvts, rack, getVisibleIds(), overwrite);

    // Le preset enregistré devient le preset courant, « non modifié ».
    if (result == UserPresetLibrary::SaveResult::saved)
    {
        apvts.state.setProperty (StateIDs::preset, name.trim(), nullptr);
        apvts.state.setProperty (StateIDs::presetSource, "user", nullptr);
        presets.markClean();
    }

    return result;
}

std::vector<bool> ChrysalisProcessor::getLockedModules() const
{
    const auto ids = ModuleSets::parse (apvts.state.getProperty (StateIDs::locked));
    std::vector<bool> locked;

    for (const auto& m : rack.getModules())
        locked.push_back (ids.contains (m->getInfo().id));

    return locked;
}

void ChrysalisProcessor::setModuleLocked (int moduleIndex, bool shouldBeLocked)
{
    const auto& modules = rack.getModules();

    if (! juce::isPositiveAndBelow (moduleIndex, (int) modules.size()))
        return;

    auto ids = ModuleSets::parse (apvts.state.getProperty (StateIDs::locked));
    const auto& id = modules[(size_t) moduleIndex]->getInfo().id;
    ids.removeString (id);

    if (shouldBeLocked)
        ids.add (id);

    apvts.state.setProperty (StateIDs::locked, ModuleSets::format (ids), nullptr);
}

juce::String ChrysalisProcessor::diceModeName (DiceMode mode)
{
    return mode == DiceMode::allFx ? "All FX" : "Active FX Only";
}

ChrysalisProcessor::DiceMode ChrysalisProcessor::diceModeFromLegacy (int legacyIndex) noexcept
{
    // All effects (1) et Total (3) changeaient les effets allumés : All FX. Les autres : Active FX Only.
    return legacyIndex == 1 || legacyIndex == 3 ? DiceMode::allFx : DiceMode::activeOnly;
}

ChrysalisProcessor::DiceMode ChrysalisProcessor::getDiceMode() const
{
    return apvts.state.getProperty (StateIDs::diceMode).toString() == "all" ? DiceMode::allFx : DiceMode::activeOnly;
}

void ChrysalisProcessor::setDiceMode (DiceMode mode)
{
    apvts.state.setProperty (StateIDs::diceMode, mode == DiceMode::allFx ? "all" : "active", nullptr);
}

bool ChrysalisProcessor::hasDiceMode() const
{
    return apvts.state.hasProperty (StateIDs::diceMode);
}

const std::vector<ChrysalisProcessor::DiceFamily>& ChrysalisProcessor::diceFamilies()
{
    static const std::vector<DiceFamily> families {
        { { "chorus", "phaser", "flanger" }, 2 },  // modulations proches : jamais les trois ensemble
    };

    return families;
}

void ChrysalisProcessor::randomize (DiceMode mode)
{
    juce::Random random;
    randomize (mode, random);
}

void ChrysalisProcessor::randomize (DiceMode mode, juce::Random& random)
{
    const auto& modules = rack.getModules();
    const auto visible = getVisibleModules();
    auto locked = getLockedModules();

    // L'effet vedette (Mutation) ne dépend que de son bouton : le dé le traite comme verrouillé.
    for (size_t i = 0; i < modules.size(); ++i)
        locked[i] = locked[i] || modules[i]->getInfo().featured;

    auto isOn = [&] (size_t i) { return apvts.getRawParameterValue (modules[i]->getInfo().onParamId)->load() >= 0.5f; };
    auto isSpace = [&] (size_t i) { return modules[i]->getInfo().category == ModuleCategory::space; };
    auto familiesOf = [&] (size_t i)
    {
        std::vector<size_t> found;
        const auto& families = diceFamilies();

        for (size_t f = 0; f < families.size(); ++f)
            if (families[f].ids.contains (modules[i]->getInfo().id))
                found.push_back (f);

        return found;
    };

    if (mode == DiceMode::allFx)
    {
        // Effets que le dé ne peut pas changer : les verrouillés. Les autres (masqués compris) sont candidats.
        std::vector<size_t> candidates;
        int fixedOn = 0, spaceOn = 0;
        std::vector<int> familyOn (diceFamilies().size(), 0);

        for (size_t i = 0; i < modules.size(); ++i)
        {
            if (! locked[i])
            {
                candidates.push_back (i);
                continue;
            }

            if (isOn (i))
            {
                ++fixedOn;
                spaceOn += isSpace (i) ? 1 : 0;

                for (auto f : familiesOf (i))
                    ++familyOn[f];
            }
        }

        // 2 à 4 effets allumés au total, au plus un effet d'espace, au plus maxOn par famille.
        std::shuffle (candidates.begin(), candidates.end(), std::mt19937 ((unsigned) random.nextInt()));
        const auto wanted = juce::jlimit (0, (int) candidates.size(), 2 + random.nextInt (3) - fixedOn);
        int turnedOn = 0;

        for (auto index : candidates)
        {
            auto allowed = turnedOn < wanted && ! (isSpace (index) && spaceOn > 0);

            for (auto f : familiesOf (index))
                allowed = allowed && familyOn[f] < diceFamilies()[f].maxOn;

            if (allowed)
            {
                ++turnedOn;
                spaceOn += isSpace (index) ? 1 : 0;

                for (auto f : familiesOf (index))
                    ++familyOn[f];
            }

            setParameter (modules[index]->getInfo().onParamId, allowed ? 1.0f : 0.0f);
        }
    }

    // Un mode (il pose des réglages et un Mix pensés pour sonner) puis la macro dans une plage sage, pour chaque effet
    // allumé non verrouillé. Les effets éteints ne sont jamais réglés.
    for (size_t i = 0; i < modules.size(); ++i)
    {
        if (locked[i] || ! isOn (i))
            continue;

        const auto& info = modules[i]->getInfo();

        if (! info.modes.empty())
            selectMode ((int) i, random.nextInt ((int) info.modes.size()));

        if (info.macroParamId.isNotEmpty())
            setParameter (info.macroParamId, 20.0f + 60.0f * random.nextFloat());
    }

    if (mode == DiceMode::allFx)
    {
        // Les effets verrouillés gardent leur place ; les autres se mélangent autour d'eux, les effets d'espace
        // (delay, reverb...) en fin de chaîne de préférence (v9 §16.3).
        auto order = rack.getOrder();
        std::vector<int> free;

        for (auto index : order)
            if (! locked[(size_t) index])
                free.push_back (index);

        std::shuffle (free.begin(), free.end(), std::mt19937 ((unsigned) random.nextInt()));
        std::stable_partition (free.begin(), free.end(), [&] (int index) { return ! isSpace ((size_t) index); });

        for (size_t slot = 0, next = 0; slot < order.size(); ++slot)
            if (! locked[(size_t) order[slot]])
                order[slot] = free[next++];

        setChainOrder (order);
    }

    // Colonne d'effets : seulement les effets allumés (v12 §1.3) ; un effet verrouillé garde son affichage.
    juce::StringArray shown;

    for (size_t i = 0; i < modules.size(); ++i)
        if (locked[i] ? visible[i] : isOn (i))
            shown.add (modules[i]->getInfo().id);

    apvts.state.setProperty (StateIDs::visible, ModuleSets::format (shown), nullptr);
    apvts.state.setProperty (StateIDs::preset, "Random", nullptr);
    apvts.state.setProperty (StateIDs::presetSource, "random", nullptr);
    presets.markClean();
}

juce::AudioProcessorValueTreeState::ParameterLayout ChrysalisProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto gainText = [] (float value, int)
    {
        return value <= minGainDb ? juce::String ("-inf dB") : juce::String (value, 1) + " dB";
    };

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::outputGain, 1 },
        "Output",
        juce::NormalisableRange<float> (minGainDb, maxGainDb, 0.01f, 2.5f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (gainText)));

    auto percentText = juce::AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float value, int) { return juce::String (juce::roundToInt (value)) + "%"; });

    // Même identifiant qu'avant (« amount ») : les automations des projets FL restent reliées.
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ParamIDs::amount, 1 }, "Dry/Wet",
                                                             juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, percentText));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ParamIDs::bypass, 1 }, "Bypass", false));

    // Options (Q8), toutes éteintes par défaut.
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ParamIDs::optionMatch, 1 }, "Output match", false));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ParamIDs::optionLimiter, 1 }, "Safety limiter", false));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ParamIDs::optionMono, 1 }, "Mono check", false));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ParamIDs::optionEco, 1 }, "Eco mode", false));

    rack.addParameters (layout);
    return layout;
}

void ChrysalisProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    diagnostics.event ("prepareToPlay " + juce::String (sampleRate) + " Hz, " + juce::String (samplesPerBlock) + " échantillons");

    {
        const juce::SpinLock::ScopedLockType lock (prepareLock);
        prepareAudio (sampleRate, samplesPerBlock);
    }

    // Hors du verrou : l'hôte peut répondre au changement de latence en rappelant prepareToPlay tout de suite.
    setLatencySamples (rack.getLatencySamples());
}

void ChrysalisProcessor::prepareAudio (double sampleRate, int samplesPerBlock)
{
    preparedRate = sampleRate;
    preparedBlockSize = samplesPerBlock;

    const auto numChannels = juce::jmax (1, getTotalNumOutputChannels());
    const juce::dsp::ProcessSpec spec { sampleRate,
                                        static_cast<juce::uint32> (samplesPerBlock),
                                        static_cast<juce::uint32> (numChannels) };
    rack.prepare (spec);
    waveformTap.prepare (sampleRate);

    const auto latency = rack.getLatencySamples();

    outputGain.reset (sampleRate, 0.02);
    matchGain.reset (sampleRate, 0.3);
    matchGain.setCurrentAndTargetValue (1.0f);
    powerCoeff = (float) (1.0 - std::exp (-1.0 / (1.5 * sampleRate)));
    inputPower = outputPower = 0.0f;
    outputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outputGainDb->load(), minGainDb));

    // Bypass : le signal d'entrée est retardé comme le rack pour que la comparaison tombe pile.
    dryBuffer.setSize (numChannels, juce::jmax (1, samplesPerBlock));
    dryDelay.prepare (numChannels, juce::jmax (1, samplesPerBlock), latency);
    processedAmount.reset (sampleRate, 0.02);
    processedAmount.setCurrentAndTargetValue (bypassParam->load() >= 0.5f ? 0.0f : 1.0f);

    dryWet.reset (sampleRate, 0.03);
    dryWet.setCurrentAndTargetValue (amountParam->load() * 0.01f);
}

void ChrysalisProcessor::applyPendingPrepare()
{
    if (preparedBlockSize > 0 && rack.needsPrepare())
        prepareToPlay (preparedRate, preparedBlockSize);
}

// Dry / Wet global : mélange linéaire entre l'entrée (retardée de la latence du rack) et la sortie de toute la
// chaîne. Linéaire car le wet ressemble au dry pour la plupart des chaînes (EQ, saturation) : pas de bosse à 50 %.
void ChrysalisProcessor::applyDryWet (juce::AudioBuffer<float>& buffer, int numChannels, int numSamples) noexcept
{
    if (! dryWet.isSmoothing() && dryWet.getTargetValue() >= 1.0f)
        return;

    for (int i = 0; i < numSamples; ++i)
    {
        const auto wet = dryWet.getNextValue();

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& out = buffer.getWritePointer (ch)[i];
            const auto dry = dryBuffer.getSample (ch, i);
            out = dry + wet * (out - dry);
        }
    }
}

void ChrysalisProcessor::upgradeState (juce::ValueTree& state) const
{
    const auto version = (int) state.getProperty (StateIDs::version, 1);

    if (version >= currentStateVersion)
        return;

    auto paramNode = [&state] (const juce::String& id) { return state.getChildWithProperty ("id", id); };

    auto valueOf = [&] (const juce::String& id)
    {
        if (const auto node = paramNode (id); node.isValid())
            return (float) node.getProperty ("value");

        // Absent de l'état : sa valeur par défaut.
        auto* parameter = apvts.getParameter (id);
        return parameter != nullptr ? parameter->convertFrom0to1 (parameter->getDefaultValue()) : 0.0f;
    };

    auto setValue = [&] (const juce::String& id, float value)
    {
        auto node = paramNode (id);

        if (! node.isValid())
        {
            node = juce::ValueTree ("PARAM");
            node.setProperty ("id", id, nullptr);
            state.appendChild (node, nullptr);
        }

        node.setProperty ("value", value, nullptr);
    };

    // 3. HalfTime (état < 3) : Segment (1/2, 1, 2 temps) devient la Division (1/8, 1/4, 1/2) à la même vitesse 2X ;
    //    Tone (passe-bas) et la macro Color deviennent le High cut du Band ; Tempo disparaît (tempo de l'hôte).
    if (version < 3)
    {
        if (const auto segment = paramNode ("halftime_segment"); segment.isValid())
            setValue ("halftime_division", (float) std::array<int, 3> { 3, 5, 7 }[(size_t) juce::jlimit (0, 2, (int) (float) segment.getProperty ("value"))]);

        const auto tone = paramNode ("halftime_tone");
        const auto macro = paramNode ("halftime_macro");

        if (tone.isValid() || macro.isValid())
        {
            const auto toneValue = tone.isValid() ? (float) tone.getProperty ("value") : 60.0f;
            const auto macroValue = macro.isValid() ? (float) macro.getProperty ("value") : 50.0f;
            const auto effective = juce::jlimit (0.0f, 100.0f, toneValue + 80.0f * (macroValue * 0.01f - 0.5f));
            setValue ("halftime_highcut", juce::jlimit (1000.0f, 20000.0f, 1200.0f * std::pow (15.0f, effective * 0.01f)));
        }

        for (auto id : { "halftime_segment", "halftime_tone", "halftime_macro", "halftime_tempo" })
            state.removeChild (paramNode (id), nullptr);
    }

    // 4. HalfTime (état < 4) : les 12 divisions avec triolets en double (1/16T, 1/16, 1/8T...) deviennent 8 divisions
    //    + le bouton T (brief v11 §4). Même durée, donc même son : 1/8T -> 1/8 + T.
    if (version < 4)
    {
        if (const auto division = paramNode ("halftime_division"); division.isValid())
        {
            const auto old = juce::jlimit (0, 11, juce::roundToInt ((float) division.getProperty ("value")));
            const auto isTriplet = old < 8 && old % 2 == 0;
            const auto newIndex = old < 8 ? old / 2 : old - 4;
            setValue ("halftime_division", (float) newIndex);
            setValue ("halftime_triplet", isTriplet ? 1.0f : 0.0f);
        }
    }

    // 5. Chorus (état < 5, v13 P2) : 4 modes -> 3 (Classic, Lush -> Ensemble, Wide, Hyper Fast -> Wide) ; la macro
    //    Wide (50 % = neutre) devient Amount (100 % = réglages Advanced) ; Spread devient Width ; le nombre de voix suit
    //    le mode (2, 4, 6). Delay et Rate hors des nouvelles plages sont ramenés dans la plage par l'APVTS.
    if (version < 5)
    {
        if (const auto mode = paramNode ("chorus_mode"); mode.isValid())
        {
            const auto old = juce::jlimit (0, 3, juce::roundToInt ((float) mode.getProperty ("value")));
            setValue ("chorus_mode", (float) std::array<int, 4> { 0, 2, 1, 1 }[(size_t) old]);
        }

        if (const auto macro = paramNode ("chorus_macro"); macro.isValid())
            setValue ("chorus_macro", juce::jmin (100.0f, 2.0f * (float) macro.getProperty ("value")));

        if (const auto spread = paramNode ("chorus_spread"); spread.isValid())
            setValue ("chorus_width", (float) spread.getProperty ("value"));

        if (paramNode ("chorus_mode").isValid() || paramNode ("chorus_voices").isValid())
            setValue ("chorus_voices", (float) juce::roundToInt ((float) paramNode ("chorus_mode").getProperty ("value", 0.0f)));
    }

    // 6. Phaser (état < 6, v13 P3, table du brief P7) : 4 modes -> 3 (Vintage, Soft -> Liquid, Deep -> Resonant,
    //    Glass -> Liquid) ; la
    //    macro Sweep (50 % = neutre) devient Amount (100 % = réglages Advanced). Feedback hors ±70 % : ramené par l'APVTS.
    if (version < 6)
    {
        if (const auto mode = paramNode ("phaser_mode"); mode.isValid())
        {
            const auto old = juce::jlimit (0, 3, juce::roundToInt ((float) mode.getProperty ("value")));
            setValue ("phaser_mode", (float) std::array<int, 4> { 0, 1, 2, 1 }[(size_t) old]);
        }

        if (const auto macro = paramNode ("phaser_macro"); macro.isValid())
            setValue ("phaser_macro", juce::jmin (100.0f, 2.0f * (float) macro.getProperty ("value")));
    }

    // 7. Flanger (état < 7, v13 P4, table du brief P7) : Classic et Subtle -> Smooth, Metallic, Jet -> Vortex,
    //    Extreme -> Metallic ; la macro Jet (50 % = neutre) devient Amount ; Stereo passe des degrés (0-180) aux %.
    if (version < 7)
    {
        if (const auto mode = paramNode ("flanger_mode"); mode.isValid())
        {
            const auto old = juce::jlimit (0, 4, juce::roundToInt ((float) mode.getProperty ("value")));
            setValue ("flanger_mode", (float) std::array<int, 5> { 0, 0, 2, 1, 2 }[(size_t) old]);
        }

        if (const auto macro = paramNode ("flanger_macro"); macro.isValid())
            setValue ("flanger_macro", juce::jmin (100.0f, 2.0f * (float) macro.getProperty ("value")));

        if (const auto stereo = paramNode ("flanger_stereo"); stereo.isValid())
            setValue ("flanger_stereo", juce::jlimit (0.0f, 100.0f, (float) stereo.getProperty ("value") / 1.8f));
    }

    // 8. Delay (état < 8, v13 P5, table du brief P7) : Digital -> Clean, Analog / Tape / Dub -> Vintage, Ping-Pong ->
    //    Clean + Ping Pong (Dub garde aussi son Ping Pong) ; Ping-Pong (ancien choix) -> état spatial ; macro Repeats ->
    //    Amount ; divisions : 1/32 ajouté en tête (index + 1), 2 mesures -> 1/1, Free -> la division la plus proche à
    //    120 BPM ; un Duck > 0 allume le Ducking.
    if (version < 8)
    {
        const auto oldMode = paramNode ("delay_mode").isValid()
                                 ? juce::jlimit (0, 4, juce::roundToInt ((float) paramNode ("delay_mode").getProperty ("value"))) : -1;

        if (oldMode >= 0)
            setValue ("delay_mode", (float) std::array<int, 5> { 0, 1, 1, 0, 1 }[(size_t) oldMode]);

        if (const auto macro = paramNode ("delay_macro"); macro.isValid())
            setValue ("delay_macro", juce::jmin (100.0f, 2.0f * (float) macro.getProperty ("value")));

        if ((float) paramNode ("delay_stereo").getProperty ("value", 0.0f) >= 0.5f || oldMode == 3 || oldMode == 4)
            setValue ("delay_space", 2.0f);

        if (const auto division = paramNode ("delay_division"); division.isValid())
        {
            const auto old = juce::jlimit (0, 6, juce::roundToInt ((float) division.getProperty ("value")));
            auto index = juce::jmin (5, old + 1);

            if (old == 6)
            {
                // Free (ms) : la division la plus proche (en noires à 120 BPM : 1 noire = 0,5 s).
                const auto beatsAt120 = (float) paramNode ("delay_time").getProperty ("value", 350.0f) * 0.001f * 2.0f;
                const float choices[] { 0.125f, 0.25f, 0.5f, 1.0f, 2.0f, 4.0f };
                index = 0;

                for (int i = 1; i < 6; ++i)
                    if (std::abs (std::log (choices[i] / beatsAt120)) < std::abs (std::log (choices[index] / beatsAt120)))
                        index = i;

                setValue ("delay_triplet", 0.0f);
                setValue ("delay_dotted", 0.0f);
            }

            setValue ("delay_division", (float) index);
        }

        if ((float) paramNode ("delay_duck").getProperty ("value", 0.0f) > 0.05f)
            setValue ("delay_ducking", 1.0f);
    }

    if (version >= 2)
    {
        state.setProperty (StateIDs::version, currentStateVersion, nullptr);
        return;
    }

    // 1. Amount multipliait le Mix de chaque module : on le reporte dans les Mix (son identique),
    //    et le Dry / Wet global repart à 100 %.
    if (const auto amount = valueOf (ParamIDs::amount); amount < 99.95f)
    {
        for (const auto& module : rack.getModules())
        {
            const auto& mixId = module->getInfo().mixParamId;
            setValue (mixId, valueOf (mixId) * amount * 0.01f);
        }

        setValue (ParamIDs::amount, 100.0f);
    }

    // 2. Color (pente ±3 dB autour de 800 Hz, après la chaîne) : reporté sur le Tilt du Tone EQ (pivot 1 kHz,
    //    même écart total de 6 dB entre graves et aigus). EQ éteint : on l'allume neutre, en fin de chaîne.
    if (const auto color = (float) paramNode (ParamIDs::legacyColor).getProperty ("value", 50.0f); std::abs (color - 50.0f) > 0.05f)
    {
        const auto extraTilt = 6.0f * (color - 50.0f) / 50.0f;

        if (valueOf ("eq_on") >= 0.5f)
        {
            setValue ("eq_tilt", juce::jlimit (-12.0f, 12.0f, valueOf ("eq_tilt") + extraTilt));
        }
        else
        {
            for (auto id : { "eq_low", "eq_mid", "eq_high", "eq_filter" })
                setValue (id, 0.0f);

            setValue ("eq_macro", 50.0f);
            setValue ("eq_mix", 100.0f);
            setValue ("eq_tilt", extraTilt);
            setValue ("eq_on", 1.0f);

            auto order = rack.orderFromString (state.getProperty (StateIDs::chain).toString());
            const auto eq = rack.indexOf ("eq");
            order.erase (std::remove (order.begin(), order.end(), eq), order.end());
            order.push_back (eq);
            state.setProperty (StateIDs::chain, rack.orderToString (order), nullptr);
        }
    }

    state.removeChild (paramNode (ParamIDs::legacyColor), nullptr);
    state.setProperty (StateIDs::version, currentStateVersion, nullptr);
}

bool ChrysalisProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return layouts.getMainInputChannelSet() == out;
}

void ChrysalisProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const auto numSamples = buffer.getNumSamples();

    // On ne touche qu'aux canaux qui existent vraiment dans le buffer, même si l'hôte s'écarte de la disposition annoncée.
    const auto numChannels = juce::jmin (buffer.getNumChannels(), getTotalNumOutputChannels());

    if (numSamples == 0 || numChannels == 0)
        return;

    const juce::SpinLock::ScopedTryLockType lock (prepareLock);

    if (! lock.isLocked())  // préparation en cours (changement de moteur) : jamais d'attente ici
    {
        buffer.clear();
        return;
    }

    for (auto ch = getTotalNumInputChannels(); ch < numChannels; ++ch)
        buffer.clear (ch, 0, numSamples);

    // Entrée non finie (NaN, infini) : remplacée par zéro. Sinon les filtres et les lignes à retard la garderaient en
    // mémoire et la sortie resterait cassée pour toujours (Q2).
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* data = buffer.getWritePointer (ch);

        if (! DspUtils::allFinite (data, numSamples))
            for (int i = 0; i < numSamples; ++i)
                if (! std::isfinite (data[i]))
                    data[i] = 0.0f;
    }

    float inputPeak = 0.0f;

    if (diagnostics.isActive())
        for (int ch = 0; ch < numChannels; ++ch)
            inputPeak = juce::jmax (inputPeak, buffer.getMagnitude (ch, 0, numSamples));

    // Tempo et position de l'hôte (halftime calé sur la grille du morceau). Sans hôte : tempo interne.
    TransportInfo transport;

    if (auto* host = getPlayHead())
    {
        if (const auto position = host->getPosition())
        {
            if (const auto bpm = position->getBpm())
                transport.bpm = *bpm;

            if (const auto ppq = position->getPpqPosition())
            {
                transport.ppq = *ppq;
                transport.hasPosition = true;
            }

            transport.isPlaying = position->getIsPlaying();

            if (const auto signature = position->getTimeSignature(); signature.hasValue() && signature->numerator > 0
                                                                     && signature->denominator > 0)
            {
                transport.timeSigNumerator = signature->numerator;
                transport.timeSigDenominator = signature->denominator;
            }
        }
    }

    rack.setTransport (transport);
    rack.setEcoMode (ecoParam->load() >= 0.5f);

    const auto chunkSize = dryBuffer.getNumSamples();
    processedAmount.setTargetValue (bypassParam->load() >= 0.5f ? 0.0f : 1.0f);
    outputGain.setTargetValue (juce::Decibels::decibelsToGain (outputGainDb->load(), minGainDb));
    dryWet.setTargetValue (amountParam->load() * 0.01f);

    // Par morceaux de la taille préparée : le signal d'entrée gardé pour le bypass tient toujours dans dryBuffer.
    for (int start = 0; start < numSamples; start += chunkSize)
    {
        const auto length = juce::jmin (chunkSize, numSamples - start);
        const auto dryChannels = juce::jmin (numChannels, dryBuffer.getNumChannels());
        juce::AudioBuffer<float> chunk (buffer.getArrayOfWritePointers(), numChannels, start, length);

        // Entrée, retardée de la latence du rack (toujours entretenue pour que le bypass reparte sans trou).
        for (int ch = 0; ch < dryChannels; ++ch)
            dryDelay.process (ch, chunk.getReadPointer (ch), dryBuffer.getWritePointer (ch), length);

        dryDelay.advance (length);

        rack.process (chunk);

        // Garde-fou : si un effet sort malgré tout une valeur non finie, on remet la chaîne à zéro et ce morceau sort
        // en silence (un trou de quelques ms vaut mieux qu'un plugin muet jusqu'au rechargement).
        if (! isFinite (chunk))
        {
            rack.reset();
            chunk.clear();
        }

        applyDryWet (chunk, dryChannels, length);

        // Output match (Q8) : la sortie traitée est ramenée au niveau moyen de l'entrée (1,5 s), avant Output.
        if (matchParam->load() >= 0.5f || matchGain.isSmoothing() || matchGain.getTargetValue() != 1.0f)
        {
            for (int i = 0; i < length; ++i)
            {
                float in = 0.0f, out = 0.0f;

                for (int ch = 0; ch < dryChannels; ++ch)
                {
                    in += dryBuffer.getSample (ch, i) * dryBuffer.getSample (ch, i);
                    out += chunk.getSample (ch, i) * chunk.getSample (ch, i);
                }

                inputPower += powerCoeff * (in - inputPower);
                outputPower += powerCoeff * (out - outputPower);
            }

            const auto wanted = matchParam->load() >= 0.5f && outputPower > 1.0e-8f && inputPower > 1.0e-8f
                                  ? juce::jlimit (0.25f, 4.0f, std::sqrt (inputPower / outputPower))  // ± 12 dB au plus
                                  : 1.0f;
            matchGain.setTargetValue (wanted);
            matchGain.applyGain (chunk, length);
        }

        outputGain.applyGain (chunk, length);

        // Bypass global : fondu court entre le signal traité et l'entrée, sans clic.
        if (processedAmount.isSmoothing() || processedAmount.getTargetValue() < 1.0f)
        {
            for (int i = 0; i < length; ++i)
            {
                const auto processed = processedAmount.getNextValue();

                for (int ch = 0; ch < dryChannels; ++ch)
                {
                    auto& out = chunk.getWritePointer (ch)[i];
                    const auto dry = dryBuffer.getSample (ch, i);
                    out = dry + processed * (out - dry);
                }
            }
        }

        // Waveforms LED (Suite 3) : entrée alignée (dry retardé) et sortie de ce morceau. Rien si la bande est cachée.
        waveformTap.push (dryBuffer, dryChannels, chunk, dryChannels, length);
    }

    applyOptions (buffer, numChannels, numSamples);

    float peak = 0.0f;
    for (int ch = 0; ch < numChannels; ++ch)
        peak = juce::jmax (peak, buffer.getMagnitude (ch, 0, numSamples));

    if (peak > outputPeak.load (std::memory_order_relaxed))
        outputPeak.store (peak, std::memory_order_relaxed);

    diagnostics.audioBlock (numSamples, inputPeak, peak, transport.isPlaying);
}

// Options en toute fin de chaîne (Q8) : limiteur de sécurité (rien sous -1 dBFS, puis une courbe douce qui plafonne
// à 0 dBFS), puis écoute en mono. Éteintes : aucun calcul.
void ChrysalisProcessor::applyOptions (juce::AudioBuffer<float>& audio, int numChannels, int numSamples) noexcept
{
    if (limiterParam->load() >= 0.5f)
    {
        constexpr float knee = 0.891f;  // -1 dBFS
        constexpr float room = 1.0f - knee;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* data = audio.getWritePointer (ch);

            for (int i = 0; i < numSamples; ++i)
            {
                const auto a = std::abs (data[i]);

                if (a > knee)
                {
                    const auto over = (a - knee) / room;
                    data[i] = std::copysign (knee + room * over / (1.0f + over), data[i]);
                }
            }
        }
    }

    if (monoParam->load() >= 0.5f && numChannels >= 2)
    {
        auto* left = audio.getWritePointer (0);
        auto* right = audio.getWritePointer (1);

        for (int i = 0; i < numSamples; ++i)
            left[i] = right[i] = 0.5f * (left[i] + right[i]);
    }
}

juce::AudioProcessorEditor* ChrysalisProcessor::createEditor()
{
    return new ChrysalisEditor (*this);
}

void ChrysalisProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void ChrysalisProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    diagnostics.event ("setStateInformation " + juce::String (sizeInBytes) + " octets");

    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            upgradeState (state);
            apvts.replaceState (state);

            // Correction reprise de la suite (Ekoz, Reflekt) : un paramètre à crans tenu à une valeur intermédiaire par
            // l'hôte (ex. un bouton à 0,4) ne bougeait pas, l'APVTS le croyant déjà à la valeur restaurée.
            for (auto* parameter : getParameters())
                if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter))
                    if (auto* raw = apvts.getRawParameterValue (ranged->getParameterID()))
                        if (const auto wanted = ranged->convertTo0to1 (raw->load()); std::abs (ranged->getValue() - wanted) > 1.0e-6f)
                            ranged->setValueNotifyingHost (wanted);
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ChrysalisProcessor();
}
