#include "EffectStrip.h"

#include "Glyphs.h"

namespace
{
    constexpr int padding = 12;
    constexpr int headerHeight = 34;
    constexpr int macroWidth = 84;
    constexpr int knobSize = 64;                                   // knob Floraison : pétales lisibles dès 60 px
    constexpr int handleWidth = 18;
    constexpr int selectorRowHeight = TubeSelector::preferredHeight + 2;  // une rangée de sélecteurs « tube »
    constexpr int modeButtonWidth = 96;                            // au moins : le mot du mode tient
    constexpr int selectorGap = 12;                                // entre deux sélecteurs d'une même rangée
    constexpr int macroHeight = 84;                                // knob 64 px + nom de la macro
    constexpr int extraGap = 6;                                    // entre deux groupes de modes
    constexpr int captionWidth = 60;                               // retrait des boutons RANDOMIZE / CHAOS
    constexpr float corner = 6.0f;
    constexpr int buttonRowHeight = 30;                            // RANDOMIZE, CHAOS (v14 Scatter)
    constexpr int pillWidth = 92;
    constexpr int gaugeHeight = 8;                                 // jauge des pas (Splinter)
}

EffectStrip::EffectStrip (const ModuleInfo& info, juce::AudioProcessorValueTreeState& apvts, std::function<void (int)> onModeSelected)
    : name (info.name),
      macroName (info.macroName),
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

    if (auto* modeParameter = info.modesOnMainScreen ? apvts.getParameter (info.modeParamId) : nullptr)
    {
        modes = std::make_unique<ModeCycleButton> (*modeParameter, colour);
        modes->onSelect = std::move (onModeSelected);

        // Modèle Amount (v13 P1) : le mode est un profil complet, il remplace les réglages Advanced.
        if (info.amountModel)
            modes->setTooltip ("Changing the mode loads its settings (your Advanced changes are replaced). Amount keeps its value.");
        addAndMakeVisible (*modes);
    }

    for (const auto& mainChoice : info.mainChoices)
    {
        const auto& paramId = mainChoice.paramId;

        if (auto* parameter = apvts.getParameter (paramId))
        {
            ExtraChoice extra;
            extra.chips = std::make_unique<TubeSelector> (*parameter, colour);
            extra.chips->setVisibleChoices (mainChoice.subset);

            for (const auto& control : info.controls)
            {
                if (control.paramId != paramId)
                    continue;

                extra.caption = control.label.toUpperCase();

                extra.toggles.create (control.toggles, apvts, colour, *this);
            }

            addAndMakeVisible (*extra.chips);
            extraChoices.push_back (std::move (extra));
        }
    }

    for (const auto& spec : info.mainButtons)
    {
        auto* parameter = apvts.getParameter (spec.paramId);

        if (parameter == nullptr)
            continue;

        MainButtonEntry entry;
        entry.button = std::make_unique<PillButton> (spec.label, colour);
        entry.button->setTooltip (spec.tooltip);
        auto* button = entry.button.get();

        if (spec.kind == MainButtonKind::toggle)
        {
            entry.attachment = std::make_unique<juce::ParameterAttachment> (*parameter, [button] (float value)
                                                                            { button->setToggleState (value >= 0.5f, juce::dontSendNotification); });
            auto* attachment = entry.attachment.get();
            button->onClick = [button, attachment] { attachment->setValueAsCompleteGesture (button->getToggleState() ? 0.0f : 1.0f); };
            attachment->sendInitialUpdate();
        }
        else if (spec.kind == MainButtonKind::cycle)
        {
            // Cycle : chaque clic passe au choix suivant (le dernier revient au premier) ; le libellé est le choix actif.
            auto* choice = dynamic_cast<juce::AudioParameterChoice*> (parameter);
            entry.attachment = std::make_unique<juce::ParameterAttachment> (*parameter, [button, choice] (float value)
            {
                if (choice != nullptr)
                    button->setButtonText (choice->choices[juce::jlimit (0, choice->choices.size() - 1, juce::roundToInt (value))].toUpperCase());
            });
            auto* attachment = entry.attachment.get();
            button->onClick = [choice, attachment]
            {
                if (choice != nullptr)
                    attachment->setValueAsCompleteGesture ((float) ((choice->getIndex() + 1) % choice->choices.size()));
            };
            button->setTinted (true);
            attachment->sendInitialUpdate();
        }
        else
        {
            // Tirage : une nouvelle valeur au hasard dans toute la plage du paramètre (un seul pas d'undo).
            button->onClick = [parameter]
            {
                const auto& range = parameter->getNormalisableRange();
                const auto value = range.convertFrom0to1 (juce::Random::getSystemRandom().nextFloat());
                parameter->beginChangeGesture();
                parameter->setValueNotifyingHost (parameter->convertTo0to1 (range.snapToLegalValue (value)));
                parameter->endChangeGesture();
            };
        }

        addAndMakeVisible (*button);
        mainButtons.push_back (std::move (entry));
    }

    hasMacro = apvts.getParameter (info.macroParamId) != nullptr;

    if (hasMacro)
    {
        macro.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        macro.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        macro.setLookAndFeel (&lookAndFeel);
        macro.setRepaintsOnMouseActivity (true);
        macro.setDoubleClickReturnValue (true, 50.0);
        macro.setTooltip (macroName);
        macroAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, info.macroParamId, macro);
        addAndMakeVisible (macro);

        macroLabel.setText (macroName.toUpperCase(), juce::dontSendNotification);
        macroLabel.setJustificationType (juce::Justification::centred);
        macroLabel.setFont (Fables::label (10.0f).withKerningFactor (0.1f));
        macroLabel.setColour (juce::Label::textColourId, Fables::inkMuted);
        macroLabel.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (macroLabel);
    }

    if (auto* onParameter = apvts.getParameter (info.onParamId))
    {
        onAttachment = std::make_unique<juce::ParameterAttachment> (*onParameter, [this] (float value) { setActive (value >= 0.5f); });
        onAttachment->sendInitialUpdate();
    }
}

EffectStrip::~EffectStrip()
{
    macro.setLookAndFeel (nullptr);
}

void EffectStrip::setLocked (bool shouldBeLocked)
{
    locked = shouldBeLocked;
    lock.setToggleState (locked, juce::dontSendNotification);
    repaint();
}

void EffectStrip::setIndex (int position)
{
    const auto text = "#" + juce::String (juce::jmax (1, position)).paddedLeft ('0', 3);

    if (text != indexText)
    {
        indexText = text;
        repaint (0, 0, getWidth(), headerHeight);
    }
}

void EffectStrip::tick (float level, float seconds)
{
    const auto lit = active ? level : 0.0f;

    if (lookAndFeel.setLevel (lit) && hasMacro)
        macro.repaint();

    if (power.setLevel (lit) | power.advance (seconds))
        power.repaint();

    auto tickChips = [&] (TubeSelector& chips)
    {
        if (chips.setLevel (lit) | chips.advance (seconds))
            chips.repaint();
    };

    if (modes != nullptr && (modes->setLevel (lit) | modes->advance (seconds)))
        modes->repaint();

    for (auto& extra : extraChoices)
        tickChips (*extra.chips);
}

void EffectStrip::setStepActivity (int steps, int activeStep, int kind)
{
    const auto shownActive = active ? activeStep : -1;

    if (steps == gaugeSteps && shownActive == gaugeActive && kind == gaugeKind)
        return;

    gaugeSteps = steps;
    gaugeActive = shownActive;
    gaugeKind = kind;
    repaint (gaugeArea.expanded (2));
}

void EffectStrip::flash()
{
    glow = 1.0f;
    startTimerHz (30);
    repaint();
}

void EffectStrip::timerCallback()
{
    glow = juce::jmax (0.0f, glow - 1.0f / 45.0f);  // ~1,5 s

    if (glow <= 0.0f)
        stopTimer();

    repaint();
}

void EffectStrip::setActive (bool shouldBeActive)
{
    active = shouldBeActive;
    power.setToggleState (active, juce::dontSendNotification);

    // Éteint : modes et macro figés ; leurs lumières s'éteignent d'elles-mêmes (isEnabled), sans voile gris.
    macro.setEnabled (active);
    macroLabel.setColour (juce::Label::textColourId, active ? Fables::inkMuted : Fables::inkOff);

    if (modes != nullptr)
        modes->setEnabled (active);

    for (auto& extra : extraChoices)
    {
        extra.chips->setEnabled (active);

        extra.toggles.setEnabled (active);
    }

    for (auto& entry : mainButtons)
        entry.button->setEnabled (active);

    repaint();
}

int EffectStrip::getPreferredHeight() const
{
    auto* self = const_cast<EffectStrip*> (this);
    const auto selectorWidth = getWidth() > 0 ? getWidth() - 2 * padding - handleWidth - (hasMacro ? macroWidth : 0) - 2 : 100000;
    auto height = headerHeight + self->layoutSelectors ({ 0, 0, juce::jmax (100, selectorWidth), 100000 }, false) + 4;

    if (! mainButtons.empty())
        height += buttonRowHeight + extraGap + 4 + gaugeHeight + 6;

    return juce::jmax (height, macroHeight);
}

void EffectStrip::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat().reduced (0.5f);

    // Surface : panneau mat, liseré clair en haut (lumière du haut à gauche), contour sombre. Pas de bordure colorée.
    g.setColour (Fables::panel.withAlpha (0.94f));
    g.fillRoundedRectangle (b, corner);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawHorizontalLine ((int) b.getY() + 1, b.getX() + corner, b.getRight() - corner);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (b, corner, 1.0f);

    // Ligne de circuit en haut : deux segments à la couleur de l'effet, un trait gris entre les deux.
    {
        const auto y = b.getY();
        const auto left = b.getX() + 14.0f, right = b.getRight() - 14.0f;
        const auto alpha = active ? 0.7f : 0.2f;
        g.setColour (colour.withAlpha (alpha));
        g.fillRect (left, y, 18.0f, 1.0f);
        g.fillRect (right - 26.0f, y, 26.0f, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.12f * (active ? 1.0f : 0.5f)));
        g.fillRect (left + 24.0f, y, right - 30.0f - (left + 24.0f), 1.0f);
    }

    // Verrouillé : voile orangé discret.
    if (locked)
    {
        g.setColour (Theme::orange.withAlpha (0.06f));
        g.fillRoundedRectangle (b, corner);
        g.setColour (Theme::orange.withAlpha (0.4f));
        g.drawRoundedRectangle (b.reduced (0.5f), corner, 1.0f);
    }

    // Réaffiché par un preset : halo qui s'éteint en 1,5 s.
    if (glow > 0.0f)
    {
        g.setColour (colour.withAlpha (0.18f * glow));
        g.fillRoundedRectangle (b, corner);
    }

    // En-tête : index HUD dans la couleur de l'effet, puis le nom en Archivo Expanded.
    auto header = getLocalBounds().reduced (padding, 0).removeFromTop (headerHeight);
    header.removeFromLeft (34);
    header.removeFromRight ((hasMacro ? macroWidth : 0) + handleWidth + 30);

    g.setFont (Fables::value (10.0f));
    g.setColour (active ? colour : Fables::inkOff);
    const auto indexArea = header.removeFromLeft (40);
    g.drawText (indexText, indexArea, juce::Justification::centredLeft, false);

    g.setFont (Fables::title (13.0f));
    g.setColour (active ? Fables::ink : Fables::inkMuted);
    g.drawText (name.toUpperCase(), header, juce::Justification::centredLeft, true);

    // Jauge des pas : une case par pas (regroupées s'il y en a beaucoup), celle qui joue s'allume. Couleur pleine =
    // tranche déplacée ou répétée, contour = son direct, blanc = glitch, éteinte = silence.
    if (gaugeSteps > 0 && ! gaugeArea.isEmpty())
    {
        const auto cells = juce::jmin (gaugeSteps, 32);
        const auto perCell = (float) gaugeSteps / (float) cells;
        const auto cellWidth = (float) gaugeArea.getWidth() / (float) cells;
        const auto lit = gaugeActive >= 0 ? (int) ((float) gaugeActive / perCell) : -1;

        for (int c = 0; c < cells; ++c)
        {
            const auto cell = juce::Rectangle<float> ((float) gaugeArea.getX() + (float) c * cellWidth, (float) gaugeArea.getY(),
                                                      cellWidth, (float) gaugeArea.getHeight()).reduced (1.0f, 0.0f);

            if (c == lit && gaugeKind != 3)
            {
                const auto glitch = gaugeKind >= 10;
                const auto fill = glitch ? Fables::ink : colour;
                Fables::softGlow (g, cell.getCentre(), cell.getWidth() * 2.0f, cell.getHeight() * 1.6f, fill, 0.35f);
                g.setColour (gaugeKind == 0 ? fill.withAlpha (0.35f) : fill);
                g.fillRoundedRectangle (cell, 1.5f);
            }
            else
            {
                g.setColour (Fables::ledOff);
                g.fillRoundedRectangle (cell, 1.5f);
            }
        }
    }

    // Étiquettes des choix en plus (LOOP, SPEED), à gauche de leurs modes.
    g.setFont (Fables::label (9.0f));
    g.setColour (active ? Fables::inkMuted : Fables::inkOff);

    for (const auto& extra : extraChoices)
        g.drawText (extra.caption, extra.captionBounds, juce::Justification::centredLeft, false);
}

int EffectStrip::layoutSelectors (juce::Rectangle<int> area, bool apply)
{
    if (modes == nullptr && extraChoices.empty())
        return 0;

    const auto top = area.getY();
    const auto captionFont = Fables::label (9.0f);
    auto row = area.removeFromTop (selectorRowHeight);
    int x = row.getX();
    bool rowEmpty = true;

    // Un élément = [étiquette] + tube + [boutons à lettre] ; à la ligne s'il dépasse (sauf seul sur sa rangée).
    auto place = [&] (int width, auto&& apply_)
    {
        if (! rowEmpty && x + width > area.getRight())
        {
            area.removeFromTop (extraGap);
            row = area.removeFromTop (selectorRowHeight);
            x = row.getX();
        }

        if (apply)
            apply_ (juce::Rectangle<int> (x, row.getY(), width, row.getHeight()));

        x += width + selectorGap;
        rowEmpty = false;
    };

    if (modes != nullptr)
        place (juce::jmax (modeButtonWidth, modes->getPreferredWidth()), [this] (juce::Rectangle<int> cell)
               { modes->setBounds (cell.withSizeKeepingCentre (cell.getWidth(), TubeSelector::preferredHeight)); });

    for (auto& extra : extraChoices)
    {
        const auto caption = juce::GlyphArrangement::getStringWidthInt (captionFont, extra.caption) + 8;
        const auto tube = extra.chips->getPreferredWidth();
        const auto letters = 30 * (int) extra.toggles.entries.size();

        place (caption + tube + letters, [&] (juce::Rectangle<int> cell)
        {
            extra.captionBounds = cell.removeFromLeft (caption).withSizeKeepingCentre (caption, 14);
            cell = extra.toggles.layout (cell);
            extra.chips->setBounds (cell.withSizeKeepingCentre (cell.getWidth(), TubeSelector::preferredHeight));
        });
    }

    return area.getY() - top;
}

void EffectStrip::resized()
{
    auto area = getLocalBounds().reduced (padding, 0).withTrimmedRight (-padding + 4);

    handle.setBounds (area.removeFromRight (handleWidth).withHeight (juce::jmin (area.getHeight(), macroHeight)).reduced (0, 8));
    area.removeFromRight (padding - 4);

    if (hasMacro)
    {
        auto macroArea = area.removeFromRight (macroWidth).withHeight (macroHeight).reduced (0, 3);
        macroLabel.setBounds (macroArea.removeFromBottom (14));
        macro.setBounds (macroArea.withSizeKeepingCentre (knobSize, knobSize));
    }

    auto header = area.removeFromTop (headerHeight);
    power.setBounds (header.removeFromLeft (28).withSizeKeepingCentre (28, 28));
    lock.setBounds (header.removeFromRight (30).withSizeKeepingCentre (30, 30));

    // Sous le viseur, aligné à gauche : le mode, puis les choix en plus (LOOP, SPEED...), en sélecteurs « tube ».
    area.removeFromTop (layoutSelectors (area.withTrimmedLeft (2), true));

    if (! mainButtons.empty())
    {
        area.removeFromTop (extraGap);
        auto row = area.removeFromTop (buttonRowHeight);
        row.removeFromLeft (captionWidth);

        for (auto& entry : mainButtons)
        {
            entry.button->setBounds (row.removeFromLeft (pillWidth));
            row.removeFromLeft (8);
        }

        // Jauge des pas : une ligne fine sous les boutons, sur toute la largeur.
        area.removeFromTop (4);
        gaugeArea = area.removeFromTop (gaugeHeight).withTrimmedLeft (captionWidth).withTrimmedRight (8);
    }
}
