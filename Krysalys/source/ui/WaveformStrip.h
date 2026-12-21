#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "dsp/core/WaveformTap.h"

#include <array>

class ChrysalisProcessor;

// Waveforms LED (Suite 3, CLAUDE.md étape 3) : bande pleine largeur, deux lignes de petits points lumineux sur fond
// presque noir. En haut l'entrée (blanc bleuté), en bas la sortie, dans la couleur des effets actifs (mélange pondéré
// par leur Mix et le Dry / Wet, comme la fleur). Défilement de droite à gauche, fenêtre d'environ 3 s ; les
// transitoires s'allument plus fort. En bypass, la sortie reprend la ligne d'entrée.
// Altération digitale de la sortie (Suite 5, CLAUDE.md), dosée par le Mix de l'effet et le Dry / Wet, absente quand
// l'effet est coupé : chorus / doubler / flanger = copie fantôme décalée qui dédouble la ligne ; phaser = reflet irisé
// qui glisse ; EQ = température des points (chauds si les graves dominent, froids si les aigus dominent) ;
// distorsion = crêtes aplaties et carrées, bords dentelés, pixels décalés, couleur vers l'orange ; bitcrusher / lo-fi =
// paliers verticaux et petites tranches glitch.
// Coût : la grille éteinte est une image faite au redimensionnement ; à chaque image, seuls les points allumés sont
// dessinés, regroupés en quelques listes de rectangles. Capture audio coupée quand la bande est cachée.
class WaveformStrip : public juce::Component
{
public:
    explicit WaveformStrip (ChrysalisProcessor& processor);
    ~WaveformStrip() override;

    // Une image : lit les nouvelles colonnes, met à jour la couleur de sortie, redessine si quelque chose a bougé.
    void tick();

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;
    void mouseUp (const juce::MouseEvent&) override;

    // Vue (Suite 6, CLAUDE.md) : entrée + sortie, ou sortie seule ; ligne Différence (sortie - entrée) en option.
    // Préférences globales : l'éditeur les range et les rend au démarrage.
    void setView (bool outputOnly, bool difference);
    bool isOutputOnly() const noexcept { return outputOnly; }
    bool showsDifference() const noexcept { return difference; }
    int getLaneCount() const noexcept { return (int) lanes.size(); }
    std::function<void (bool outputOnly, bool difference)> onViewChanged;
    juce::Rectangle<int> getViewButtonBounds() const noexcept { return viewButton; }
    juce::Rectangle<int> getDifferenceButtonBounds() const noexcept { return differenceButton; }

    // Force de chaque altération (0..1 ; warmth : -1 froid .. +1 chaud), d'après les effets allumés.
    struct Alterations
    {
        float ghost = 0.0f, iris = 0.0f, warmth = 0.0f, square = 0.0f, steps = 0.0f;
    };

    const Alterations& getAlterations() const noexcept { return alterations; }

    // Tests : colonnes reçues depuis l'ouverture, couleur de la ligne de sortie.
    juce::uint64 getColumnsReceived() const noexcept { return received; }
    juce::Colour getOutputColour() const noexcept { return outputColour; }

    static constexpr float dotPitch = 4.0f;
    static const juce::Colour inputColour, differenceColour;

private:
    void updateOutputColour();
    void updateAlterations();
    enum class Lane { input, output, difference };
    void drawLane (juce::Graphics&, juce::Rectangle<float> area, Lane lane) const;
    void layoutLanes();

    ChrysalisProcessor& processor;
    std::array<WaveformTap::Column, WaveformTap::columnsPerWindow> history {};  // plus ancienne en tête
    juce::uint64 lastWritten = 0, received = 0;
    juce::Colour outputColour;
    Alterations alterations;
    float irisPhase = 0.0f;
    juce::Image unlitDots;  // grille éteinte, refaite dans resized() (jamais pendant paint)
    std::vector<std::pair<Lane, juce::Rectangle<float>>> lanes;
    juce::Rectangle<int> viewButton, differenceButton;
    bool outputOnly = false, difference = false;
};
