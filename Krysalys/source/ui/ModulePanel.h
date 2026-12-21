#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "../dsp/EffectModule.h"
#include "Controls.h"
#include "ScrollGuard.h"
#include "fables/BloomKnobLookAndFeel.h"
#include "fables/TubeSelector.h"
#include "fables/ModeCycleButton.h"
#include "fables/FablesButtons.h"

// Panneau d'un module (réglages avancés), construit automatiquement depuis sa description (ModuleInfo) :
// viseur On/Off, index #00N et titre, cadenas, poignée pour changer sa place dans la chaîne, knobs Floraison
// (4 max par ligne), puis les choix en sélecteurs « tube » (flèches haut / bas, 22/10). Module éteint : réglages figés,
// lumières éteintes, sans voile gris.
class ModulePanel : public juce::Component
{
public:
    // onModeSelected : choix d'un mode (caractère) quand les modes sont dans l'avancé (ex. HalfTime, brief v11 §5).
    ModulePanel (const ModuleInfo& info, juce::AudioProcessorValueTreeState& apvts, std::function<void (int)> onModeSelected = {});
    ~ModulePanel() override;

    int getPreferredHeight() const;

    // Place du module dans la chaîne (0 = premier).
    void setPosition (int position);

    // Horloge de l'éditeur : niveau audio du module (0..1, lissé) et animations. Ne repeint que ce qui change.
    void tick (float level, float seconds);

    void setLocked (bool shouldBeLocked);
    std::function<void (bool locked)> onLockChanged;

    DragHandle& getHandle() noexcept { return handle; }

    // Vue propre au module (ex. halftime : boucle en cours, bouton d'activation), sous le titre.
    void setExtraView (juce::Component* view, int height);

    // Vue ajoutée à la fin d'un groupe titré (ex. curseur Band du halftime dans SOUND).
    void addGroupView (const juce::String& groupTitle, juce::Component* view, int height);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::String paramId;
        SafeKnob slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void setActive (bool shouldBeActive);

    // Sections : sans titre (réglages hors groupe), puis les groupes titrés. Un élément = un knob ou une rangée de choix.
    struct Item
    {
        bool isKnob = true;
        size_t index = 0;
    };

    struct Section
    {
        juce::String title;
        std::vector<Item> items;
        std::vector<std::pair<juce::Component*, int>> views;
        juce::Rectangle<int> titleBounds;
    };

    // Place les sections dans area (apply = vrai) ou mesure seulement leur hauteur.
    int layoutSections (juce::Rectangle<int> area, bool apply);

    juce::String name;
    juce::String indexText;
    juce::Colour colour;
    bool active = false, locked = false;

    BloomKnobLookAndFeel lookAndFeel;
    SightButton power;
    GlyphToggle lock;
    DragHandle handle;
    std::unique_ptr<juce::ParameterAttachment> onAttachment;
    std::vector<std::unique_ptr<Knob>> knobs;

    // Une rangée de choix : sélecteur « tube », ou le bouton de mode unique pour les caractères (v12 §2.2).
    struct Choice
    {
        juce::String paramId;
        std::unique_ptr<TubeSelector> chips;
        juce::String caption;
        LetterToggleRow toggles;  // ex. « T » des triolets, « D » des pointées, à droite de la rangée
        std::unique_ptr<ModeCycleButton> cycle;
        juce::Rectangle<int> captionBounds;  // étiquette : à gauche de la rangée, ou au-dessus dans une colonne étroite

        juce::Component& component() const { return cycle != nullptr ? (juce::Component&) *cycle : (juce::Component&) *chips; }
    };
    std::vector<Choice> choices;
    std::vector<Section> sections;

    juce::Component* extraView = nullptr;
    int extraViewHeight = 0;
};
