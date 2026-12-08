#pragma once

#include "ReflektProcessor.h"
#include "single/Widgets.h"

// Fenêtre de Reflekt (squelette de famille) : preset en grand, forme du déclin (grave, médium, aigu, pré-délai, niveau
// en direct en lime), espace et époque en touches, réglages fins, puis Pre-delay, Amount, Decay.
namespace rfk
{
    class DecayView : public juce::Component, private juce::Timer
    {
    public:
        explicit DecayView (ReflektProcessor& p) : processor (p) { startTimerHz (30); }
        void paint (juce::Graphics&) override;

    private:
        void timerCallback() override;
        ReflektProcessor& processor;
        float glow = 0.0f;
    };

    class ChoiceRow : public juce::Component
    {
    public:
        ChoiceRow (juce::AudioProcessorValueTreeState& s, const juce::String& paramId);
        void resized() override;
        void refresh();

    private:
        juce::AudioProcessorValueTreeState& state;
        juce::String id;
        juce::OwnedArray<juce::TextButton> buttons;
    };
}

class ReflektEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ReflektEditor (ReflektProcessor&);
    ~ReflektEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    static constexpr int baseW = 420, baseH = 680;

private:
    void timerCallback() override;

    ReflektProcessor& processor;
    Mix::Look look;
    juce::Component content;
    Mix::PresetBar presetBar;
    rfk::DecayView decayView;
    rfk::ChoiceRow spaceRow, eraRow;
    juce::TextButton freezeButton { "Freeze" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> freezeAttach;
    Mix::Knob size, tone, bass, damping, width, modulation, predelay, amount, decay;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReflektEditor)
};
