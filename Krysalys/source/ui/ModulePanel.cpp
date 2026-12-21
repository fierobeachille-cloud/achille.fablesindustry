#include "ModulePanel.h"

#include "Glyphs.h"

namespace
{
    constexpr int padding = 14;
    constexpr int headerHeight = 40;
    constexpr int knobSize = 60;                                       // pétales lisibles dès 60 px
    constexpr int labelHeight = 16;
    constexpr int knobRowHeight = knobSize + labelHeight + 8;
    constexpr int choiceRowHeight = TubeSelector::preferredHeight + 4; // une rangée = un sélecteur « tube »
    constexpr int choiceCaptionWidth = 70;
    constexpr int modeRowHeight = TubeSelector::preferredHeight + 4;
    constexpr int modeButtonWidth = 116;
    constexpr int stackedCaptionHeight = 14;
    constexpr int knobsPerRow = 4;
    constexpr int indexWidth = 40;
    constexpr int handleWidth = 18;
    constexpr int sectionTitleHeight = 26;
    constexpr float corner = 6.0f;
}

ModulePanel::ModulePanel (const ModuleInfo& info, juce::AudioProcessorValueTreeState& apvts, std::function<void (int)> onModeSelected)
    : name (info.name),
      colour (info.colour),
      lookAndFeel (info.colour),
      power (info.colour),
      lock ("Lock", Glyphs::padlock(), Theme::orange)
{
    setComponentID (info.id);  // retrouver la bande ou le panneau d'un effet (tests, captures)
    power.setTooltip ("On / Off");
    power.enableAnimation();
    power.onClick = [this]
    {
        if (onAttachment != nullptr)
            onAttachment->setValueAsCompleteGesture (active ? 0.0f : 1.0f);
    };
    addAndMakeVisible (power);

    lock.setTooltip ("Lock: the dice won't change this effect (settings, on/off, place in the chain). Presets still load it.");
    lock.onClick = [this]
    {
        locked = lock.getToggleState();
        repaint();

        if (onLockChanged != nullptr)
            onLockChanged (locked);
    };
    addAndMakeVisible (lock);
    addAndMakeVisible (handle);

    // Modes (caractères) absents de l'écran principal : première rangée de choix du panneau.
    if (auto* modeParameter = info.modesOnMainScreen ? nullptr : apvts.getParameter (info.modeParamId))
    {
        Choice character { info.modeParamId, nullptr, "CHARACTER" };
        character.cycle = std::make_unique<ModeCycleButton> (*modeParameter, colour);
        character.cycle->onSelect = std::move (onModeSelected);
        addAndMakeVisible (*character.cycle);
        choices.push_back (std::move (character));
    }

    for (const auto& control : info.controls)
    {
        auto* parameter = apvts.getParameter (control.paramId);

        // Réglage affiché par la vue propre du module (ex. curseur Band du halftime), ou masqué (posé par les modes).
        if (parameter == nullptr || control.custom || info.hiddenParamIds.contains (control.paramId))
            continue;

        if (control.kind == ControlSpec::Kind::knob)
        {
            auto knob = std::make_unique<Knob>();
            knob->paramId = control.paramId;
            knob->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            knob->slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            knob->slider.setLookAndFeel (&lookAndFeel);
            knob->slider.setRepaintsOnMouseActivity (true);  // la valeur s'affiche au survol
            knob->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, control.paramId, knob->slider);
            knob->slider.setDoubleClickReturnValue (true, parameter->convertFrom0to1 (parameter->getDefaultValue()));
            knob->slider.getProperties().set (BloomKnobLookAndFeel::bipolarProperty, control.bipolar);

            knob->label.setText (control.label.toUpperCase(), juce::dontSendNotification);
            knob->label.setJustificationType (juce::Justification::centred);
            knob->label.setFont (Fables::label (10.0f).withKerningFactor (0.1f));
            knob->label.setColour (juce::Label::textColourId, Fables::inkMuted);
            knob->label.setInterceptsMouseClicks (false, false);

            addAndMakeVisible (knob->slider);
            addAndMakeVisible (knob->label);
            knobs.push_back (std::move (knob));
        }
        else
        {
            // Un sélecteur « tube », quel que soit le nombre de choix (ex. 12 divisions).
            Choice choice { control.paramId, std::make_unique<TubeSelector> (*parameter, colour), control.label.toUpperCase() };
            choice.toggles.create (control.toggles, apvts, colour, *this);

            addAndMakeVisible (*choice.chips);
            choices.push_back (std::move (choice));
        }
    }

    // Sections : d'abord ce qui n'est dans aucun groupe (knobs puis choix, comme avant), puis chaque groupe titré.
    auto findItem = [this] (const juce::String& id, Item& item)
    {
        for (size_t i = 0; i < knobs.size(); ++i)
            if (knobs[i]->paramId == id)
                return item = { true, i }, true;

        for (size_t i = 0; i < choices.size(); ++i)
            if (choices[i].paramId == id)
                return item = { false, i }, true;

        return false;
    };

    auto inAnyGroup = [&info] (const juce::String& id)
    {
        for (const auto& group : info.groups)
            if (group.paramIds.contains (id))
                return true;

        return false;
    };

    Section loose;

    for (size_t i = 0; i < knobs.size(); ++i)
        if (! inAnyGroup (knobs[i]->paramId))
            loose.items.push_back ({ true, i });

    for (size_t i = 0; i < choices.size(); ++i)
        if (! inAnyGroup (choices[i].paramId))
            loose.items.push_back ({ false, i });

    sections.push_back (std::move (loose));

    for (const auto& group : info.groups)
    {
        Section section;
        section.title = group.title.toUpperCase();

        for (const auto& id : group.paramIds)
            if (Item item; findItem (id, item))
                section.items.push_back (item);

        sections.push_back (std::move (section));
    }

    if (auto* onParameter = apvts.getParameter (info.onParamId))
    {
        onAttachment = std::make_unique<juce::ParameterAttachment> (*onParameter, [this] (float value) { setActive (value >= 0.5f); });
        onAttachment->sendInitialUpdate();
    }
}

void ModulePanel::addGroupView (const juce::String& groupTitle, juce::Component* view, int height)
{
    for (auto& section : sections)
    {
        if (section.title == groupTitle.toUpperCase())
        {
            section.views.push_back ({ view, height });
            addAndMakeVisible (view);
            view->setEnabled (active);
            view->setAlpha (active ? 1.0f : 0.55f);
            resized();
            return;
        }
    }

    jassertfalse;  // groupe inconnu
}

int ModulePanel::layoutSections (juce::Rectangle<int> area, bool apply)
{
    const auto top = area.getY();
    // 4 knobs par rangée au plus ; moins dans une colonne étroite (Advanced en colonnes, v12 §3 : 3 à 250 px).
    const auto perRow = juce::jlimit (1, knobsPerRow, area.getWidth() / (knobSize + 8));
    const auto columnWidth = area.getWidth() / perRow;

    for (auto& section : sections)
    {
        if (section.items.empty() && section.views.empty())
            continue;

        if (section.title.isNotEmpty())
        {
            const auto titleArea = area.removeFromTop (sectionTitleHeight);

            if (apply)
                section.titleBounds = titleArea;
        }

        for (size_t i = 0; i < section.items.size();)
        {
            if (section.items[i].isKnob)
            {
                // Knobs consécutifs : rangées de 4 au plus, centrées.
                std::vector<size_t> run;

                while (i < section.items.size() && section.items[i].isKnob && (int) run.size() < perRow)
                    run.push_back (section.items[i++].index);

                auto rowArea = area.removeFromTop (knobRowHeight);
                rowArea = rowArea.withSizeKeepingCentre ((int) run.size() * columnWidth, rowArea.getHeight());

                if (apply)
                {
                    for (auto index : run)
                    {
                        auto cell = rowArea.removeFromLeft (columnWidth);
                        knobs[index]->slider.setBounds (cell.removeFromTop (knobSize).withSizeKeepingCentre (knobSize, knobSize));
                        knobs[index]->label.setBounds (cell.removeFromTop (labelHeight));
                    }
                }

                continue;
            }

            auto& choice = choices[section.items[i++].index];

            if (choice.cycle != nullptr)
            {
                auto row = area.removeFromTop (modeRowHeight);

                if (apply)
                {
                    choice.captionBounds = row.withWidth (choiceCaptionWidth - 6);
                    choice.cycle->setBounds (row.withTrimmedLeft (choiceCaptionWidth).removeFromLeft (modeButtonWidth)
                                                .withSizeKeepingCentre (modeButtonWidth, TubeSelector::preferredHeight));
                }

                continue;
            }

            // Étiquette à gauche, puis le tube à sa largeur conseillée, puis les boutons à lettre (T, D). Colonne trop
            // étroite pour les trois : l'étiquette passe au-dessus.
            const auto letters = 30 * (int) choice.toggles.entries.size();
            const auto tubeWidth = choice.chips->getPreferredWidth();
            const bool stacked = area.getWidth() < choiceCaptionWidth + tubeWidth + letters;
            const auto captionRow = stacked ? area.removeFromTop (stackedCaptionHeight) : juce::Rectangle<int>();
            auto row = area.removeFromTop (choiceRowHeight);

            if (apply)
            {
                if (stacked)
                    choice.captionBounds = captionRow;
                else
                    choice.captionBounds = row.removeFromLeft (choiceCaptionWidth).withWidth (choiceCaptionWidth - 6);

                row = row.withWidth (juce::jmin (row.getWidth(), tubeWidth + letters));
                row = choice.toggles.layout (row);
                choice.chips->setBounds (row.withSizeKeepingCentre (row.getWidth(), TubeSelector::preferredHeight));
            }
        }

        for (auto& [view, height] : section.views)
        {
            const auto viewArea = area.removeFromTop (height);

            if (apply)
                view->setBounds (viewArea.reduced (0, 2));
        }
    }

    return area.getY() - top;
}

ModulePanel::~ModulePanel()
{
    for (auto& knob : knobs)
        knob->slider.setLookAndFeel (nullptr);
}

void ModulePanel::setPosition (int position)
{
    indexText = "#" + juce::String (position + 1).paddedLeft ('0', 3);
    repaint();
}

void ModulePanel::tick (float level, float seconds)
{
    const auto lit = active ? level : 0.0f;

    if (lookAndFeel.setLevel (lit))
        for (auto& knob : knobs)
            knob->slider.repaint();

    if (power.setLevel (lit) | power.advance (seconds))
        power.repaint();

    for (auto& choice : choices)
    {
        if (choice.cycle != nullptr)
        {
            if (choice.cycle->setLevel (lit) | choice.cycle->advance (seconds))
                choice.cycle->repaint();
        }
        else if (choice.chips->setLevel (lit) | choice.chips->advance (seconds))
        {
            choice.chips->repaint();
        }
    }
}

void ModulePanel::setLocked (bool shouldBeLocked)
{
    locked = shouldBeLocked;
    lock.setToggleState (locked, juce::dontSendNotification);
    repaint();
}

void ModulePanel::setActive (bool shouldBeActive)
{
    active = shouldBeActive;
    power.setToggleState (active, juce::dontSendNotification);

    // Éteint : réglages figés (ni clic, ni glisser, ni molette) ; knobs et modes éteignent leurs lumières d'eux-mêmes
    // (isEnabled), sans voile gris. La vue propre du halftime, qui ne sait pas se dessiner éteinte, reste voilée.
    for (auto& knob : knobs)
    {
        knob->slider.setEnabled (active);
        knob->label.setColour (juce::Label::textColourId, active ? Fables::inkMuted : Fables::inkOff);
    }

    for (auto& choice : choices)
    {
        choice.component().setEnabled (active);

        choice.toggles.setEnabled (active);
    }

    if (extraView != nullptr)
    {
        extraView->setEnabled (active);
        extraView->setAlpha (active ? 1.0f : 0.55f);
    }

    for (auto& section : sections)
        for (auto& [view, height] : section.views)
        {
            view->setEnabled (active);
            view->setAlpha (active ? 1.0f : 0.55f);
        }

    repaint();
}

void ModulePanel::setExtraView (juce::Component* view, int height)
{
    extraView = view;
    extraViewHeight = height;
    addAndMakeVisible (view);
    view->setEnabled (active);
    view->setAlpha (active ? 1.0f : 0.55f);
    resized();
}

int ModulePanel::getPreferredHeight() const
{
    auto* self = const_cast<ModulePanel*> (this);
    return headerHeight + extraViewHeight + self->layoutSections ({ 0, 0, juce::jmax (100, getWidth() - 2 * padding), 100000 }, false) + padding;
}

void ModulePanel::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat().reduced (0.5f);

    // Même surface que les bandes de l'écran principal : panneau mat, liseré clair en haut, contour sombre,
    // ligne de circuit à la couleur de l'effet. Pas de bordure colorée.
    g.setColour (Fables::panel.withAlpha (0.94f));
    g.fillRoundedRectangle (b, corner);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawHorizontalLine ((int) b.getY() + 1, b.getX() + corner, b.getRight() - corner);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (b, corner, 1.0f);

    {
        const auto y = b.getY();
        const auto left = b.getX() + 14.0f, right = b.getRight() - 14.0f;
        g.setColour (colour.withAlpha (active ? 0.7f : 0.2f));
        g.fillRect (left, y, 18.0f, 1.0f);
        g.fillRect (right - 26.0f, y, 26.0f, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.12f * (active ? 1.0f : 0.5f)));
        g.fillRect (left + 24.0f, y, right - 30.0f - (left + 24.0f), 1.0f);
    }

    if (locked)
    {
        g.setColour (Theme::orange.withAlpha (0.06f));
        g.fillRoundedRectangle (b, corner);
        g.setColour (Theme::orange.withAlpha (0.4f));
        g.drawRoundedRectangle (b.reduced (0.5f), corner, 1.0f);
    }

    // En-tête : index HUD dans la couleur de l'effet, puis le nom en Archivo Expanded.
    auto header = getLocalBounds().reduced (padding, 0).removeFromTop (headerHeight);
    header.removeFromLeft (34);
    header.removeFromRight (handleWidth + 34);

    // Colonne étroite : pas d'index (l'ordre se lit de gauche à droite), et le nom rapetisse pour tenir en entier.
    const auto title = name.toUpperCase();
    const auto fullWidth = (float) juce::GlyphArrangement::getStringWidth (Fables::title (13.0f), title);

    if ((float) header.getWidth() - (float) indexWidth >= fullWidth)
    {
        g.setFont (Fables::value (10.0f));
        g.setColour (active ? colour : Fables::inkOff);
        g.drawText (indexText, header.removeFromLeft (indexWidth), juce::Justification::centredLeft, false);
    }

    const auto size = juce::jlimit (9.0f, 13.0f, 13.0f * (float) header.getWidth() / juce::jmax (1.0f, fullWidth));
    g.setFont (Fables::title (size));
    g.setColour (active ? Fables::ink : Fables::inkMuted);
    g.drawFittedText (title, header, juce::Justification::centredLeft, 1, 0.8f);

    // Titres de groupe (TIMING, SOUND...) : petites capitales dans la couleur de l'effet, filet discret.
    for (const auto& section : sections)
    {
        if (section.title.isEmpty() || section.titleBounds.isEmpty())
            continue;

        const auto titleArea = section.titleBounds.toFloat().withTrimmedTop (6.0f);
        g.setFont (Fables::label (9.0f).withKerningFactor (0.18f));
        g.setColour (active ? colour : Fables::inkOff);
        g.drawText (section.title, titleArea, juce::Justification::centredLeft, false);
        const auto textWidth = (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), section.title) + 10.0f;
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.fillRect (titleArea.getX() + textWidth, titleArea.getCentreY(), titleArea.getWidth() - textWidth, 1.0f);
    }

    // Étiquette de chaque rangée de choix (SPEED, PITCH, FADE IN...).
    g.setFont (Fables::label (9.0f));
    g.setColour (active ? Fables::inkMuted : Fables::inkOff);

    for (const auto& choice : choices)
        g.drawText (choice.caption, choice.captionBounds, juce::Justification::centredLeft, true);
}

void ModulePanel::resized()
{
    auto area = getLocalBounds().reduced (padding, 0);
    auto header = area.removeFromTop (headerHeight);
    power.setBounds (header.removeFromLeft (28).withSizeKeepingCentre (28, 28));
    handle.setBounds (header.removeFromRight (handleWidth).reduced (0, 6));
    header.removeFromRight (4);
    lock.setBounds (header.removeFromRight (30).withSizeKeepingCentre (30, 30));

    if (extraView != nullptr)
        extraView->setBounds (area.removeFromTop (extraViewHeight).reduced (0, 4));

    layoutSections (area, true);
}
