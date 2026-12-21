#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "fables/FablesTheme.h"

// Petite fenêtre DANS le plugin (pas une fenêtre système : plus fiable dans FL Studio) pour les presets utilisateur
// (brief v12 §7.2) : enregistrer / renommer (nom, catégorie, tags) et confirmer (écraser, supprimer, doublons).
// Le fond assombrit l'éditeur ; Échap ou un clic à côté annule.
class PresetDialog : public juce::Component
{
public:
    struct Choice
    {
        juce::String label;
        std::function<void()> action;
        bool primary = false;
    };

    PresetDialog()
    {
        setWantsKeyboardFocus (true);
        nameEditor.setFont (Fables::value (14.0f));
        nameEditor.setColour (juce::TextEditor::backgroundColourId, Fables::well);
        nameEditor.setColour (juce::TextEditor::textColourId, Fables::ink);
        nameEditor.setColour (juce::TextEditor::outlineColourId, Fables::inkOff);
        nameEditor.setColour (juce::TextEditor::focusedOutlineColourId, Fables::chorus);
        nameEditor.setColour (juce::CaretComponent::caretColourId, Fables::chorus);
        nameEditor.setInputRestrictions (60);
        nameEditor.onReturnKey = [this] { pressPrimary(); };
        nameEditor.onEscapeKey = [this] { cancel(); };
        addChildComponent (nameEditor);
    }

    // Formulaire : nom, catégorie (une seule), tags (plusieurs). onConfirm reçoit les valeurs.
    void showForm (const juce::String& formHeading, const juce::String& initialName, const juce::StringArray& categories,
                   const juce::String& category, const juce::StringArray& allTags, const juce::StringArray& tags,
                   const juce::String& confirmLabel,
                   std::function<void (const juce::String&, const juce::String&, const juce::StringArray&)> onConfirm)
    {
        reset (formHeading, {});
        form = true;
        nameEditor.setText (initialName, false);
        nameEditor.setVisible (true);
        categoryNames = categories;
        selectedCategory = juce::jmax (0, categories.indexOf (category));
        tagNames = allTags;
        selectedTags = tags;

        choices.push_back ({ confirmLabel, [this, onConfirm]
        {
            const auto name = nameEditor.getText().trim();

            if (name.isEmpty())
            {
                message = "Give it a name";
                repaint();
                return;
            }

            if (onConfirm != nullptr)
                onConfirm (name, categoryNames[selectedCategory], selectedTags);
        }, true });
        choices.push_back ({ "Cancel", [this] { cancel(); } });
        open();
        // L'éditeur coupe le clavier de tous ses éléments (FL garde la barre d'espace) : on le rend au champ.
        setWantsKeyboardFocus (true);
        nameEditor.setWantsKeyboardFocus (true);
        nameEditor.setMouseClickGrabsKeyboardFocus (true);
        nameEditor.grabKeyboardFocus();
        nameEditor.selectAll();
    }

    // Question : un message et 2 ou 3 boutons.
    void showQuestion (const juce::String& questionHeading, const juce::String& questionText, std::vector<Choice> buttons)
    {
        reset (questionHeading, questionText);
        choices = std::move (buttons);
        open();
        setWantsKeyboardFocus (true);
        grabKeyboardFocus();
    }

    bool canType() const { return nameEditor.isVisible() && nameEditor.getWantsKeyboardFocus(); }
    void setMessage (const juce::String& newMessage) { message = newMessage; repaint(); }
    // Fermé : le clavier retourne à l'hôte.
    void close()
    {
        if (hasKeyboardFocus (true))
            giveAwayKeyboardFocus();

        setVisible (false);
        nameEditor.setVisible (false);

        if (onClosed != nullptr)
            onClosed();
    }

    std::function<void()> onClosed;

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.6f));
        const auto box = card.toFloat();
        g.setColour (Fables::panel);
        g.fillRoundedRectangle (box, 10.0f);
        g.setColour (Fables::inkOff);
        g.drawRoundedRectangle (box.reduced (0.5f), 10.0f, 1.0f);

        auto area = card.reduced (20, 16);
        g.setColour (Fables::ink);
        g.setFont (Fables::title (15.0f));
        g.drawText (heading.toUpperCase(), area.removeFromTop (24), juce::Justification::centredLeft, true);

        if (text.isNotEmpty())
        {
            g.setColour (Fables::inkMuted);
            g.setFont (Fables::label (12.0f));
            g.drawFittedText (text, area.removeFromTop (44), juce::Justification::centredLeft, 3);
        }

        if (form)
        {
            g.setColour (Fables::inkMuted);
            g.setFont (Fables::label (10.0f));
            g.drawText ("CATEGORY", categoryLabel, juce::Justification::centredLeft, false);
            g.drawText ("TAGS", tagLabel, juce::Justification::centredLeft, false);

            for (int i = 0; i < categoryNames.size(); ++i)
                drawPill (g, pillBounds (categoryRow, i, categoryNames.size()), categoryNames[i], i == selectedCategory);

            for (int i = 0; i < tagNames.size(); ++i)
                drawPill (g, pillBounds (tagRow, i, tagNames.size()), tagNames[i], selectedTags.contains (tagNames[i]));
        }

        if (message.isNotEmpty())
        {
            g.setColour (Fables::distortion);
            g.setFont (Fables::label (11.0f));
            g.drawText (message, messageArea, juce::Justification::centredLeft, true);
        }

        for (size_t i = 0; i < choices.size(); ++i)
            drawPill (g, buttonBounds ((int) i), choices[i].label, choices[i].primary);
    }

    void resized() override
    {
        const auto height = form ? 250 : 170;
        card = getLocalBounds().withSizeKeepingCentre (juce::jmin (360, getWidth() - 24), juce::jmin (height, getHeight() - 24));
        auto area = card.reduced (20, 16);
        area.removeFromTop (24 + (text.isNotEmpty() ? 44 : 6));

        if (form)
        {
            nameEditor.setBounds (area.removeFromTop (30));
            area.removeFromTop (10);
            categoryLabel = area.removeFromTop (14);
            categoryRow = area.removeFromTop (28);
            area.removeFromTop (6);
            tagLabel = area.removeFromTop (14);
            tagRow = area.removeFromTop (28);
        }

        messageArea = area.removeFromTop (18);
        buttonRow = card.reduced (20, 16).removeFromBottom (30);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const auto p = e.getPosition();

        if (! card.contains (p))
            return cancel();

        if (form)
        {
            for (int i = 0; i < categoryNames.size(); ++i)
                if (pillBounds (categoryRow, i, categoryNames.size()).contains (p))
                    selectedCategory = i;

            for (int i = 0; i < tagNames.size(); ++i)
                if (pillBounds (tagRow, i, tagNames.size()).contains (p))
                {
                    if (selectedTags.contains (tagNames[i]))
                        selectedTags.removeString (tagNames[i]);
                    else
                        selectedTags.add (tagNames[i]);
                }
        }

        for (size_t i = 0; i < choices.size(); ++i)
            if (buttonBounds ((int) i).contains (p) && choices[i].action != nullptr)
                return choices[i].action();

        repaint();
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey)
            cancel();
        else if (key == juce::KeyPress::returnKey)
            pressPrimary();
        else
            return false;

        return true;
    }

private:
    void reset (const juce::String& newHeading, const juce::String& newText)
    {
        heading = newHeading;
        text = newText;
        message.clear();
        choices.clear();
        form = false;
        nameEditor.setVisible (false);
    }

    void open()
    {
        setVisible (true);
        toFront (false);
        resized();
        repaint();
    }

    void cancel() { close(); }

    void pressPrimary()
    {
        for (auto& c : choices)
            if (c.primary && c.action != nullptr)
                return c.action();
    }

    static juce::Rectangle<int> pillBounds (juce::Rectangle<int> row, int index, int count)
    {
        const auto width = juce::jmin (96, (row.getWidth() - 8 * (count - 1)) / juce::jmax (1, count));
        return { row.getX() + index * (width + 8), row.getY(), width, row.getHeight() };
    }

    juce::Rectangle<int> buttonBounds (int index) const
    {
        // Boutons alignés à droite : le principal en premier dans la liste, affiché à droite.
        const auto count = (int) choices.size();
        const auto width = 104;
        return { buttonRow.getRight() - (count - index) * (width + 8) + 8, buttonRow.getY(), width, buttonRow.getHeight() };
    }

    static void drawPill (juce::Graphics& g, juce::Rectangle<int> b, const juce::String& label, bool on)
    {
        const auto r = b.toFloat().reduced (0.5f);
        g.setColour (on ? Fables::chorus.withAlpha (0.22f) : Fables::panelRaised);
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (on ? Fables::chorus : Fables::inkOff);
        g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
        g.setColour (on ? Fables::ink : Fables::inkMuted);
        g.setFont (Fables::label (11.0f));
        g.drawText (label.toUpperCase(), b, juce::Justification::centred, false);
    }

    juce::TextEditor nameEditor;
    juce::String heading, text, message;
    std::vector<Choice> choices;
    bool form = false;
    juce::StringArray categoryNames, tagNames, selectedTags;
    int selectedCategory = 0;
    juce::Rectangle<int> card, categoryLabel, categoryRow, tagLabel, tagRow, messageArea, buttonRow;
};
