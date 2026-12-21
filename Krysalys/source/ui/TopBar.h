#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "../state/Diagnostics.h"
#include "../state/Presets.h"
#include "../state/UserPresets.h"
#include "../state/StateHistory.h"
#include "Controls.h"
#include "LogoMark.h"
#include "fables/FablesButtons.h"

// Barre du haut : logo + version, nom du preset + flèches + dé + save, bypass global, masquer Fables,
// clé à molette (réglages avancés), undo/redo, A/B. Un clic sur le nom du preset ouvre la liste.
// Langage Fables (brief v10 étape 5) : boutons en bulles « galet », nom du preset dans une capsule de verre.
class TopBar : public juce::Component
{
public:
    TopBar (StateHistory& history, PresetManager& presets, juce::AudioProcessorValueTreeState& apvts);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;

    // Molette sur le nom du preset (Q6) : preset suivant / précédent, comme les flèches.
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    juce::Rectangle<int> getPresetBoxBounds() const noexcept { return presetBox; }  // tests

    std::function<void (bool hidden)> onFlowerHiddenChanged;
    std::function<void (bool advanced)> onAdvancedChanged;
    std::function<void()> onRandomize;
    std::function<void()> onGuide;  // bouton « ? » : manuel en schémas

    // Type de hasard du dé (clic droit) : index dans diceModeNames, mémorisé par l'éditeur.
    void setDiceModes (const juce::StringArray& names, int selected);
    std::function<void (int mode)> onDiceModeChanged;

    void setFlowerHidden (bool hidden) { flowerButton.setToggleState (hidden, juce::dontSendNotification); }

    // Mode compact (fleur masquée, fenêtre étroite) : deux rangées, sans le logo.
    void setCompact (bool shouldBeCompact);
    static constexpr int fullHeight = 52, compactHeight = 84;

    // Fables figée (préférence globale, option de la liste des presets).
    void setFablesStill (bool isStill) { fablesStill = isStill; }
    std::function<void (bool still)> onFablesStillChanged;

    // Style des menus (liste des presets, dé) : appartient à l'éditeur.
    void setMenuLookAndFeel (juce::LookAndFeel* newLookAndFeel) { menuLookAndFeel = newLookAndFeel; }

    // Presets utilisateur (v12 §7) : liste en tête du menu, gestion dans un sous-menu. Les actions passent par
    // l'éditeur (fenêtre de dialogue, fichiers).
    enum class UserAction { save, saveAs, update, rename, duplicate, favorite, remove, undoDelete, exportAll, import, openFolder };
    void setUserPresets (UserPresetLibrary* library) { userPresets = library; }
    std::function<void (int entryIndex)> onUserPresetChosen;
    std::function<void (UserAction action)> onUserAction;

    // Navigateur de presets (éditeur) : ouvert par un clic sur le nom ; menu de gestion sous un bouton.
    std::function<void()> onBrowse;
    std::function<void()> onFlip;  // v15 : bouton FLIP près du nom du preset, ouvre le navigateur sur FLIP
    std::function<void (juce::Rectangle<int> screenArea)> onOptions;  // menu des options (Q8)
    void showManageMenu (juce::Rectangle<int> screenArea);
    bool isFablesStill() const noexcept { return fablesStill; }

    // Choix dans la liste des presets (id d'élément du menu). Public pour les tests.
    void handlePresetMenuResult (int result);
    static constexpr int userPresetItemBase = 20000, userActionItemBase = 21000;

    // Met à jour undo / redo, A / B et le nom du preset (appelé par l'horloge de l'éditeur, ~10 fois par seconde).
    void refresh();

    int paintCount = 0;  // journal de diagnostic

private:
    static constexpr int stillFablesItemId = 10001, optionsItemId = 10002;
    UserPresetLibrary* userPresets = nullptr;
    bool shownModified = false;
    float wheelAccumulator = 0.0f;
    void stepPreset (int delta);
    int currentUserIndex() const;
    bool fablesStill = false, compact = false;
    juce::LookAndFeel* menuLookAndFeel = nullptr;

    // Bouton à clic droit : le dé (menu des types de hasard) et le bypass (options de comparaison, Q10).
    struct MenuPebble : public PebbleToggle
    {
        using PebbleToggle::PebbleToggle;
        std::function<void()> onRightClick;

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
            {
                if (onRightClick != nullptr)
                    onRightClick();

                return;
            }

            PebbleToggle::mouseDown (e);
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (! e.mods.isPopupMenu())
                PebbleToggle::mouseUp (e);
        }
    };

    void loadPreset (int index);
    void paintPresetBox (juce::Graphics&);
    void updateGroundDots();
    void showPresetMenu();
    juce::PopupMenu buildManageMenu();
    void showDiceMenu();
    void updateDiceTooltip();

    StateHistory& history;
    PresetManager& presets;
    juce::String shownPresetName;
    juce::StringArray diceModeNames;
    int diceMode = 0;

    IconButton prevButton, nextButton;               // flèches dans la capsule du preset
    PillButton flipButton { "FLIP", Fables::flip };
    PebbleIconButton saveButton, undoButton, redoButton;
    MenuPebble diceButton, bypassButton;
    PebbleToggle flowerButton, advancedButton;
    PebbleSlot slotA { "A" }, slotB { "B" };
    PebbleSlot guideButton { "?" };
    std::unique_ptr<juce::ParameterAttachment> bypassAttachment;

    LogoMark logoMark;                               // logo CRYSALYS (PNG net + halo)
    juce::Rectangle<int> logoArea, presetBox, capsuleArea;
    juce::RectangleList<float> groundDots;           // grille de points du fond, calculée par taille
};
