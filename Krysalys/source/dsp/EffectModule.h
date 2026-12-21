#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "core/FixedDelay.h"

// Un réglage affiché dans le panneau du module.
struct ControlSpec
{
    enum class Kind { knob, choice };

    juce::String paramId;
    juce::String label;
    Kind kind = Kind::knob;
    bool bipolar = false;  // plage centrée sur 0 (gain en dB, feedback ±) : l'anneau part du milieu
    bool custom = false;   // affiché par un contrôle dédié du module (ex. curseur Band à deux poignées), pas par le panneau générique

    // Choix seulement : interrupteurs affichés à droite de la rangée (ex. « T » des triolets, « D » des pointées,
    // brief v11 §4). Plusieurs dans une rangée = exclusifs (en allumer un éteint les autres).
    struct Toggle
    {
        juce::String paramId, letter, tooltip;
    };
    std::vector<Toggle> toggles;
};

// Un mode cranté : un nom descriptif et les réglages avancés qu'il pose (id sans préfixe -> valeur réelle).
struct ModeSpec
{
    juce::String name;
    std::vector<std::pair<juce::String, float>> values;
};

// Position de l'hôte, transmise aux modules qui suivent le tempo (thread audio, une fois par bloc).
struct TransportInfo
{
    double bpm = 0.0;       // 0 = inconnu
    double ppq = 0.0;       // position en temps (noires)
    bool hasPosition = false;
    bool isPlaying = false;
    int timeSigNumerator = 4, timeSigDenominator = 4;  // mesure (4/4 si l'hôte ne la donne pas)
};

// Catégories du catalogue (brief v9 §16) : rangement du panneau EFFECTS et couleur d'accent de la catégorie.
enum class ModuleCategory { modulation, space, color, creative };

inline juce::String categoryName (ModuleCategory category)
{
    switch (category)
    {
        case ModuleCategory::modulation: return "Modulation";
        case ModuleCategory::space:      return "Space";
        case ModuleCategory::color:      return "Color";
        case ModuleCategory::creative:   return "Creative";
    }

    return {};
}

// Bouton de l'écran principal (v14 Scatter) : interrupteur (CHAOS), tirage au hasard du paramètre (RANDOMIZE), ou
// cycle d'un choix (v13 P5 : Mono -> Stereo -> Ping Pong -> Mono, le libellé est l'état actif).
enum class MainButtonKind { toggle, randomize, cycle };

// Ce que l'interface doit savoir pour construire le panneau d'un module.
struct ModuleInfo
{
    juce::String id;      // préfixe des paramètres, ex. "dist"
    juce::String name;    // nom affiché
    juce::Colour colour;  // couleur du module (anneaux, fleur, waveforms)
    ModuleCategory category = ModuleCategory::color;
    bool visibleByDefault = true;  // affiché dans une nouvelle instance (sinon : bouton Ajouter du panneau EFFECTS)
    bool featured = false;         // effet vedette (Mutation) : son propre panneau sous la fleur, toujours affiché,
                                   // hors de la colonne des effets, du menu EFFECTS et du dé
    juce::String onParamId, mixParamId;
    std::vector<ControlSpec> controls;  // réglages avancés, dans l'ordre d'affichage, Mix en dernier

    // Écran principal : modes crantés et macro nommée, et éventuellement d'autres choix en rangées de touches
    // (ex. halftime : division et vitesse), avec le nombre de rangées de chaque choix.
    std::vector<ModeSpec> modes;
    juce::String modeParamId;
    int modeRows = 1;
    bool modesOnMainScreen = true;  // false : les modes (caractères) ne sont que dans la fenêtre avancée
    juce::String macroName, macroParamId;

    // Modèle « Amount » (v13 P1, spec d'Anis) : la macro devient Amount (0 % = sortie sèche exacte, 100 % = réglages
    // Advanced), le Mix effectif vaut Mix x Amount^0,85, et un réglage Output (dB) termine le module.
    bool amountModel = false;
    // Fenêtre avancée rangée en groupes titrés (ex. TIMING / SOUND, brief v11 §5), dans l'ordre déclaré.
    struct Group
    {
        juce::String title;
        juce::StringArray paramIds;  // ordre d'affichage ; l'id des modes (modeParamId) peut y figurer
    };
    std::vector<Group> groups;
    juce::StringArray hiddenParamIds;  // réglages non affichés dans l'avancé (posés par les modes, toujours automatisables)

    struct MainChoice
    {
        juce::String paramId;
        int rows = 1;
        std::vector<int> subset;  // positions montrées sur l'écran principal (vide = toutes), le reste dans l'avancé
    };
    std::vector<MainChoice> mainChoices;

    // Boutons de l'écran principal, sur une rangée sous les choix (ex. RANDOMIZE et CHAOS de Scatter).
    struct MainButton
    {
        juce::String paramId, label, tooltip;
        MainButtonKind kind = MainButtonKind::toggle;
    };
    std::vector<MainButton> mainButtons;
};

// Base commune à tous les effets du rack.
// Elle gère pour chaque module : paramètres On/Off et Mix, bypass sans clic (fondu),
// compensation de latence du signal dry. Un module n'écrit que son traitement « wet ».
// Ajouter un effet = dériver de cette classe, puis l'ajouter dans Rack.cpp.
class EffectModule
{
public:
    EffectModule (juce::String id, juce::String name, juce::Colour colour);
    virtual ~EffectModule() = default;

    const ModuleInfo& getInfo() const noexcept { return info; }
    juce::String paramId (const juce::String& suffix) const { return info.id + "_" + suffix; }

    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout);
    void attach (juce::AudioProcessorValueTreeState& apvts);
    void prepare (const juce::dsp::ProcessSpec& spec);
    void process (juce::dsp::AudioBlock<float> block) noexcept;
    void reset() noexcept;
    int getLatencySamples() const noexcept { return latency; }

    // Vrai si le module modifie le son en ce moment (allumé, ou en train de s'éteindre). Thread audio.
    bool isProcessing() const noexcept { return onParam->load() >= 0.5f || wetWasActive; }

    // Le rack ne traite plus ce module (sorti de la chaîne) : au retour, il repartira d'un état propre. Thread audio.
    void markInactive() noexcept { wetWasActive = false; }

    // Tempo et position de l'hôte, avant chaque bloc (thread audio). Ignoré par défaut.
    virtual void setTransport (const TransportInfo&) noexcept {}

    // Basse consommation (option Eco, Q8) : un module peut alléger son traitement. Ignoré par défaut.
    virtual void setEcoMode (bool) noexcept {}

    // Durée de la queue (en secondes) pour les réglages actuels, déclarée à l'hôte. N'importe quel thread.
    virtual double getTailSeconds() const noexcept { return 0.0; }

    // Vrai si un réglage demande une nouvelle préparation hors du thread audio (changement de moteur, donc de latence).
    virtual bool needsPrepare() const noexcept { return false; }

    // Crête du signal wet (pondérée par le Mix) depuis la dernière lecture. Écrite par l'audio, lue et remise à zéro
    // par l'interface à chaque frame : elle fait respirer les lumières de l'effet (brief v10). Sans lock.
    float takeOutputPeak() noexcept { return outputPeak.exchange (0.0f, std::memory_order_relaxed); }

protected:
    // Déclare les réglages propres au module (Mix est ajouté automatiquement à la fin).
    virtual void addModuleParameters (juce::AudioProcessorParameterGroup& group) = 0;
    virtual void attachModule (juce::AudioProcessorValueTreeState& apvts) = 0;
    virtual void prepareModule (const juce::dsp::ProcessSpec& spec) = 0;
    // Traite le bloc en place (100 % wet). Ni allocation ni lock ici.
    virtual void processWet (juce::dsp::AudioBlock<float> block) noexcept = 0;
    virtual void resetModule() noexcept = 0;
    virtual int getModuleLatency() const noexcept { return 0; }
    virtual float getDefaultMix() const noexcept { return 100.0f; }
    // Loi de mélange dry / wet :
    //   linear       : dry + mix x (wet - dry), pour les effets dont le wet ressemble au dry (EQ, distorsion)
    //   equalPower   : sinus / cosinus, pour un wet qui ne ressemble plus au dry (chorus, réverb...) : pas de creux à 50 %
    //   phaseCancel  : linéaire (les encoches viennent de là) mais avec le niveau moyen compensé (phaser)
    enum class MixLaw { linear, equalPower, phaseCancel };
    virtual MixLaw getMixLaw() const noexcept { return MixLaw::linear; }

    // Déclare un réglage en pourcentage (0-100) et l'ajoute au panneau.
    void addKnob (juce::AudioProcessorParameterGroup& group, const juce::String& suffix,
                  const juce::String& label, float defaultPercent);
    // Déclare un réglage avec sa propre plage et son affichage (ms, Hz...).
    void addKnob (juce::AudioProcessorParameterGroup& group, const juce::String& suffix,
                  const juce::String& label, juce::NormalisableRange<float> range, float defaultValue,
                  std::function<juce::String (float)> valueToText);
    // Déclare un choix affiché en étiquettes cliquables.
    void addChoice (juce::AudioProcessorParameterGroup& group, const juce::String& suffix,
                    const juce::String& label, const juce::StringArray& choices, int defaultIndex);

    // À appeler dans le constructeur : modes crantés (le premier est le défaut) et nom de la macro.
    void declareModes (std::vector<ModeSpec> modes);
    void declareMacro (const juce::String& name);
    void declareFeatured() { info.featured = true; }

    void declareCategory (ModuleCategory category, bool visibleByDefault = true)
    {
        info.category = category;
        info.visibleByDefault = visibleByDefault;
    }

    // Modes sur plusieurs rangées (beaucoup de mots), choix en plus sur l'écran principal.
    void declareModeRows (int rows) { info.modeRows = juce::jmax (1, rows); }
    void declareMainChoice (const juce::String& suffix, int rows = 1, std::vector<int> subset = {})
    {
        info.mainChoices.push_back ({ paramId (suffix), rows, std::move (subset) });
    }

    // Les modes (caractères) passent dans la fenêtre avancée ; l'écran principal ne les montre pas (brief v11 §5).
    void declareModesInAdvanced() { info.modesOnMainScreen = false; }

    // Un groupe titré de la fenêtre avancée : suffixes des réglages, dans l'ordre ("mode" = les modes).
    void declareGroup (const juce::String& title, std::initializer_list<const char*> suffixes)
    {
        ModuleInfo::Group group { title, {} };

        for (auto suffix : suffixes)
            group.paramIds.add (paramId (suffix));

        info.groups.push_back (std::move (group));
    }

    // Réglages qui ne s'affichent plus dans l'avancé (les modes les posent ; ils restent automatisables).
    void declareHiddenControls (std::initializer_list<const char*> suffixes)
    {
        for (auto suffix : suffixes)
            info.hiddenParamIds.add (paramId (suffix));
    }

    // Le dernier réglage déclaré est affiché par un contrôle dédié, pas par le panneau générique.
    void markLastControlCustom() { if (! info.controls.empty()) info.controls.back().custom = true; }

    // Bouton de l'écran principal relié à un paramètre : interrupteur, ou tirage d'une nouvelle valeur au hasard.
    void declareMainButton (const juce::String& suffix, const juce::String& label, const juce::String& tooltip, MainButtonKind kind)
    {
        info.mainButtons.push_back ({ paramId (suffix), label, tooltip, kind });
    }

    // Un interrupteur (déclaré avec addSwitch) affiché comme bouton à lettre à droite du dernier choix déclaré.
    void attachToggleToLastControl (const juce::String& suffix, const juce::String& letter, const juce::String& tooltip)
    {
        if (info.controls.empty())
            return;

        info.controls.back().toggles.push_back ({ paramId (suffix), letter, tooltip });
    }

    // Interrupteur (automatisable) sans place dans le panneau générique.
    void addSwitch (juce::AudioProcessorParameterGroup& group, const juce::String& suffix, const juce::String& label, bool defaultValue)
    {
        group.addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { paramId (suffix), 1 },
                                                                    info.name + " " + label, defaultValue));
    }

    // Position de la macro, 0..1 (0,5 = réglages avancés tels quels). Thread audio.
    float getMacro() const noexcept { return macroParam != nullptr ? macroParam->load() * 0.01f : 0.5f; }

    // Modèle Amount (v13 P1) : à appeler dans le constructeur, après declareMacro. La macro s'appelle Amount, vaut 100 %
    // par défaut (= réglages Advanced tels quels, l'ancien « 50 % neutre »), et un paramètre <id>_output (dB) est créé.
    // Le module calcule ses valeurs effectives (Depth, Feedback...) avec getAmount() ; le Mix effectif est appliqué ici.
    void declareAmountModel (float minOutputDb = -12.0f, float maxOutputDb = 12.0f)
    {
        info.amountModel = true;
        info.macroName = "Amount";
        info.macroParamId = paramId ("macro");
        outputRangeDb = { minOutputDb, maxOutputDb };
    }

    // Amount, 0..1 (modèle Amount). Thread audio.
    float getAmount() const noexcept { return getMacro(); }

private:
    ModuleInfo info;
    std::atomic<float>* onParam = nullptr;
    std::atomic<float>* mixParam = nullptr;
    std::atomic<float>* macroParam = nullptr;

    juce::SmoothedValue<float> wetAmount;

    // Modèle Amount : Output du module (dB), appliqué après le mélange.
    juce::Range<float> outputRangeDb { -12.0f, 12.0f };
    std::atomic<float>* outputParam = nullptr;
    juce::SmoothedValue<float> outputGain { 1.0f };
    float effectiveMix() const noexcept;
    juce::AudioBuffer<float> dryBuffer;
    FixedDelay dryDelay;
    int latency = 0;
    bool wetWasActive = false;
    float inputFade = 1.0f, inputFadeStep = 0.01f;  // entrée en fondu au rallumage
    static constexpr double inputFadeSeconds = 0.01;
    std::atomic<float> outputPeak { 0.0f };
};
