#pragma once

#include "ThrowzProcessor.h"
#include "single/Widgets.h"

// Fenêtre de Throwz (squelette de famille, comme Reflekt), version simplifiée : preset en grand, le pad THROW (tenir =
// envoyer, clic droit = KILL), le retour en direct derrière lui ; une ligne : menu Mode, menu Déclenchement (Tenir,
// Latch, Toujours), Reverse, Hold ; cinq réglages fins, puis Swell, Level et Dry cut.
namespace thz
{
    class ThrowPad : public juce::Component, private juce::Timer
    {
    public:
        explicit ThrowPad (ThrowzProcessor& p);
        ~ThrowPad() override { if (killDown) setKill (false); }
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;

    private:
        void timerCallback() override;
        void setThrow (bool on);
        void setKill (bool on);
        ThrowzProcessor& processor;
        bool killDown = false;
        std::array<float, 96> history {};
        int head = 0;
        float send = 0.0f;
    };

    // Menu déroulant compact : « NOM  valeur ▾ ». Un clic ouvre la liste des choix (coché = choix en cours).
    class Dropdown : public juce::Component
    {
    public:
        Dropdown (juce::String labelText, juce::StringArray items, std::function<int()> getter, std::function<void (int)> setter);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;

    private:
        juce::String label;
        juce::StringArray choices;
        std::function<int()> get;
        std::function<void (int)> set;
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
    thz::Dropdown modeMenu, triggerMenu;
    juce::TextButton reverseButton { "Reverse" }, holdButton { "Hold" };
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> attachments;
    Mix::Knob time, length, lowCut, highCut, duck, swell, level, dryCut;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ThrowzEditor)
};
