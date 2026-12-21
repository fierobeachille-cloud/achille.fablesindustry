#include "TopBar.h"

#include "Glyphs.h"

namespace
{
    juce::Path chevron (bool left)
    {
        juce::Path p;
        p.startNewSubPath (left ? 0.62f : 0.38f, 0.15f);
        p.lineTo (left ? 0.32f : 0.68f, 0.5f);
        p.lineTo (left ? 0.62f : 0.38f, 0.85f);
        return p;
    }

    juce::Path curvedArrow (bool undo)
    {
        juce::Path p;
        p.startNewSubPath (0.85f, 0.85f);
        p.cubicTo (0.85f, 0.4f, 0.55f, 0.3f, 0.18f, 0.38f);
        p.startNewSubPath (0.36f, 0.18f);
        p.lineTo (0.18f, 0.38f);
        p.lineTo (0.38f, 0.56f);

        if (! undo)
            p.applyTransform (juce::AffineTransform::scale (-1.0f, 1.0f).translated (1.0f, 0.0f));

        return p;
    }

    juce::Path floppy()
    {
        juce::Path p;
        p.addRoundedRectangle (0.12f, 0.12f, 0.76f, 0.76f, 0.08f);
        p.addRectangle (0.3f, 0.12f, 0.4f, 0.24f);
        p.addRectangle (0.26f, 0.56f, 0.48f, 0.32f);
        return p;
    }
}

TopBar::TopBar (StateHistory& h, PresetManager& p, juce::AudioProcessorValueTreeState& apvts)
    : history (h),
      presets (p),
      prevButton ("Previous preset", chevron (true)),
      nextButton ("Next preset", chevron (false)),
      saveButton ("Save preset", floppy()),
      undoButton ("Undo", curvedArrow (true)),
      redoButton ("Redo", curvedArrow (false)),
      diceButton ("Randomize", Glyphs::dice(), Fables::chorus),
      bypassButton ("Bypass", Glyphs::power(), Fables::bypass),
      flowerButton ("Hide Fables", Glyphs::eye(), Fables::chorus),
      advancedButton ("Advanced settings", Glyphs::wrench(), Fables::chorus, true)
{
    // Dé : un tirage par clic (pas une bascule), clic droit = type de hasard. Le geste d'undo (un tirage = un pas)
    // est géré par l'éditeur.
    diceButton.setClickingTogglesState (false);
    diceButton.onClick = [this] { if (onRandomize != nullptr) onRandomize(); refresh(); };
    diceButton.onRightClick = [this] { showDiceMenu(); };
    addAndMakeVisible (diceButton);

    // Bypass global : relié au paramètre de bypass déclaré à l'hôte.
    bypassButton.setTooltip ("Bypass: compare with the dry sound (right-click: Output match, same level)");
    bypassButton.onRightClick = [this]
    {
        if (onOptions != nullptr)
            onOptions (bypassButton.getScreenBounds());
    };
    if (auto* bypassParameter = apvts.getParameter ("bypass"))
    {
        bypassAttachment = std::make_unique<juce::ParameterAttachment> (*bypassParameter, [this] (float value)
        {
            bypassButton.setToggleState (value >= 0.5f, juce::dontSendNotification);
        });
        bypassButton.onClick = [this] { bypassAttachment->setValueAsCompleteGesture (bypassButton.getToggleState() ? 1.0f : 0.0f); };
        bypassAttachment->sendInitialUpdate();
    }
    addAndMakeVisible (bypassButton);

    flowerButton.setTooltip ("Hide Fables (no animation, no CPU)");
    flowerButton.onClick = [this] { if (onFlowerHiddenChanged != nullptr) onFlowerHiddenChanged (flowerButton.getToggleState()); };
    addAndMakeVisible (flowerButton);

    bypassButton.setCaption ("BYPASS");
    advancedButton.setCaption ("ADVANCED");
    advancedButton.setTooltip ("Advanced settings: every parameter of every effect");
    advancedButton.onClick = [this] { if (onAdvancedChanged != nullptr) onAdvancedChanged (advancedButton.getToggleState()); };
    addAndMakeVisible (advancedButton);

    prevButton.setTooltip ("Previous preset");
    prevButton.onClick = [this] { stepPreset (-1); };
    addAndMakeVisible (prevButton);

    flipButton.setTooltip ("FLIP presets: effects that transform your melody");
    flipButton.setTinted (true);
    flipButton.onClick = [this] { if (onFlip != nullptr) onFlip(); };
    addAndMakeVisible (flipButton);

    nextButton.setTooltip ("Next preset");
    nextButton.onClick = [this] { stepPreset (1); };
    addAndMakeVisible (nextButton);

    // Presets utilisateur (v12 §7) : enregistre le réglage courant (le résultat du dé aussi).
    saveButton.setTooltip ("Save preset (Update / Save As and more in the preset list)");
    saveButton.onClick = [this] { if (onUserAction != nullptr) onUserAction (UserAction::save); };
    addAndMakeVisible (saveButton);

    undoButton.setTooltip ("Undo");
    undoButton.onClick = [this] { history.undo(); refresh(); };
    addAndMakeVisible (undoButton);

    redoButton.setTooltip ("Redo");
    redoButton.onClick = [this] { history.redo(); refresh(); };
    addAndMakeVisible (redoButton);

    slotA.setTooltip ("Compare A / B");
    slotA.onClick = [this] { history.selectSlot (0); refresh(); };
    addAndMakeVisible (slotA);

    slotB.setTooltip ("Compare A / B");
    slotB.onClick = [this] { history.selectSlot (1); refresh(); };
    addAndMakeVisible (slotB);

    guideButton.setTooltip ("Guide: how Chrysalis and each effect work");
    guideButton.onClick = [this] { if (onGuide != nullptr) onGuide(); };
    addAndMakeVisible (guideButton);

    setMouseCursor (juce::MouseCursor::NormalCursor);
    setOpaque (true);
    refresh();
}

void TopBar::setDiceModes (const juce::StringArray& names, int selected)
{
    diceModeNames = names;
    diceMode = selected;
    updateDiceTooltip();
}

void TopBar::updateDiceTooltip()
{
    diceButton.setTooltip ("Randomize (" + diceModeNames[diceMode] + "). Right-click: type of randomness. Locked effects are never touched.");
}

void TopBar::showDiceMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("RANDOMIZE");

    for (int i = 0; i < diceModeNames.size(); ++i)
        menu.addItem (i + 1, diceModeNames[i], true, i == diceMode);

    menu.setLookAndFeel (menuLookAndFeel);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&diceButton)
                                                   .withParentComponent (getTopLevelComponent()),
                        [safeThis = juce::Component::SafePointer<TopBar> (this)] (int result)
                        {
                            if (safeThis == nullptr || result <= 0)
                                return;

                            safeThis->diceMode = result - 1;
                            safeThis->updateDiceTooltip();

                            if (safeThis->onDiceModeChanged != nullptr)
                                safeThis->onDiceModeChanged (safeThis->diceMode);
                        });
}

void TopBar::setCompact (bool shouldBeCompact)
{
    compact = shouldBeCompact;
    resized();
    repaint();
}

void TopBar::refresh()
{
    undoButton.setEnabled (history.canUndo());
    redoButton.setEnabled (history.canRedo());
    slotA.setToggleState (history.getActiveSlot() == 0, juce::dontSendNotification);
    slotB.setToggleState (history.getActiveSlot() == 1, juce::dontSendNotification);

    // Le nom peut changer sans nous (undo, A/B, projet rechargé), et l'étoile « modifié » aussi.
    const auto modified = presets.isModified();

    if (presets.getCurrentName() != shownPresetName || modified != shownModified)
    {
        shownPresetName = presets.getCurrentName();
        shownModified = modified;
        repaint (capsuleArea);  // nom et étiquette Melody / Bass
    }
}

// Charger un preset = un pas d'undo.
void TopBar::loadPreset (int index)
{
    const auto count = presets.getNumPresets();
    history.beginGesture();
    presets.load ((index % count + count) % count);
    history.endGesture();
    refresh();
}

int TopBar::currentUserIndex() const
{
    if (userPresets == nullptr || ! presets.isUserPreset())
        return -1;

    const auto& entries = userPresets->getEntries();

    for (size_t i = 0; i < entries.size(); ++i)
        if (entries[i].name == presets.getCurrentName())
            return (int) i;

    return -1;
}

// Flèches : dans les presets utilisateur si l'un d'eux est chargé, sinon dans ceux d'usine.
void TopBar::stepPreset (int delta)
{
    if (const auto user = currentUserIndex(); user >= 0 && onUserPresetChosen != nullptr)
    {
        const auto count = (int) userPresets->getEntries().size();
        onUserPresetChosen (((user + delta) % count + count) % count);
        refresh();
        return;
    }

    // v15 : les presets FLIP d'abord, puis le reste (l'ordre du navigateur).
    loadPreset (presets.browseStep (presets.getCurrentIndex(), delta));
}

void TopBar::showPresetMenu()
{
    juce::PopupMenu menu;
    const auto current = presets.getCurrentIndex();

    // Presets utilisateur en tête (favoris d'abord, étoile), puis la gestion dans un sous-menu.
    if (userPresets != nullptr)
    {
        userPresets->scan();
        const auto& entries = userPresets->getEntries();
        const auto currentUser = currentUserIndex();
        menu.addSectionHeader ("USER");

        if (entries.empty())
            menu.addItem (userActionItemBase + (int) UserAction::save, "Save the current sound...");

        for (size_t i = 0; i < entries.size(); ++i)
            menu.addItem (userPresetItemBase + (int) i,
                          (entries[i].favorite ? juce::String (juce::CharPointer_UTF8 ("\xe2\x98\x85 ")) : juce::String())
                              + entries[i].name + "  (" + entries[i].category + ")",
                          true, (int) i == currentUser);

        menu.addSubMenu ("Manage user presets", buildManageMenu());
        menu.addSeparator();
    }

    // v15 : FLIP en tête, puis Init, puis les presets rangés par étiquette.
    menu.addSectionHeader ("FLIP");

    for (int i = 0; i < presets.getNumPresets(); ++i)
        if (presets.isFlip (i))
            menu.addItem (i + 1, presets.getName (i), true, i == current);

    menu.addSeparator();

    for (int i = 0; i < presets.getNumPresets(); ++i)
        if (presets.getTag (i).isEmpty() && ! presets.isFlip (i))
            menu.addItem (i + 1, presets.getName (i), true, i == current);

    for (auto tag : { "Melody", "Bass" })
    {
        menu.addSectionHeader (juce::String (tag).toUpperCase());

        for (int i = 0; i < presets.getNumPresets(); ++i)
            if (presets.getTag (i) == tag && ! presets.isFlip (i))
                menu.addItem (i + 1, presets.getName (i), true, i == current);
    }

    // Option d'affichage : Fables figée (CPU minimal).
    menu.addSeparator();
    menu.addItem (stillFablesItemId, "Still Fables (low CPU)", true, fablesStill);
    menu.addItem (optionsItemId, "Options...", onOptions != nullptr);

    // Le menu est dessiné DANS la fenêtre du plugin (pas dans une fenêtre système à part) : dans FL Studio,
    // une fenêtre de menu séparée peut garder l'activation après sa fermeture, et le clic suivant sur le
    // plugin ne fait alors que réactiver sa fenêtre.
    menu.setLookAndFeel (menuLookAndFeel);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (presetBox))
                                                   .withParentComponent (Diagnostics::legacy ("menu") ? nullptr : getTopLevelComponent())
                                                   .withMinimumWidth (presetBox.getWidth()),
                        [safeThis = juce::Component::SafePointer<TopBar> (this)] (int result)
                        {
                            if (safeThis != nullptr)
                                safeThis->handlePresetMenuResult (result);
                        });
}

juce::PopupMenu TopBar::buildManageMenu()
{
    juce::PopupMenu manage;
    const auto currentUser = currentUserIndex();
    const auto isUser = currentUser >= 0;
    const auto& entries = userPresets->getEntries();
    auto add = [&] (UserAction action, const juce::String& text, bool enabled)
    {
        manage.addItem (userActionItemBase + (int) action, text, enabled);
    };

    add (UserAction::saveAs, "Save As...", true);
    add (UserAction::update, isUser ? "Update \"" + presets.getCurrentName() + "\"" : juce::String ("Update"), isUser);
    add (UserAction::rename, "Rename...", isUser);
    add (UserAction::duplicate, "Duplicate", isUser);
    add (UserAction::favorite, isUser && entries[(size_t) currentUser].favorite ? "Remove from favorites" : "Add to favorites", isUser);
    add (UserAction::remove, "Delete...", isUser);
    add (UserAction::undoDelete, "Undo delete", true);
    manage.addSeparator();
    add (UserAction::exportAll, "Export library...", ! entries.empty());
    add (UserAction::import, "Import presets...", true);
    add (UserAction::openFolder, "Open presets folder", true);
    return manage;
}

void TopBar::showManageMenu (juce::Rectangle<int> screenArea)
{
    if (userPresets == nullptr)
        return;

    userPresets->scan();
    auto menu = buildManageMenu();
    menu.setLookAndFeel (menuLookAndFeel);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (screenArea)
                                                   .withParentComponent (getTopLevelComponent()),
                        [safeThis = juce::Component::SafePointer<TopBar> (this)] (int result)
                        {
                            if (safeThis != nullptr)
                                safeThis->handlePresetMenuResult (result);
                        });
}

void TopBar::handlePresetMenuResult (int result)
{
    if (result <= 0)
        return;

    if (result == optionsItemId)
    {
        if (onOptions != nullptr)
            onOptions (localAreaToGlobal (presetBox));

        return;
    }

    if (result == stillFablesItemId)
    {
        fablesStill = ! fablesStill;

        if (onFablesStillChanged != nullptr)
            onFablesStillChanged (fablesStill);

        return;
    }

    if (result >= userActionItemBase)
    {
        if (onUserAction != nullptr)
            onUserAction ((UserAction) (result - userActionItemBase));

        return;
    }

    if (result >= userPresetItemBase)
    {
        if (onUserPresetChosen != nullptr)
            onUserPresetChosen (result - userPresetItemBase);

        refresh();
        return;
    }

    loadPreset (result - 1);
}

void TopBar::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    // L'événement peut venir d'un enfant (flèches de la capsule) : position ramenée dans la barre.
    if (! presetBox.contains (e.getEventRelativeTo (this).getPosition()))
    {
        juce::Component::mouseWheelMove (e, wheel);
        return;
    }

    // Un cran = un preset ; les pavés tactiles envoient de petits pas : on les cumule. Molette vers le bas = suivant.
    wheelAccumulator += wheel.isReversed ? -wheel.deltaY : wheel.deltaY;

    if (std::abs (wheelAccumulator) >= 0.05f)
    {
        stepPreset (wheelAccumulator < 0.0f ? 1 : -1);
        wheelAccumulator = 0.0f;
    }
}

// Clic sur le nom : le navigateur (recherche, filtres) ; clic droit : l'ancienne liste rapide.
void TopBar::mouseUp (const juce::MouseEvent& e)
{
    if (! presetBox.contains (e.getPosition()))
        return;

    if (onBrowse != nullptr && ! e.mods.isPopupMenu())
        onBrowse();
    else
        showPresetMenu();
}

void TopBar::paint (juce::Graphics& g)
{
    ++paintCount;

    // Fond Fables : presque noir et grille de points discrète (pré-calculée par taille dans resized()).
    g.fillAll (Fables::ground);
    g.setColour (juce::Colours::white.withAlpha (0.045f));
    g.fillRectList (groundDots);
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());

    // Logo : petite fleur filaire + nom (pas en mode compact : la place va au preset).
    if (logoArea.isEmpty())
        return paintPresetBox (g);

    auto logo = logoArea.toFloat();
    const auto glyphCentre = logo.removeFromLeft (30.0f).getCentre();

    for (int i = 0; i < 6; ++i)
    {
        juce::Path petal;
        petal.addEllipse (-2.6f, -10.0f, 5.2f, 10.0f);
        petal.applyTransform (juce::AffineTransform::rotation ((float) i * juce::MathConstants<float>::twoPi / 6.0f)
                                  .translated (glyphCentre));
        g.setColour ((i % 2 == 0 ? Fables::chorus : Fables::phaser).withAlpha (0.85f));
        g.strokePath (petal, juce::PathStrokeType (1.0f));
    }

    g.setColour (Fables::distortion);
    g.fillEllipse (juce::Rectangle<float> (3.0f, 3.0f).withCentre (glyphCentre));

    // Nom, et numéro de version dessous : on sait toujours quelle version le DAW a chargée.
    auto nameArea = logo.withTrimmedLeft (6.0f);
    auto versionArea = nameArea.removeFromBottom (12.0f);

    // Logo CRYSALYS (PNG) à la place du texte : mot net, léger halo de lumière autour.
    const auto glyphHeight = juce::jmin (nameArea.getHeight() - 4.0f, 17.0f);
    const auto glyph = juce::Rectangle<float> (nameArea.getX(), nameArea.getBottom() - glyphHeight,
                                               LogoMark::glyphWidthFor (glyphHeight), glyphHeight);
    logoMark.draw (g, glyph, 0.5f);

    g.setColour (Fables::inkMuted);  // Q5 : contraste 6:1 (avant 3:1)
    g.setFont (Theme::font (9.0f));
    g.drawText ("v" CHRYSALIS_VERSION " // JUCE " + juce::String (JUCE_MAJOR_VERSION) + "." + juce::String (JUCE_MINOR_VERSION)
                    + "." + juce::String (JUCE_BUILDNUMBER),
                versionArea, juce::Justification::centredLeft);

    paintPresetBox (g);
}

void TopBar::paintPresetBox (juce::Graphics& g)
{
    // Capsule de verre dépoli autour des flèches et du nom du preset.
    Fables::drawGlassCapsule (g, capsuleArea.toFloat());

    // Étiquette Melody / Bass, à droite dans la capsule, seulement si le nom tient encore en entier (13 px) à côté.
    auto nameArea = presetBox.toFloat().reduced (8.0f, 4.0f);
    const auto name = shownPresetName.toUpperCase() + (shownModified ? " *" : "");  // « * » = modifié depuis le chargement
    auto tag = presets.getCurrentIndex() >= 0 ? (presets.isFlip (presets.getCurrentIndex()) ? juce::String ("FLIP")
                                                                                              : presets.getTag (presets.getCurrentIndex()).toUpperCase())
                                              : juce::String();

    if (const auto user = currentUserIndex(); user >= 0)
        tag = userPresets->getEntries()[(size_t) user].category.toUpperCase();
    constexpr float tagWidth = 56.0f;

    if (tag.isNotEmpty()
        && juce::GlyphArrangement::getStringWidth (juce::Font (Fables::title (13.0f)), name) <= nameArea.getWidth() - 2.0f * tagWidth)
    {
        g.setFont (Fables::label (9.0f).withKerningFactor (0.12f));
        g.setColour (Fables::inkMuted);
        g.drawText (tag, nameArea.removeFromRight (tagWidth), juce::Justification::centredRight, false);
        nameArea.removeFromLeft (tagWidth);  // le nom reste centré dans la capsule
    }

    // Nom du preset en 15 px, avec la frange rouge / bleue de Fables ; un nom très long descend jusqu'à 11 px.
    auto size = 15.0f;
    juce::Font font (Fables::title (size));

    while (size > 11.0f && juce::GlyphArrangement::getStringWidth (font, name) > nameArea.getWidth())
        font = juce::Font (Fables::title (--size));

    g.setFont (font);
    Fables::drawFringeText (g, name, nameArea, juce::Justification::centred, Fables::ink, 0.2f);
}

void TopBar::updateGroundDots()
{
    // Même grille que le fond de l'éditeur (pas de 7 px), en petits carrés : bon marché à repeindre au survol.
    groundDots.clear();

    for (auto y = 3.5f; y < (float) getHeight(); y += 7.0f)
        for (auto x = 3.5f; x < (float) getWidth(); x += 7.0f)
            groundDots.addWithoutMerging ({ x - 0.8f, y - 0.8f, 1.6f, 1.6f });
}

void TopBar::resized()
{
    if (compact)
    {
        // Deux rangées : le preset (nom, flèches, dé, save), puis bypass, Fables, réglages, undo / redo, A / B.
        auto area = getLocalBounds().reduced (10, 4);
        logoArea = {};

        auto presetRow = area.removeFromTop (area.getHeight() / 2);
        guideButton.setBounds (presetRow.removeFromLeft (34));
        flipButton.setBounds (presetRow.removeFromLeft (46).reduced (2, 6));
        saveButton.setBounds (presetRow.removeFromRight (34));
        diceButton.setBounds (presetRow.removeFromRight (38));
        presetRow.removeFromRight (4);
        capsuleArea = presetRow.reduced (2, 5);
        prevButton.setBounds (presetRow.removeFromLeft (32).reduced (2, 4));
        nextButton.setBounds (presetRow.removeFromRight (32).reduced (2, 4));
        presetBox = presetRow.reduced (0, 4);

        auto buttonsRow = area;
        slotB.setBounds (buttonsRow.removeFromRight (34));
        slotA.setBounds (buttonsRow.removeFromRight (34));
        buttonsRow.removeFromRight (6);
        redoButton.setBounds (buttonsRow.removeFromRight (34));
        undoButton.setBounds (buttonsRow.removeFromRight (34));
        buttonsRow.removeFromRight (6);
        bypassButton.setBounds (buttonsRow.removeFromLeft (110));
        flowerButton.setBounds (buttonsRow.removeFromLeft (40));
        advancedButton.setBounds (buttonsRow);
        updateGroundDots();
        return;
    }

    auto area = getLocalBounds().reduced (14, 6);
    logoArea = area.removeFromLeft (170);

    // « ? » entre le logo et le nom du preset (pris sur la place du logo : le nom du preset garde la sienne).
    guideButton.setBounds (area.removeFromLeft (36));

    auto right = area.removeFromRight (448);  // A, B, undo, redo, clé, Fables, bypass et les écarts
    slotB.setBounds (right.removeFromRight (40));
    slotA.setBounds (right.removeFromRight (40));
    right.removeFromRight (8);
    redoButton.setBounds (right.removeFromRight (40));
    undoButton.setBounds (right.removeFromRight (40));
    right.removeFromRight (8);
    advancedButton.setBounds (right.removeFromRight (124));
    flowerButton.setBounds (right.removeFromRight (44));
    bypassButton.setBounds (right.removeFromRight (104));

    // Capsule du preset (flèches + nom), puis le dé et le save en bulles.
    auto centre = area.withSizeKeepingCentre (juce::jmin (440, area.getWidth()), area.getHeight());
    flipButton.setBounds (centre.removeFromLeft (48).reduced (2, 9));
    saveButton.setBounds (centre.removeFromRight (40));
    diceButton.setBounds (centre.removeFromRight (40));
    centre.removeFromRight (4);
    capsuleArea = centre.reduced (2, 5);
    prevButton.setBounds (centre.removeFromLeft (34).reduced (4, 6));
    nextButton.setBounds (centre.removeFromRight (34).reduced (4, 6));
    presetBox = centre.reduced (0, 4);
    updateGroundDots();
}
