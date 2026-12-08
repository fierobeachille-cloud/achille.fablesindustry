#pragma once

#include "SingleProcessor.h"
#include "Widgets.h"

// Fenêtre commune des plugins seuls (squelette de famille) : nom en haut à gauche, preset en très grand avec
// flèches, dessin central, grand bouton Amount au centre en bas avec deux petits réglages autour, logo The Mix
// en bas à droite. « ADVANCED » ouvre tous les réglages du module. Taille de 75 à 200 %.
namespace Mix
{
    // Tracé du niveau de sortie (dessin par défaut) : barres en miroir, la plus récente en lime.
    class LevelTrace : public juce::Component, private juce::Timer
    {
    public:
        explicit LevelTrace (std::function<float()> peakSource) : source (std::move (peakSource)) { startTimerHz (30); }
        void paint (juce::Graphics& g) override;

    private:
        void timerCallback() override;
        std::function<float()> source;
        std::array<float, 64> history {};
        int head = 0;
    };

    // Grille de tous les réglages d'un module (fenêtre ADVANCED).
    class AdvancedPanel : public juce::Component
    {
    public:
        AdvancedPanel (juce::AudioProcessorValueTreeState& state, const ModuleInfo& info);
        void paint (juce::Graphics& g) override;
        void resized() override;

    private:
        juce::OwnedArray<Knob> knobs;
        juce::OwnedArray<juce::ComboBox> boxes;
        juce::OwnedArray<juce::Label> boxLabels;
        juce::OwnedArray<juce::AudioProcessorValueTreeState::ComboBoxAttachment> boxAttachments;
    };
}

class SingleEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SingleEditor (SingleProcessor&);
    ~SingleEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void layoutContent();

    SingleProcessor& processor;
    Mix::Look look;
    juce::Component content;   // dessiné à la taille de base, mis à l'échelle
    Mix::PresetBar presetBar;
    std::unique_ptr<juce::Component> visual;
    std::unique_ptr<Mix::Knob> amount, sideLeft, sideRight;
    std::unique_ptr<Mix::AdvancedPanel> advanced;
    juce::TextButton advancedButton { "Advanced" };
    const int baseW, baseH;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SingleEditor)
};
