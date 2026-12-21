#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <vector>

// Undo / redo (un pas = un geste de souris) et comparaison A/B.
// Utilisé uniquement depuis le thread GUI. L'automation de l'hôte n'entre pas dans l'historique.
class StateHistory
{
public:
    explicit StateHistory (juce::AudioProcessorValueTreeState& state) : apvts (state) {}

    void beginGesture() { pending = apvts.copyState(); }

    void endGesture()
    {
        if (! pending.isValid())
            return;

        if (! apvts.copyState().isEquivalentTo (pending))
            pushUndo (pending);

        pending = {};
    }

    bool canUndo() const noexcept { return ! undoStack.empty(); }
    bool canRedo() const noexcept { return ! redoStack.empty(); }

    void undo() { step (undoStack, redoStack); }
    void redo() { step (redoStack, undoStack); }

    int getActiveSlot() const noexcept { return activeSlot; }

    // Passe de A à B (ou l'inverse). La première fois, B part d'une copie de A.
    void selectSlot (int slot)
    {
        pending = {};

        if (slot == activeSlot)
            return;

        slots[(size_t) activeSlot] = apvts.copyState();
        activeSlot = slot;

        if (slots[(size_t) slot].isValid())
            apvts.replaceState (slots[(size_t) slot].createCopy());

        undoStack.clear();
        redoStack.clear();
    }

private:
    static constexpr size_t maxSteps = 64;

    void pushUndo (juce::ValueTree snapshot)
    {
        undoStack.push_back (std::move (snapshot));

        if (undoStack.size() > maxSteps)
            undoStack.erase (undoStack.begin());

        redoStack.clear();
    }

    void step (std::vector<juce::ValueTree>& from, std::vector<juce::ValueTree>& to)
    {
        pending = {};

        if (from.empty())
            return;

        to.push_back (apvts.copyState());
        apvts.replaceState (from.back());
        from.pop_back();
    }

    juce::AudioProcessorValueTreeState& apvts;
    juce::ValueTree pending;
    std::vector<juce::ValueTree> undoStack, redoStack;
    std::array<juce::ValueTree, 2> slots;
    int activeSlot = 0;
};
