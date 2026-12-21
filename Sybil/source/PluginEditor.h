#pragma once

#include "PluginProcessor.h"
#include "Theme.h"

#include <deque>

// Bouton rotatif de la famille : graduations violettes, la dernière en lime.
class SybilLook : public Mix::Look
{
public:
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
};

class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::String& label, const juce::String& help, bool big = false);
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    juce::Slider slider;
    juce::String label;
    bool big;
    juce::RangedAudioParameter& param;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// Les 4 dernières secondes : forme d'onde, S et transitoires repérés, baisse appliquée.
class EventView : public juce::Component
{
public:
    explicit EventView (SybilProcessor& p) : processor (p) {}
    void update();
    void paint (juce::Graphics&) override;

private:
    static constexpr double seconds = 4.0;
    SybilProcessor& processor;
    std::deque<sybil::Peak> peaks;
    std::deque<sybil::LoggedEvent> events;
    int64_t position = 0;
};

// Grand bouton rond : « Écouter », puis anneau de progression pendant l'écoute.
class ListenButton : public juce::Button
{
public:
    ListenButton() : juce::Button ("listen") { setTitle (Mix::utf ("Écouter")); }
    void set (bool isListening, float newProgress, int newCount);
    void paintButton (juce::Graphics&, bool, bool) override;

private:
    bool listening = false;
    float progress = 0.0f;
    int count = 0;
};

class SybilEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SybilEditor (SybilProcessor&);
    ~SybilEditor() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void setAdvanced (bool);

    static constexpr int baseW = 420, simpleH = 486, advancedH = 604;

private:
    void timerCallback() override;
    void refresh();
    int baseH() const { return advancedButton.getToggleState() ? advancedH : simpleH; }

    SybilProcessor& processor;
    SybilLook look;
    juce::TooltipWindow tooltips { this, 600 };
    juce::Component content;
    EventView view;
    ListenButton listenButton;
    Knob amount, transients, sensitivity, range, focus, fade;
    juce::TextButton againButton, deltaButton, advancedButton;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> deltaAttachment;
    juce::String status;
    int profileVersion = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SybilEditor)
};
