#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"
#include "ui/AdvancedColumns.h"
#include "ui/EffectStrip.h"
#include "ui/EffectsMenu.h"
#include "ui/FlowerView.h"
#include "ui/GuideOverlay.h"
#include "ui/HalftimeView.h"
#include "ui/ModulePanel.h"
#include "ui/MutationDock.h"
#include "ui/PresetBrowser.h"
#include "ui/PresetDialog.h"
#include "ui/ReorderList.h"
#include "ui/ScrollGuard.h"
#include "ui/TopBar.h"
#include "ui/WaveformStrip.h"
#include "ui/fables/BloomKnobLookAndFeel.h"
#include "ui/fables/FablesButtons.h"
#include "ui/fables/FablesMenuLookAndFeel.h"
#include "ui/fables/GroundView.h"
#include "ui/fables/LevelFollower.h"

// Fenêtre du plugin, deux mises en page :
//   - avec fleur : barre du haut, Fables à gauche, à droite les effets (bandes ou réglages avancés) puis
//     Dry / Wet et Output ;
//   - compacte (fleur masquée) : fenêtre réduite à la colonne des effets, barre du haut sur deux rangées.
// Les effets se réordonnent par glisser-déposer (poignée), le titre EFFECTS ouvre le panneau des effets affichés.
class ChrysalisEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget
{
public:
    explicit ChrysalisEditor (ChrysalisProcessor&);
    ~ChrysalisEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // Chaque geste de souris = un pas d'undo.
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    // Écran principal ou réglages avancés (clé à molette).
    void setAdvanced (bool shouldShowAdvanced);

    // Banc d'essai (captures, mesures) : avance les animations de « seconds » sans minuteur.
    void advanceAnimation (float seconds);
    juce::Component& getFlowerComponent() noexcept { return flower; }

    // Niveau 0..1 des lumières de chaque module (brief v10 étape 2), mis à jour à chaque image.
    float getModuleLevel (int module) const noexcept
    {
        return juce::isPositiveAndBelow (module, (int) moduleLevels.size()) ? moduleLevels[(size_t) module] : 0.0f;
    }
    juce::Viewport& getAdvancedViewport() noexcept { return rackViewport; }
    int getAdvancedColumnWidth() const noexcept { return advancedColumnWidth; }

    // Masque Fables : la fenêtre passe en mise en page compacte. remember = enregistrer dans les préférences.
    void setFlowerHidden (bool hidden, bool remember = true);

    // Menu déroulant EFFECTS (afficher / masquer les effets, par catégorie ; brief v11 §2).
    void showEffectsMenu (bool shouldShow);

    // Manuel en schémas (bouton « ? »).
    void showGuide (bool shouldShow);

    // Presets utilisateur (v12 §7) : actions de la barre du haut, et import par glisser-déposer d'un
    // .chrysalispreset ou .chrysalispack sur la fenêtre.
    void runUserAction (TopBar::UserAction action);
    void importPresets (const juce::File& file);
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;
    PresetDialog& getPresetDialog() noexcept { return presetDialog; }
    TopBar& getTopBar() noexcept { return topBar; }

    // Navigateur de presets (clic sur le nom) : recherche et filtres, presets USER en tête.
    void openPresetBrowser();

    // Options (Q8) : menu à cocher, sous la zone donnée (écran).
    void showOptionsMenu (juce::Rectangle<int> screenArea);
    void toggleOption (int itemId);  // aussi pour les tests

    // Taille de la fenêtre (Suite 4) : 0,75 à 2 (1 = taille d'origine).
    static constexpr float minScale = 0.75f, maxScale = 2.0f;

    // Tests : fichier de préférences à part (jamais celles de l'utilisateur). Vide = emplacement normal.
    static juce::File& preferencesFileOverride();
    void setUiScale (float scale);
    float getUiScale() const noexcept { return uiScale; }
    juce::Component& getContent() noexcept { return content; }

    // Image figée de la fleur (Suite 8) : le dessin actuel, tel quel, rendu à l'échelle donnée (3 = haute définition).
    juce::Image renderFlowerImage (float scale);
    bool writeFlowerImage (const juce::File& file, float scale = 3.0f);
    void exportFlowerImage();  // fenêtre « Enregistrer sous », PNG
    WaveformStrip& getWaveformStrip() noexcept { return waveforms; }

    // Carte FLIP du manuel (v15) : nom et phrase de chaque preset FLIP.
    static std::vector<std::pair<juce::String, juce::String>> flipPresetCards (const PresetManager& presets)
    {
        std::vector<std::pair<juce::String, juce::String>> cards;

        for (int i = 0; i < presets.getNumPresets(); ++i)
            if (presets.isFlip (i))
                cards.push_back ({ presets.getName (i), presets.getDescription (i) });

        return cards;
    }
    EffectStrip& getStripForTest (int module) noexcept { return *strips[(size_t) module]; }
    MutationDock* getMutationDockForTest() noexcept { return mutationDock.get(); }
    PresetBrowser& getPresetBrowser() noexcept { return presetBrowser; }

    // Effets décrits par le manuel (aussi utilisé pour l'export PDF).
    static std::vector<GuideOverlay::Effect> guideEffects (const Rack& rack);

    // Tailles des deux mises en page (à l'échelle 100 %).
    static constexpr int fullWidth = 1060, compactWidth = 440, windowHeight = 660;

private:
    // Horloge de l'interface, synchronisée à l'écran : barre du haut et mise à jour de la colonne des effets
    // (ordre, effets affichés, cadenas : undo, A/B, preset, projet rechargé). Rien ne tourne fenêtre cachée.
    void onFrame (double nowSeconds);
    static void releaseKeyboardFocus (juce::Component& component);
    void refreshRack();
    void layoutRack();
    void reorder (const std::vector<int>& visibleModulesInOrder);
    void setupGlobalKnob (juce::Slider& knob, HudCaption& caption, const juce::String& text, juce::Colour accent);
    juce::String rackSignature() const;

    ChrysalisProcessor& chrysalis;
    juce::TooltipWindow tooltips { this, 600 };
    std::unique_ptr<juce::PropertiesFile> preferences;  // préférences globales (pas dans les presets)

    // Suite 4 : toute l'interface vit dans ce conteneur, mis en page à la taille de base puis mis à l'échelle d'un
    // bloc (75 à 200 %, rapport largeur / hauteur fixe). Taille mémorisée dans les préférences globales.
    juce::Component content;
    float uiScale = 1.0f;
    bool settingScale = false;  // pendant applyScale() : la taille suit l'échelle, pas l'inverse
    void applyScale();
    int baseWidth() const noexcept;
    juce::String shownRackSignature;
    bool advanced = false, compact = false;

    FablesMenuLookAndFeel menuLookAndFeel;  // style des menus déroulants (déclaré avant ce qui l'utilise)
    GroundView ground;  // fond Fables mis en cache, derrière tout le reste
    TopBar topBar;
    FlowerView flower;
    WaveformStrip waveforms { chrysalis };  // option « LED waveforms » (Suite 3), préférence globale
    static constexpr int waveformHeight = 76;
    GlowTitleButton effectsButton { "EFFECTS", Theme::cyan };
    double lastSlowTick = 0.0;

    // Lumières qui respirent avec le son (brief v10) : crête de sortie de chaque module -> niveau 0..1.
    std::vector<LevelFollower> levelFollowers;  // un par module du rack, alloués dans le constructeur
    std::vector<float> moduleLevels;
    double lastFrameTime = 0.0;
    float lightsSeconds = 0.0f;

    // Knobs globaux, en bas de la colonne des effets : Dry / Wet et Output (Floraison, brief v10 étape 4).
    // Blanc / gris clair : ils n'appartiennent à aucun effet (brief v11 §1). Ils respirent avec l'effet le plus fort.
    BloomKnobLookAndFeel amountLookAndFeel { Fables::neutral }, outputLookAndFeel { Fables::neutral };
    juce::Slider outputKnob, amountKnob;
    HudCaption outputCaption, amountCaption;
    juce::AudioProcessorValueTreeState::SliderAttachment outputAttachment, amountAttachment;

    // Écran principal : une bande par effet affiché.
    std::vector<std::unique_ptr<EffectStrip>> strips;
    std::unique_ptr<MutationDock> mutationDock;  // effet vedette : panneau sous la fleur, toujours affiché
    int mutationIndex = -1;
    ReorderList stripList;
    ScrollingViewport stripViewport;

    // Réglages avancés (clé à molette).
    std::unique_ptr<HalftimeView> halftimeView;
    std::unique_ptr<HalftimeBandSlider> halftimeBand;
    std::vector<std::unique_ptr<ModulePanel>> panels;
    ReorderList panelList;
    int advancedColumnWidth = AdvancedColumns::columnWidth;  // v14 A : colonnes élargies pour remplir la fenêtre
    // Réglages avancés en colonnes (v12 §3) : un panneau par colonne, de gauche à droite dans l'ordre de la chaîne.
    std::vector<std::unique_ptr<AdvancedColumns::Column>> columns;
    AdvancedColumns::HorizontalViewport rackViewport;
    AdvancedColumns::EdgeFade leftFade { true }, rightFade { false };
    void updateEdgeFades();

    std::unique_ptr<GuideOverlay> guide;
    PresetBrowser presetBrowser;
    PresetDialog presetDialog;  // déclaré après : passe devant le navigateur
    std::vector<PresetBrowser::Item> presetBrowserItems();
    void refreshPresetBrowser();
    std::unique_ptr<juce::FileChooser> fileChooser;
    void showSaveForm (bool overwriteCurrent);

    // Horloge d'image : suit le signal de l'écran (VBlank). Sous Windows, JUCE ne dessine la fenêtre qu'à ce signal ;
    // s'il cesse (message perdu par l'hôte, écran en veille), plus rien ne se redessine et la fleur paraît figée.
    // Surveillance : sans signal depuis 0,5 s alors que la fenêtre est visible, l'éditeur passe en rendu logiciel et
    // se redessine lui-même à 30 images / s, jusqu'au retour du signal.
    void onVBlankFrame (double now);
    void checkFrameClock();
    double lastVBlankWallClock = 0.0;
    bool frameFallback = false;

    // Déclarées en dernier : leurs rappels utilisent les composants ci-dessus.
    juce::VBlankAttachment frameClock { this, [this] (double now) { onVBlankFrame (now); } };
    juce::TimedCallback frameWatchdog { [this] { checkFrameClock(); } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChrysalisEditor)
};
