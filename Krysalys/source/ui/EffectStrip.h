#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "../dsp/EffectModule.h"
#include "Controls.h"
#include "ScrollGuard.h"
#include "fables/BloomKnobLookAndFeel.h"
#include "fables/TubeSelector.h"
#include "fables/ModeCycleButton.h"
#include "fables/FablesButtons.h"

// Écran principal : une bande par effet, sans aucune valeur technique (brief v10, langage Fables).
// Viseur On/Off, index #00N et nom, cadenas, mode en un seul bouton (v12 §2.2), macro en knob Floraison,
// poignée pour changer l'ordre. La couleur de l'effet n'apparaît que dans les lumières.
// Effet éteint : lumières éteintes (pas de voile gris), modes et macro figés (ni clic, ni glisser, ni molette) ;
// seuls On/Off, cadenas et poignée restent actifs.
class EffectStrip : public juce::Component,
                    private juce::Timer
{
public:
    EffectStrip (const ModuleInfo& info, juce::AudioProcessorValueTreeState& apvts, std::function<void (int)> onModeSelected);
    ~EffectStrip() override;

    // Hauteur : en-tête, rangée du bouton de mode, rangées supplémentaires (halftime : division et vitesse) ;
    // au moins la hauteur du knob de la macro.
    int getPreferredHeight() const;

    // Cadenas : état gardé dans le projet par l'éditeur.
    void setLocked (bool shouldBeLocked);
    std::function<void (bool locked)> onLockChanged;

    // Place dans la chaîne, affichée en index HUD (#001). 1 = premier.
    void setIndex (int position);

    // Horloge de l'éditeur (VBlank) : niveau audio de l'effet (0..1, déjà lissé) et animations des lumières.
    // Ne repeint que les contrôles dont la lumière a changé.
    void tick (float level, float seconds);

    DragHandle& getHandle() noexcept { return handle; }

    // Jauge des pas (Splinter / Mutation) : nombre de pas, pas en cours (-1 = aucun) et sa nature (0 direct,
    // 1 déplacé, 2 répété, 3 silence, 10+ glitch). Dessinée à droite des boutons ; ne repeint que si elle change.
    void setStepActivity (int steps, int activeStep, int kind);

    // Bref signal lumineux : l'effet vient d'être réaffiché par un preset.
    void flash();

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void setActive (bool shouldBeActive);
    void timerCallback() override;

    // Sélecteurs « tube » (mode, puis LOOP, SPEED...) côte à côte, renvoyés à la ligne s'ils ne tiennent pas.
    // Place les éléments (apply = vrai) ou mesure seulement la hauteur prise.
    int layoutSelectors (juce::Rectangle<int> area, bool apply);

    juce::String name, macroName, indexText { "#001" };
    juce::Colour colour;
    bool active = false, locked = false;
    float glow = 0.0f;

    BloomKnobLookAndFeel lookAndFeel;
    SightButton power;
    GlyphToggle lock;
    DragHandle handle;
    std::unique_ptr<juce::ParameterAttachment> onAttachment;
    std::unique_ptr<ModeCycleButton> modes;

    // Choix en plus sur l'écran principal (ex. LOOP et SPEED du halftime), avec leur petite étiquette.
    struct ExtraChoice
    {
        std::unique_ptr<TubeSelector> chips;
        juce::String caption;
        juce::Rectangle<int> captionBounds;
        LetterToggleRow toggles;  // ex. « T » des triolets, « D » des pointées, à droite de la rangée
    };
    std::vector<ExtraChoice> extraChoices;

    // Boutons de l'écran principal (RANDOMIZE, CHAOS) : une rangée sous les choix.
    struct MainButtonEntry
    {
        std::unique_ptr<PillButton> button;
        std::unique_ptr<juce::ParameterAttachment> attachment;
    };
    std::vector<MainButtonEntry> mainButtons;
    juce::Rectangle<int> gaugeArea;
    int gaugeSteps = 0, gaugeActive = -1, gaugeKind = 0;
    bool hasMacro = false;

    SafeKnob macro;
    juce::Label macroLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> macroAttachment;
};
