#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "../dsp/EffectModule.h"
#include "Controls.h"

// Manuel d'usage en schémas (brief v9 §9) : une page d'entrée (comment marche le plugin en 4 schémas), puis une carte
// par effet : icône et nom, mini-schéma de ce qu'il fait au son, « à utiliser pour » / « attention à », ce que fait
// chaque mode en 2 ou 3 mots, sa meilleure place dans la chaîne. Textes en anglais, très courts ; dessins en code.
// Se pose par-dessus le plugin ; se ferme avec Échap, un clic à côté ou CLOSE. Les mêmes pages sont exportées en PDF
// (tests "[.guide]" + tools/images_to_pdf.py) pour la page de vente.
class GuideOverlay : public juce::Component
{
public:
    struct Effect
    {
        juce::String id, name;
        juce::Colour colour;
        juce::StringArray modes;
    };

    explicit GuideOverlay (std::vector<Effect> effects);

    // Presets FLIP (v15) : nom et phrase ; une carte dédiée juste après la page d'entrée.
    void setFlipPresets (std::vector<std::pair<juce::String, juce::String>> presets) { flips = std::move (presets); }

    // Page d'entrée, la carte FLIP s'il y en a, une page par effet, puis la page About (version, crédits, licences).
    int getNumPages() const noexcept { return 2 + (int) effects.size() + (flips.empty() ? 0 : 1); }
    void showPage (int index);
    int getPage() const noexcept { return page; }

    // Dessine une page dans une zone (affichage, ou export en image pour le PDF).
    void paintPage (juce::Graphics& g, juce::Rectangle<float> area, int index) const;

    std::function<void()> onClose;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void visibilityChanged() override;

private:
    juce::Rectangle<int> cardBounds() const;
    void paintIntro (juce::Graphics& g, juce::Rectangle<float> area) const;
    void paintEffect (juce::Graphics& g, juce::Rectangle<float> area, const Effect& effect) const;
    void paintAbout (juce::Graphics& g, juce::Rectangle<float> area) const;
    void paintFlip (juce::Graphics& g, juce::Rectangle<float> area) const;

    std::vector<Effect> effects;
    std::vector<std::pair<juce::String, juce::String>> flips;
    int page = 0;
    IconButton previousButton, nextButton;
    TextKey closeButton { "CLOSE", Theme::cyan };
};
