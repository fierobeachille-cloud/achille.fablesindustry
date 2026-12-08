#pragma once

#include "EkozProcessor.h"
#include "single/Widgets.h"

// Fenêtre d'Ekoz (squelette de famille) : preset en grand, train d'échos dessiné (chaque répétition, son niveau, son
// usure), moteur et stéréo en touches, Repeats / Tone / Duck / Echo Level, puis Time, Amount, Age.
namespace ekz
{
    class EchoView : public juce::Component, private juce::Timer
    {
    public:
        explicit EchoView (EkozProcessor& p) : processor (p) { startTimerHz (30); }
        void paint (juce::Graphics&) override;

    private:
        void timerCallback() override;
        EkozProcessor& processor;
        float glow = 0.0f;
        double phase = 0.0;
    };

    // Rangée de touches exclusives reliée à un paramètre à choix.
    class ChoiceRow : public juce::Component
    {
    public:
        ChoiceRow (juce::AudioProcessorValueTreeState& s, const juce::String& paramId);
        ~ChoiceRow() override;
        void resized() override;
        void refresh();

    private:
        juce::AudioProcessorValueTreeState& state;
        juce::String id;
        juce::OwnedArray<juce::TextButton> buttons;
    };
}

class EkozEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit EkozEditor (EkozProcessor&);
    ~EkozEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    static constexpr int baseW = 420, baseH = 680;

private:
    void timerCallback() override;

    EkozProcessor& processor;
    Mix::Look look;
    juce::Component content;
    Mix::PresetBar presetBar;
    ekz::EchoView echoes;
    ekz::ChoiceRow engineRow, stereoRow;
    juce::ComboBox headsBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> headsAttach;
    Mix::Knob repeats, tone, duck, level, amount, division, timeMs, age;
    juce::TextButton syncButton { "Sync" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> syncAttach;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EkozEditor)
};
