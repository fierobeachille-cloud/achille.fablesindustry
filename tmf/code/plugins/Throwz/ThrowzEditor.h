#pragma once

#include "ThrowzProcessor.h"
#include "Reflekt/ReflektEditor.h"   // rfk::ChoiceRow
#include "single/Widgets.h"

// Fenêtre de Throwz (squelette de famille, comme Reflekt) : preset en grand, le pad THROW (tenir = envoyer, ou un clic
// en LATCH), le retour en direct derrière lui, les six modes, les commutateurs (Latch, Always, Reverse, Hold, Kill),
// six réglages fins, puis Swell, Level et Dry cut.
namespace thz
{
    class ThrowPad : public juce::Component, private juce::Timer
    {
    public:
        explicit ThrowPad (ThrowzProcessor& p);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;

    private:
        void timerCallback() override;
        void setThrow (bool on);
        ThrowzProcessor& processor;
        std::array<float, 96> history {};
        int head = 0;
        float send = 0.0f;
    };
}

class ThrowzEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ThrowzEditor (ThrowzProcessor&);
    ~ThrowzEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    static constexpr int baseW = 420, baseH = 680;

private:
    void timerCallback() override;

    ThrowzProcessor& processor;
    Mix::Look look;
    juce::Component content;
    Mix::PresetBar presetBar;
    thz::ThrowPad pad;
    rfk::ChoiceRow modeRow;
    juce::TextButton latchButton { "Latch" }, alwaysButton { "Always" }, reverseButton { "Reverse" }, holdButton { "Hold" }, killButton { "Kill" };
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> attachments;
    Mix::Knob time, length, lowCut, highCut, duck, width, swell, level, dryCut;
    bool killDown = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ThrowzEditor)
};
