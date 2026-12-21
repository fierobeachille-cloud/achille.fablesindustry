#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "../dsp/EffectModule.h"
#include "Controls.h"

// Panneau « EFFECTS » (brief v9 §8) : tous les effets, rangés par catégorie (Modulation, Space, Color, Creative),
// avec une case Afficher / Masquer et un bouton ADD pour les effets masqués. Se pose par-dessus le plugin,
// se ferme avec Échap, un clic à côté ou le bouton CLOSE.
class EffectsManager : public juce::Component
{
public:
    struct Entry
    {
        int module = -1;
        juce::String name;
        juce::Colour colour;
        ModuleCategory category = ModuleCategory::color;
    };

    explicit EffectsManager (std::vector<Entry> entries);

    // Couleur d'accent d'une catégorie (palette du moodboard).
    static juce::Colour categoryColour (ModuleCategory category);

    void setVisibleModules (const std::vector<bool>& visible);

    std::function<void (int module, bool visible)> onVisibilityChanged;
    std::function<void()> onClose;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void visibilityChanged() override;

private:
    struct Row
    {
        Entry entry;
        std::unique_ptr<CheckBox> show;
        std::unique_ptr<TextKey> add;
        juce::Rectangle<int> bounds;
    };

    juce::Rectangle<int> cardBounds() const;

    std::vector<Row> rows;
    std::vector<std::pair<ModuleCategory, juce::Rectangle<int>>> headers;
    TextKey closeButton { "CLOSE", Theme::cyan };
};
