#include "PluginEditor.h"
#include "dsp/modules/Scatter.h"
#include "ui/fables/FablesTheme.h"

namespace
{
    constexpr int rackWidth = 420;
    constexpr int rackHeaderHeight = 30;
    constexpr int panelGap = 10;
    constexpr int stripGap = 6;
    constexpr int globalKnobSize = 70;      // v12 §2.3 : environ 60 % des 116 px d'avant
    constexpr int globalKnobsHeight = 100;  // knobs Floraison de 70 px + étiquette HUD (avant : 150)

    const juce::Identifier flowerHiddenKey { "flowerHidden" };
    const juce::Identifier fablesStillKey { "fablesStill" };
    const juce::Identifier diceModeKey { "diceMode" };
    const juce::Identifier waveformsKey { "ledWaveforms" };
    const juce::Identifier uiScaleKey { "uiScale" };
    const juce::Identifier waveOutputOnlyKey { "ledWaveformsOutputOnly" }, waveDifferenceKey { "ledWaveformsDifference" };
    constexpr int windowSizeItemBase = 1000;  // menu Options > Window size : 1000 + pourcentage

    juce::PropertiesFile::Options preferenceOptions()
    {
        juce::PropertiesFile::Options options;
        options.applicationName = "ChrysalisPreferences";
        options.folderName = "Chrysalis";
        options.filenameSuffix = ".xml";
        options.osxLibrarySubFolder = "Application Support";
        return options;
    }

    juce::StringArray diceModeNames()
    {
        return { ChrysalisProcessor::diceModeName (ChrysalisProcessor::DiceMode::activeOnly),
                 ChrysalisProcessor::diceModeName (ChrysalisProcessor::DiceMode::allFx) };
    }
}

ChrysalisEditor::ChrysalisEditor (ChrysalisProcessor& p)
    : AudioProcessorEditor (p),
      chrysalis (p),
      preferences (preferencesFileOverride() == juce::File()
                       ? std::make_unique<juce::PropertiesFile> (preferenceOptions())
                       : std::make_unique<juce::PropertiesFile> (preferencesFileOverride(), preferenceOptions())),
      topBar (p.getHistory(), p.getPresets(), p.apvts),
      flower (p),
      outputAttachment (p.apvts, ParamIDs::outputGain, outputKnob),
      amountAttachment (p.apvts, ParamIDs::amount, amountKnob)
{
    // Menus, info-bulles, tout ce que JUCE dessine lui-même : police embarquée, jamais la police système.
    juce::LookAndFeel::getDefaultLookAndFeel().setDefaultSansSerifTypeface (Fonts::typeface (Fonts::Role::label));

    setOpaque (true);
    addAndMakeVisible (content);
    uiScale = juce::jlimit (minScale, maxScale, (float) preferences->getDoubleValue (uiScaleKey.toString(), 1.0));

    // Tuile de grain de l'interface Fables créée ici, jamais pendant un paint() (piège Direct2D, brief v10).
    Fables::grainTile();
    content.addAndMakeVisible (topBar);
    content.addAndMakeVisible (flower);
    content.addChildComponent (waveforms);

    effectsButton.setTooltip ("Show, hide or add effects");
    effectsButton.onClick = [this] { showEffectsMenu (true); };
    content.addAndMakeVisible (effectsButton);

    outputKnob.setLookAndFeel (&outputLookAndFeel);
    amountKnob.setLookAndFeel (&amountLookAndFeel);
    content.addAndMakeVisible (ground, 0);
    topBar.setMenuLookAndFeel (&menuLookAndFeel);
    setupGlobalKnob (outputKnob, outputCaption, "OUTPUT", Fables::neutral);
    setupGlobalKnob (amountKnob, amountCaption, "DRY / WET", Fables::neutral);
    outputKnob.setDoubleClickReturnValue (true, 0.0);
    amountKnob.setDoubleClickReturnValue (true, 100.0);
    amountKnob.setTooltip ("Dry / Wet: blend of your sound and the whole effect chain");
    outputKnob.setTooltip ("Output level");

    const auto& modules = p.getRack().getModules();
    levelFollowers.resize (modules.size());
    moduleLevels.assign (modules.size(), 0.0f);

    for (int i = 0; i < (int) modules.size(); ++i)
    {
        const auto& info = modules[(size_t) i]->getInfo();

        strips.push_back (std::make_unique<EffectStrip> (info, p.apvts, [this, i] (int mode) { chrysalis.selectMode (i, mode); }));
        panels.push_back (std::make_unique<ModulePanel> (info, p.apvts, [this, i] (int mode) { chrysalis.selectMode (i, mode); }));
        columns.push_back (std::make_unique<AdvancedColumns::Column> (*panels.back()));
        columns.back()->panelHeight = [this, i] { return panels[(size_t) i]->getPreferredHeight(); };

        auto& strip = *strips.back();
        auto& panel = *panels.back();
        strip.onLockChanged = [this, i] (bool locked) { chrysalis.setModuleLocked (i, locked); };
        panel.onLockChanged = [this, i] (bool locked) { chrysalis.setModuleLocked (i, locked); };

        strip.getHandle().onDragStart = [this, i] (const juce::MouseEvent& e) { stripList.startDrag (i, e); };
        strip.getHandle().onDrag = [this] (const juce::MouseEvent& e) { stripList.dragTo (e); };
        strip.getHandle().onDragEnd = [this] (const juce::MouseEvent&) { stripList.endDrag(); };
        panel.getHandle().onDragStart = [this, i] (const juce::MouseEvent& e) { panelList.startDrag (i, e); };
        panel.getHandle().onDrag = [this] (const juce::MouseEvent& e) { panelList.dragTo (e); };
        panel.getHandle().onDragEnd = [this] (const juce::MouseEvent&) { panelList.endDrag(); };

        // Halftime : vue propre dans ses réglages avancés (boucle, bouton d'activation, curseur Band).
        if (auto* halftime = dynamic_cast<Halftime*> (modules[(size_t) i].get()))
        {
            halftimeView = std::make_unique<HalftimeView> (*halftime, p.apvts, info.colour);
            panel.setExtraView (halftimeView.get(), 110);
            halftimeBand = std::make_unique<HalftimeBandSlider> (p.apvts, info.colour);
            panel.addGroupView ("Sound", halftimeBand.get(), 44);
        }

        // Mutation : pas de bande dans la colonne, un panneau à part sous la fleur.
        if (auto* mutation = dynamic_cast<const Mutation*> (modules[(size_t) i].get()))
        {
            mutationDock = std::make_unique<MutationDock> (*mutation, p.apvts);
            mutationIndex = i;
            content.addAndMakeVisible (*mutationDock);
        }
    }

    // Colonne des effets : deux listes réordonnables dans des zones qui défilent.
    stripList.gap = stripGap;
    stripList.heightOf = [this] (int module) { return strips[(size_t) module]->getPreferredHeight(); };
    stripList.onReorder = [this] (const std::vector<int>& order) { reorder (order); };
    panelList.gap = panelGap;
    panelList.horizontal = true;
    panelList.heightOf = [this] (int) { return advancedColumnWidth; };
    panelList.onReorder = [this] (const std::vector<int>& order) { reorder (order); };

    stripViewport.setScrollBarsShown (true, false);
    stripViewport.setScrollBarThickness (6);
    stripViewport.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, Theme::grid.brighter (0.5f));
    rackViewport.onScroll = [this] { updateEdgeFades(); };

    stripViewport.setViewedComponent (&stripList, false);
    rackViewport.setViewedComponent (&panelList, false);
    content.addAndMakeVisible (stripViewport);
    content.addChildComponent (rackViewport);
    content.addChildComponent (leftFade);
    content.addChildComponent (rightFade);

    topBar.onAdvancedChanged = [this] (bool shouldShowAdvanced) { setAdvanced (shouldShowAdvanced); };
    topBar.onGuide = [this] { showGuide (true); };
    topBar.onFlowerHiddenChanged = [this] (bool hidden) { setFlowerHidden (hidden); };

    // Dé : un tirage = un pas d'undo (le clic est déjà dans un geste de l'éditeur). Type choisi au clic droit.
    // Type mémorisé par instance (v12 §1.1) ; une instance d'avant v12 reprend l'ancienne préférence, convertie.
    if (! chrysalis.hasDiceMode())
        chrysalis.setDiceMode (ChrysalisProcessor::diceModeFromLegacy (preferences->getIntValue (diceModeKey.toString(), 0)));

    topBar.setDiceModes (diceModeNames(), (int) chrysalis.getDiceMode());
    topBar.onDiceModeChanged = [this] (int mode) { chrysalis.setDiceMode ((ChrysalisProcessor::DiceMode) juce::jlimit (0, 1, mode)); };
    // Presets utilisateur : bibliothèque relue à l'ouverture ; copie de sécurité une fois par nouvelle version.
    {
        auto& library = chrysalis.getUserPresets();
        static bool backedUp = false;

        if (! std::exchange (backedUp, true))
            library.backupIfNewVersion (CHRYSALIS_VERSION);

        library.scan();
        topBar.setUserPresets (&library);
        topBar.onUserPresetChosen = [this] (int index)
        {
            const auto& entries = chrysalis.getUserPresets().getEntries();

            if (! juce::isPositiveAndBelow (index, (int) entries.size()))
                return;

            chrysalis.getHistory().beginGesture();
            chrysalis.loadUserPreset (entries[(size_t) index]);
            chrysalis.getHistory().endGesture();
            refreshRack();
        };
        topBar.onUserAction = [this] (TopBar::UserAction action) { runUserAction (action); };
    }

    content.addChildComponent (presetBrowser);
    content.addChildComponent (presetDialog);
    presetDialog.onClosed = [this] { refreshPresetBrowser(); };
    topBar.onBrowse = [this] { openPresetBrowser(); };
    topBar.onFlip = [this] { openPresetBrowser(); };  // le navigateur s'ouvre toujours sur FLIP (v15)

    presetBrowser.onChosen = [this] (const PresetBrowser::Item& item)
    {
        topBar.handlePresetMenuResult (item.user ? TopBar::userPresetItemBase + item.index : item.index + 1);
    };
    presetBrowser.onFavoriteToggled = [this] (const PresetBrowser::Item& item)
    {
        auto& library = chrysalis.getUserPresets();

        if (juce::isPositiveAndBelow (item.index, (int) library.getEntries().size()))
            library.setFavorite (library.getEntries()[(size_t) item.index], ! item.favorite);

        refreshPresetBrowser();
    };
    presetBrowser.onSave = [this] { showSaveForm (false); };
    presetBrowser.onManage = [this] (juce::Rectangle<int> screenArea) { topBar.showManageMenu (screenArea); };
    presetBrowser.onOptions = [this] (juce::Rectangle<int> screenArea) { showOptionsMenu (screenArea); };
    topBar.onOptions = [this] (juce::Rectangle<int> screenArea) { showOptionsMenu (screenArea); };

    topBar.onRandomize = [this]
    {
        chrysalis.randomize (chrysalis.getDiceMode());
        refreshRack();
        stripViewport.setViewPosition (0, 0);  // la colonne montre la nouvelle chaîne depuis le haut
    };

    // Un preset qui rallume un effet masqué le réaffiche : sa bande s'illumine un instant.
    chrysalis.getPresets().onModulesRevealed = [this] (const juce::StringArray& ids)
    {
        for (const auto& id : ids)
            if (const auto index = chrysalis.getRack().indexOf (id); index >= 0)
                strips[(size_t) index]->flash();
    };

    addMouseListener (this, true);

    const auto still = preferences->getBoolValue (fablesStillKey.toString(), false);
    topBar.setFablesStill (still);
    flower.setStill (still);
    topBar.onFablesStillChanged = [this] (bool isStill)
    {
        flower.setStill (isStill);
        preferences->setValue (fablesStillKey.toString(), isStill);
        preferences->saveIfNeeded();
    };
    presetBrowser.onStillChanged = [this] (bool isStill)
    {
        topBar.setFablesStill (isStill);
        topBar.onFablesStillChanged (isStill);
    };

    waveforms.setVisible (preferences->getBoolValue (waveformsKey.toString(), false));
    waveforms.setView (preferences->getBoolValue (waveOutputOnlyKey.toString(), false),
                       preferences->getBoolValue (waveDifferenceKey.toString(), false));
    waveforms.onViewChanged = [this] (bool outputOnly, bool difference)
    {
        preferences->setValue (waveOutputOnlyKey.toString(), outputOnly);
        preferences->setValue (waveDifferenceKey.toString(), difference);
        preferences->saveIfNeeded();
    };

    const auto hidden = preferences->getBoolValue (flowerHiddenKey.toString(), false);
    topBar.setFlowerHidden (hidden);
    setFlowerHidden (hidden, false);
    refreshRack();

    // Un clic dans le plugin ne prend jamais le clavier à l'hôte : dans FL Studio, la barre d'espace et les
    // raccourcis doivent continuer à marcher pendant qu'on règle le plugin.
    if (! Diagnostics::legacy ("focus"))
        releaseKeyboardFocus (*this);

    frameWatchdog.startTimerHz (4);

    if (chrysalis.diagnostics.isActive())
    {
        chrysalis.diagnostics.event ("éditeur ouvert");
        chrysalis.diagnostics.editorState = [this]
        {
            auto* peer = getPeer();
            return juce::String ("éditeur ") + (isShowing() ? "visible" : "caché")
                 + ", fenêtre " + (peer != nullptr && peer->isFocused() ? "active" : "inactive")
                 + ", clavier " + (hasKeyboardFocus (true) ? "oui" : "non")
                 + ", FL au premier plan " + (juce::Process::isForegroundProcess() ? "oui" : "non")
                 + " | dessins barre " + juce::String (topBar.paintCount);
        };
    }
}

void ChrysalisEditor::releaseKeyboardFocus (juce::Component& component)
{
    component.setWantsKeyboardFocus (false);
    component.setMouseClickGrabsKeyboardFocus (false);

    for (auto* child : component.getChildren())
        releaseKeyboardFocus (*child);
}

ChrysalisEditor::~ChrysalisEditor()
{
    chrysalis.getPresets().onModulesRevealed = nullptr;

    if (chrysalis.diagnostics.isActive())
    {
        chrysalis.diagnostics.editorState = nullptr;
        chrysalis.diagnostics.event ("éditeur fermé");
    }

    removeMouseListener (this);
    preferences->saveIfNeeded();  // taille de fenêtre changée au coin de redimensionnement

    // Un menu encore ouvert (presets, dé, EFFECTS) utilise menuLookAndFeel : on le ferme avant de détruire l'éditeur.
    juce::PopupMenu::dismissAllActiveMenus();

    for (auto* knob : { &outputKnob, &amountKnob })
        knob->setLookAndFeel (nullptr);
}

void ChrysalisEditor::setupGlobalKnob (juce::Slider& knob, HudCaption& caption, const juce::String& text, juce::Colour accent)
{
    knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    enableFineDrag (knob);  // Ctrl + glisser = réglage fin (Q6)
    knob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    knob.setRepaintsOnMouseActivity (true);
    content.addAndMakeVisible (knob);

    // Étiquette HUD : nom + valeur sur 3 chiffres dans la couleur du knob (070), sans unité technique.
    caption.setName (text);
    caption.setAccent (accent);
    knob.onValueChange = [&knob, &caption] { caption.setValue ((float) knob.valueToProportionOfLength (knob.getValue())); };
    knob.onValueChange();
    content.addAndMakeVisible (caption);
}

juce::String ChrysalisEditor::rackSignature() const
{
    const auto& state = chrysalis.apvts.state;
    return state.getProperty (StateIDs::chain).toString() + "|" + state.getProperty (StateIDs::visible).toString()
         + "|" + state.getProperty (StateIDs::locked).toString();
}

void ChrysalisEditor::onVBlankFrame (double now)
{
    lastVBlankWallClock = juce::Time::getMillisecondCounterHiRes() * 0.001;

    if (std::exchange (frameFallback, false))
        frameWatchdog.startTimerHz (4);

    onFrame (now);
}

void ChrysalisEditor::checkFrameClock()
{
    if (! isShowing())
        return;

    const auto now = juce::Time::getMillisecondCounterHiRes() * 0.001;

    if (lastVBlankWallClock <= 0.0)
        lastVBlankWallClock = now;

    if (now - lastVBlankWallClock < 0.5)
        return;

    auto* peer = getPeer();

    if (! frameFallback)
    {
        frameFallback = true;
        frameWatchdog.startTimerHz (30);

        // Direct2D ne dessine qu'au signal de l'écran ; le rendu logiciel (moteur 0) peut être forcé.
        if (peer != nullptr && peer->getCurrentRenderingEngine() != 0)
            peer->setCurrentRenderingEngine (0);

        if (chrysalis.diagnostics.isActive())
            chrysalis.diagnostics.event ("signal d'écran perdu : rendu de secours");
    }

    onFrame (now);

    if (peer != nullptr)
        peer->performAnyPendingRepaintsNow();
}

void ChrysalisEditor::onFrame (double now)
{
    // À chaque image : niveau de chaque effet (lu une seule fois par module et par image, la lecture remet à zéro),
    // qui fait respirer les lumières des bandes et des knobs (brief v10).
    const auto seconds = (float) juce::jlimit (0.0, 0.1, lastFrameTime > 0.0 ? now - lastFrameTime : 0.016);
    lastFrameTime = now;
    const auto& modules = chrysalis.getRack().getModules();

    // Lumières des bandes à 30 Hz (brief v10 §3 : le coût de dessin des knobs ; la fleur reste à 60).
    lightsSeconds += seconds;
    const bool lightsFrame = lightsSeconds >= 1.0f / 30.0f - 0.002f;

    float loudest = 0.0f;

    for (size_t i = 0; i < modules.size() && i < levelFollowers.size(); ++i)
    {
        moduleLevels[i] = levelFollowers[i].push (modules[i]->takeOutputPeak(), seconds);
        loudest = juce::jmax (loudest, moduleLevels[i]);

        // Bandes (écran principal) ou panneaux (réglages avancés) : lumières et animations, seulement ce qui change.
        if (lightsFrame && ! advanced && strips[i]->isShowing())
        {
            strips[i]->tick (moduleLevels[i], lightsSeconds);

            // Modules à pas (Splinter, Mutation) : la jauge des pas.
            if (auto* stepped = dynamic_cast<const StepActivitySource*> (modules[i].get()))
                strips[i]->setStepActivity (stepped->getStepCount(), stepped->getActiveStep(), stepped->getActiveKind());
        }

        if (lightsFrame && advanced && panels[i]->isShowing())
            panels[i]->tick (moduleLevels[i], lightsSeconds);
    }

    if (lightsFrame)
    {
        lightsSeconds = 0.0f;

        if (waveforms.isShowing())
            waveforms.tick();

        if (mutationDock != nullptr && mutationDock->isShowing() && juce::isPositiveAndBelow (mutationIndex, (int) moduleLevels.size()))
            mutationDock->tick (moduleLevels[(size_t) mutationIndex], 1.0f / 30.0f);

        if (amountLookAndFeel.setLevel (loudest))
            amountKnob.repaint();

        if (outputLookAndFeel.setLevel (loudest))
            outputKnob.repaint();
    }

    // Le reste à 10 Hz : barre du haut, colonne des effets.
    if (now - lastSlowTick < 0.1)
        return;

    lastSlowTick = now;
    topBar.refresh();

    // Ordre, effets affichés ou cadenas changés (glisser-déposer, dé, preset, undo, A/B, projet rechargé).
    if (rackSignature() != shownRackSignature)
        refreshRack();
}

void ChrysalisEditor::refreshRack()
{
    shownRackSignature = rackSignature();

    const auto order = chrysalis.getRack().getOrder();
    const auto visible = chrysalis.getVisibleModules();
    const auto locked = chrysalis.getLockedModules();

    std::vector<ReorderList::Row> stripRows, panelRows;
    int position = 0;

    for (auto index : order)
    {
        const auto i = (size_t) index;
        strips[i]->setLocked (locked[i]);
        panels[i]->setLocked (locked[i]);

        if (! visible[i])
            continue;

        // Effet vedette (Mutation) : pas de bande dans la colonne (son panneau est sous la fleur) ; colonne Advanced gardée.
        if (! chrysalis.getRack().getModules()[i]->getInfo().featured)
        {
            strips[i]->setIndex (position + 1);  // index #001 : place parmi les effets affichés
            stripRows.push_back ({ strips[i].get(), index });
        }

        panels[i]->setPosition (position++);
        panelRows.push_back ({ columns[i].get(), index });
    }

    stripList.setRows (stripRows);
    panelList.setRows (panelRows);
    flower.setVisibleModules (visible);


    layoutRack();
}

void ChrysalisEditor::reorder (const std::vector<int>& visibleModulesInOrder)
{
    // Les effets masqués (éteints) gardent leur ordre relatif, après les effets affichés.
    auto order = visibleModulesInOrder;

    for (auto index : chrysalis.getRack().getOrder())
        if (std::find (order.begin(), order.end(), index) == order.end())
            order.push_back (index);

    chrysalis.setChainOrder (order);
}

void ChrysalisEditor::showEffectsMenu (bool shouldShow)
{
    if (! shouldShow)
    {
        juce::PopupMenu::dismissAllActiveMenus();
        return;
    }

    std::vector<EffectsMenu::Entry> entries;
    const auto& modules = chrysalis.getRack().getModules();

    for (int i = 0; i < (int) modules.size(); ++i)
    {
        const auto& info = modules[(size_t) i]->getInfo();

        if (! info.featured)  // l'effet vedette a son panneau, toujours affiché
            entries.push_back ({ i, info.name, info.colour, info.category });
    }

    auto isVisible = [safeThis = juce::Component::SafePointer<ChrysalisEditor> (this)] (int module)
    {
        if (safeThis == nullptr)
            return false;

        const auto visible = safeThis->chrysalis.getVisibleModules();
        return juce::isPositiveAndBelow (module, (int) visible.size()) && visible[(size_t) module];
    };

    auto setVisible = [safeThis = juce::Component::SafePointer<ChrysalisEditor> (this)] (int module, bool shouldBeVisible)
    {
        if (safeThis == nullptr)
            return;

        // Chaque coche = un pas d'undo ; la colonne et les jauges de la fleur suivent tout de suite.
        safeThis->chrysalis.getHistory().beginGesture();
        safeThis->chrysalis.setModuleVisible (module, shouldBeVisible);
        safeThis->chrysalis.getHistory().endGesture();
        safeThis->refreshRack();
    };

    // Dans la fenêtre du plugin (pas une fenêtre système à part) : fiable dans FL, comme la liste des presets.
    auto menu = EffectsMenu::build (entries, isVisible, setVisible);
    menu.setLookAndFeel (&menuLookAndFeel);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&effectsButton)
                                                  .withParentComponent (&content)
                                                  .withMinimumWidth (240));
}

std::vector<GuideOverlay::Effect> ChrysalisEditor::guideEffects (const Rack& rack)
{
    std::vector<GuideOverlay::Effect> effects;

    for (const auto& module : rack.getModules())
    {
        const auto& info = module->getInfo();
        juce::StringArray modes;

        for (const auto& mode : info.modes)
            modes.add (mode.name);

        effects.push_back ({ info.id, info.name, info.colour, modes });
    }

    return effects;
}

void ChrysalisEditor::showGuide (bool shouldShow)
{
    if (! shouldShow)
    {
        if (guide != nullptr)
        {
            guide->setVisible (false);
            juce::MessageManager::callAsync ([safeThis = juce::Component::SafePointer<ChrysalisEditor> (this)]
            {
                if (safeThis != nullptr)
                    safeThis->guide.reset();
            });
        }

        return;
    }

    guide = std::make_unique<GuideOverlay> (guideEffects (chrysalis.getRack()));
    guide->setFlipPresets (flipPresetCards (chrysalis.getPresets()));
    guide->onClose = [this] { showGuide (false); };
    content.addAndMakeVisible (*guide);
    guide->setBounds (content.getLocalBounds());
}

void ChrysalisEditor::mouseDown (const juce::MouseEvent& e)
{
    if (chrysalis.diagnostics.isActive())
        chrysalis.diagnostics.event ("clic sur " + (e.eventComponent->getName().isNotEmpty() ? e.eventComponent->getName()
                                                                                         : juce::String (typeid (*e.eventComponent).name())));

    chrysalis.getHistory().beginGesture();
}

void ChrysalisEditor::mouseUp (const juce::MouseEvent&)
{
    chrysalis.getHistory().endGesture();
}

void ChrysalisEditor::setAdvanced (bool shouldShowAdvanced)
{
    if (advanced == shouldShowAdvanced && rackViewport.isVisible() == advanced)
        return;

    // Advanced (v12 §3) : la fleur s'arrête (masquée, aucun rendu) et les colonnes prennent toute la largeur,
    // avec un fondu court. L'écran principal ne change pas.
    advanced = shouldShowAdvanced;
    flower.setVisible (! compact && ! advanced);
    stripViewport.setVisible (! advanced);

    // v14 A : la zone des colonnes est placée à sa taille pleine largeur AVANT d'être montrée. Montrée d'abord, elle
    // apparaissait à l'ancienne place (colonne de droite) et, dans FL (Direct2D), seule cette partie était redessinée :
    // la moitié gauche restait vide.
    resized();  // titre « ADVANCED SETTINGS » du fond, largeur des colonnes
    rackViewport.setVisible (advanced);

    if (advanced && isShowing())
    {
        rackViewport.setAlpha (0.0f);
        juce::Desktop::getInstance().getAnimator().fadeIn (&rackViewport, 200);
    }

    content.repaint();
}

void ChrysalisEditor::advanceAnimation (float seconds)
{
    for (float t = 0.0f; t < seconds; t += 1.0f / 30.0f)
        flower.step (1.0f / 30.0f);

    onFrame (lastSlowTick + 1.0);

    // Sans fenêtre (banc d'essai), onFrame n'anime pas les bandes ni les panneaux : on les avance ici.
    for (size_t i = 0; i < strips.size(); ++i)
        for (float t = 0.0f; t < juce::jmax (seconds, 1.0f / 60.0f); t += 1.0f / 60.0f)
        {
            if (advanced)
                panels[i]->tick (moduleLevels[i], 1.0f / 60.0f);
            else
                strips[i]->tick (moduleLevels[i], 1.0f / 60.0f);
        }
}

void ChrysalisEditor::setFlowerHidden (bool hidden, bool remember)
{
    // Fleur masquée : plus aucun rendu, et la fenêtre se réduit à la colonne des effets (mise en page compacte).
    compact = hidden;
    flower.setVisible (! hidden && ! advanced);
    topBar.setCompact (hidden);
    applyScale();

    if (remember)
    {
        preferences->setValue (flowerHiddenKey.toString(), hidden);
        preferences->saveIfNeeded();
    }
}

void ChrysalisEditor::paint (juce::Graphics& g)
{
    // Tout le fond est dessiné par GroundView (mis en cache) ; ceci ne sert que si elle n'est pas encore placée.
    g.fillAll (Fables::ground);
}

void ChrysalisEditor::showSaveForm (bool saveAs)
{
    auto& library = chrysalis.getUserPresets();
    const auto* current = chrysalis.getPresets().isUserPreset() ? library.find (chrysalis.getPresets().getCurrentName()) : nullptr;
    const auto factoryIndex = chrysalis.getPresets().getCurrentIndex();
    const auto suggestedCategory = current != nullptr ? current->category
                                 : (factoryIndex >= 0 && chrysalis.getPresets().getTag (factoryIndex).isNotEmpty() ? chrysalis.getPresets().getTag (factoryIndex)
                                                                                                                    : juce::String ("Melody"));
    const auto suggestedName = current != nullptr && ! saveAs ? current->name : chrysalis.getPresets().getCurrentName();

    presetDialog.showForm (saveAs ? "Save preset as" : "Save preset", suggestedName, { "Melody", "Bass", "FLIP" }, suggestedCategory,
                           { "bass", "melody", "texture" }, current != nullptr ? current->tags : juce::StringArray(), "Save",
                           [this] (const juce::String& name, const juce::String& category, const juce::StringArray& tags)
    {
        auto save = [this, name, category, tags] (bool overwrite)
        {
            const auto result = chrysalis.saveUserPreset (name, category, tags, overwrite);

            if (result == UserPresetLibrary::SaveResult::saved)
                presetDialog.close();
            else if (result == UserPresetLibrary::SaveResult::failed)
                presetDialog.setMessage ("Could not write the preset file");

            return result;
        };

        // Jamais d'écrasement silencieux : on demande.
        if (save (false) == UserPresetLibrary::SaveResult::nameExists)
            presetDialog.showQuestion ("Preset exists", "\"" + name + "\" is already in your presets. Replace it?",
                                       { { "Replace", [save] { save (true); }, true },
                                         { "Rename", [this] { showSaveForm (true); } },
                                         { "Cancel", [this] { presetDialog.close(); } } });
    });
}

void ChrysalisEditor::runUserAction (TopBar::UserAction action)
{
    using A = TopBar::UserAction;
    auto& library = chrysalis.getUserPresets();
    library.scan();
    const auto* current = chrysalis.getPresets().isUserPreset() ? library.find (chrysalis.getPresets().getCurrentName()) : nullptr;

    switch (action)
    {
        case A::save:
            // Preset utilisateur chargé : on propose de le mettre à jour ; sinon un nouveau preset.
            showSaveForm (false);
            break;

        case A::saveAs:
            showSaveForm (true);
            break;

        case A::update:
            if (current != nullptr)
                chrysalis.saveUserPreset (current->name, current->category, current->tags, true);
            break;

        case A::rename:
            if (current != nullptr)
            {
                const auto entry = *current;
                presetDialog.showForm ("Rename preset", entry.name, { entry.category }, entry.category, {}, entry.tags, "Rename",
                                       [this, entry] (const juce::String& name, const juce::String&, const juce::StringArray&)
                {
                    if (chrysalis.getUserPresets().rename (entry, name))
                    {
                        chrysalis.apvts.state.setProperty (StateIDs::preset, name.trim(), nullptr);  // le preset chargé garde son nouveau nom
                        presetDialog.close();
                    }
                    else
                    {
                        presetDialog.setMessage ("This name is already used");
                    }
                });
            }
            break;

        case A::duplicate:
            if (current != nullptr)
                library.duplicate (*current);
            break;

        case A::favorite:
            if (current != nullptr)
                library.setFavorite (*current, ! current->favorite);
            break;

        case A::remove:
            if (current != nullptr)
            {
                const auto entry = *current;
                presetDialog.showQuestion ("Delete preset", "Delete \"" + entry.name + "\"? You can undo it from the preset list.",
                                           { { "Delete", [this, entry] { chrysalis.getUserPresets().remove (entry); presetDialog.close(); }, true },
                                             { "Cancel", [this] { presetDialog.close(); } } });
            }
            break;

        case A::undoDelete:
            library.restoreLastDeleted();
            break;

        case A::exportAll:
            fileChooser = std::make_unique<juce::FileChooser> ("Export your presets", library.getRoot().getChildFile ("Chrysalis presets.chrysalispack"),
                                                               "*.chrysalispack");
            fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                                      [this] (const juce::FileChooser& chooser)
            {
                const auto file = chooser.getResult();

                if (file != juce::File())
                    chrysalis.getUserPresets().exportPack (chrysalis.getUserPresets().getEntries(), file.withFileExtension (PresetFormat::packExtension));
            });
            break;

        case A::import:
            fileChooser = std::make_unique<juce::FileChooser> ("Import presets", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
                                                               "*.chrysalispreset;*.chrysalispack");
            fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                      [this] (const juce::FileChooser& chooser)
            {
                if (const auto file = chooser.getResult(); file.existsAsFile())
                    importPresets (file);
            });
            break;

        case A::openFolder:
            library.getUserFolder().createDirectory();
            library.getUserFolder().startAsProcess();
            break;
    }

    topBar.refresh();
    refreshPresetBrowser();
}

namespace
{
    struct OptionItem
    {
        int id;
        const char* paramId;
        const char* text;
    };

    // 1 à 4 : paramètres d'option ; 5 : Still Fables (préférence de l'interface).
    constexpr OptionItem optionItems[] {
        { 1, ParamIDs::optionMatch, "Output match (same level as the input)" },
        { 2, ParamIDs::optionLimiter, "Safety limiter (never above 0 dB)" },
        { 3, ParamIDs::optionMono, "Mono check" },
        { 4, ParamIDs::optionEco, "Eco mode (lighter distortion)" },
    };
}

void ChrysalisEditor::toggleOption (int itemId)
{
    if (itemId > windowSizeItemBase)
    {
        setUiScale ((float) (itemId - windowSizeItemBase) / 100.0f);
        return;
    }

    if (itemId == 7)
    {
        exportFlowerImage();
        return;
    }

    if (itemId == 6)
    {
        const auto on = ! waveforms.isVisible();
        waveforms.setVisible (on);
        preferences->setValue (waveformsKey.toString(), on);
        preferences->saveIfNeeded();
        resized();
        return;
    }

    if (itemId == 5)
    {
        const auto still = ! topBar.isFablesStill();
        topBar.setFablesStill (still);
        topBar.onFablesStillChanged (still);
        return;
    }

    for (const auto& item : optionItems)
        if (item.id == itemId)
            if (auto* parameter = chrysalis.apvts.getParameter (item.paramId))
                parameter->setValueNotifyingHost (parameter->getValue() >= 0.5f ? 0.0f : 1.0f);
}

void ChrysalisEditor::showOptionsMenu (juce::Rectangle<int> screenArea)
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("OPTIONS");

    for (const auto& item : optionItems)
        menu.addItem (item.id, item.text, true, chrysalis.apvts.getRawParameterValue (item.paramId)->load() >= 0.5f);

    menu.addSeparator();
    menu.addItem (5, "Still Fables (low CPU)", true, topBar.isFablesStill());
    menu.addItem (6, "LED waveforms (input / output)", true, waveforms.isVisible());
    menu.addItem (7, "Save Fables image (PNG)...", ! compact && ! advanced);

    juce::PopupMenu sizes;

    for (const auto percent : { 75, 100, 125, 150, 175, 200 })
        sizes.addItem (windowSizeItemBase + percent, juce::String (percent) + " %", true,
                       std::abs (uiScale * 100.0f - (float) percent) < 1.0f);

    menu.addSubMenu ("Window size", sizes);
    menu.setLookAndFeel (&menuLookAndFeel);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (screenArea).withParentComponent (&content),
                        [safeThis = juce::Component::SafePointer<ChrysalisEditor> (this)] (int result)
                        {
                            if (safeThis != nullptr && result > 0)
                                safeThis->toggleOption (result);
                        });
}

std::vector<PresetBrowser::Item> ChrysalisEditor::presetBrowserItems()
{
    std::vector<PresetBrowser::Item> items;
    auto& library = chrysalis.getUserPresets();
    library.scan();

    for (size_t i = 0; i < library.getEntries().size(); ++i)
    {
        const auto& e = library.getEntries()[i];
        items.push_back ({ e.name, e.category, e.tags, true, e.favorite, (int) i, {}, e.category == "FLIP", e.description });
    }

    const auto& factory = chrysalis.getPresets();

    for (int i = 0; i < factory.getNumPresets(); ++i)
    {
        juce::StringArray names;

        for (const auto& id : factory.getPreset (i).chain)
        {
            const auto m = chrysalis.getRack().indexOf (id);

            if (m >= 0)
                names.add (chrysalis.getRack().getModules()[(size_t) m]->getInfo().name);
        }

        items.push_back ({ factory.getName (i), factory.getTag (i), {}, false, false, i,
                           names.joinIntoString (juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 "))),
                           factory.isFlip (i), factory.getDescription (i) });
    }

    return items;
}

void ChrysalisEditor::openPresetBrowser()
{
    const auto& presets = chrysalis.getPresets();
    presetBrowser.show (presetBrowserItems(), presets.getCurrentName(), presets.isUserPreset(), topBar.isFablesStill());
}

// Après une action de gestion (renommer, supprimer, importer...) : la liste suit, recherche et filtres gardés.
void ChrysalisEditor::refreshPresetBrowser()
{
    if (presetBrowser.isVisible())
        presetBrowser.setItems (presetBrowserItems(), chrysalis.getPresets().getCurrentName(), chrysalis.getPresets().isUserPreset());
}

void ChrysalisEditor::importPresets (const juce::File& file)
{
    auto& library = chrysalis.getUserPresets();
    const auto duplicates = library.countDuplicates (file);

    if (duplicates == 0)
    {
        library.import (file, true);
        refreshPresetBrowser();
        return;
    }

    // Même uuid déjà présent : remplacer ou garder les deux.
    presetDialog.showQuestion ("Presets already here",
                               juce::String (duplicates) + " preset(s) in this file are already in your library. Replace them or keep both?",
                               { { "Replace", [this, file] { chrysalis.getUserPresets().import (file, false); presetDialog.close(); }, true },
                                 { "Keep both", [this, file] { chrysalis.getUserPresets().import (file, true); presetDialog.close(); } },
                                 { "Cancel", [this] { presetDialog.close(); } } });
}

bool ChrysalisEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (f.endsWithIgnoreCase (PresetFormat::fileExtension) || f.endsWithIgnoreCase (PresetFormat::packExtension))
            return true;

    return false;
}

void ChrysalisEditor::filesDropped (const juce::StringArray& files, int, int)
{
    for (const auto& f : files)
        if (isInterestedInFileDrag ({ f }))
            importPresets (juce::File (f));
}

juce::File& ChrysalisEditor::preferencesFileOverride()
{
    static juce::File file;
    return file;
}

juce::Image ChrysalisEditor::renderFlowerImage (float scale)
{
    return flower.createComponentSnapshot (flower.getLocalBounds(), true, scale);
}

bool ChrysalisEditor::writeFlowerImage (const juce::File& file, float scale)
{
    const auto image = renderFlowerImage (scale);

    if (! image.isValid())
        return false;

    file.deleteFile();
    juce::FileOutputStream out (file);
    return out.openedOk() && juce::PNGImageFormat().writeImageToStream (image, out);
}

// Image pour la promo (CLAUDE.md) : la fleur du moment, nommée d'après le preset, dans le dossier Images.
void ChrysalisEditor::exportFlowerImage()
{
    const auto name = juce::File::createLegalFileName ("Chrysalis - " + chrysalis.getPresets().getCurrentName() + ".png");
    fileChooser = std::make_unique<juce::FileChooser> ("Save Fables image",
                                                       juce::File::getSpecialLocation (juce::File::userPicturesDirectory).getChildFile (name),
                                                       "*.png");
    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safeThis = juce::Component::SafePointer<ChrysalisEditor> (this)] (const juce::FileChooser& chooser)
    {
        const auto file = chooser.getResult();

        if (safeThis != nullptr && file != juce::File())
            safeThis->writeFlowerImage (file.withFileExtension ("png"));
    });
}

int ChrysalisEditor::baseWidth() const noexcept
{
    return compact ? compactWidth : fullWidth;
}

void ChrysalisEditor::setUiScale (float scale)
{
    uiScale = juce::jlimit (minScale, maxScale, scale);
    preferences->setValue (uiScaleKey.toString(), uiScale);
    preferences->saveIfNeeded();
    applyScale();
}

// Fenêtre = taille de base x échelle ; le coin de redimensionnement garde le rapport et reste entre 75 et 200 %.
void ChrysalisEditor::applyScale()
{
    const juce::ScopedValueSetter<bool> guard (settingScale, true);
    const auto width = baseWidth();
    setResizable (true, true);

    // Rapport et limites du nouveau mode d'abord (sinon l'ancien rapport déforme la taille), puis la taille.
    if (auto* sizeLimits = getConstrainer())
        sizeLimits->setFixedAspectRatio ((double) width / (double) windowHeight);

    setResizeLimits (juce::roundToInt ((float) width * minScale), juce::roundToInt ((float) windowHeight * minScale),
                     juce::roundToInt ((float) width * maxScale), juce::roundToInt ((float) windowHeight * maxScale));
    setSize (juce::roundToInt ((float) width * uiScale), juce::roundToInt ((float) windowHeight * uiScale));
    resized();
}

void ChrysalisEditor::resized()
{
    // Taille posée par l'hôte ou par le coin : l'échelle suit la largeur. Elle n'est mémorisée que sur un geste de
    // l'utilisateur (coin tiré à la souris) : un hôte ou un outil de test qui redimensionne ne change pas la préférence.
    if (! settingScale && getWidth() > 0)
    {
        const auto scale = juce::jlimit (minScale, maxScale, (float) getWidth() / (float) baseWidth());

        if (std::abs (scale - uiScale) > 0.001f)
        {
            uiScale = scale;

            if (juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
                preferences->setValue (uiScaleKey.toString(), uiScale);
        }
    }

    content.setTransform (juce::AffineTransform::scale (uiScale));
    content.setBounds (0, 0, baseWidth(), windowHeight);

    auto area = content.getLocalBounds();
    presetDialog.setBounds (area);
    presetBrowser.setBounds (area);
    ground.setBounds (area);
    topBar.setBounds (area.removeFromTop (compact ? TopBar::compactHeight : TopBar::fullHeight));

    // Waveforms LED (option) : bande pleine largeur en bas en mode compact, sous la fleur sinon ; cachées en Advanced.
    const auto showWaves = waveforms.isVisible() && ! advanced;

    if (! showWaves)
        waveforms.setBounds ({});
    else if (compact)
        waveforms.setBounds (area.removeFromBottom (waveformHeight));

    // Panneau Mutation, toujours affiché : en bas de la fenêtre compacte, sous la fleur sinon (au-dessus des waveforms),
    // à gauche du bandeau Dry / Wet en Advanced.
    if (mutationDock != nullptr && compact)
        mutationDock->setBounds (area.removeFromBottom (MutationDock::preferredHeight (area.getWidth())).reduced (10, 4));

    // Advanced en colonnes : toute la largeur (la fleur est arrêtée) ; sinon la colonne des effets à droite.
    const auto fullWidthRack = compact || advanced;
    auto rackArea = fullWidthRack ? area : area.removeFromRight (rackWidth);
    ground.setLayout (rackArea, ! compact, rackArea.reduced (16, 0).removeFromTop (rackHeaderHeight + 6).withTrimmedTop (6), advanced);

    if (showWaves && ! compact)
        waveforms.setBounds (area.removeFromBottom (waveformHeight));

    if (mutationDock != nullptr && ! compact && ! advanced)
        mutationDock->setBounds (area.removeFromBottom (MutationDock::preferredHeight (area.getWidth() - 20)).reduced (10, 4));

    if (! compact)
        flower.setBounds (area);

    auto header = rackArea.reduced (12, 0).removeFromTop (rackHeaderHeight + 6).withTrimmedTop (6);
    effectsButton.setBounds (header.removeFromLeft (112));
    rackArea.removeFromTop (rackHeaderHeight + 6);

    // Dry / Wet et Output en bas de la colonne, toujours visibles (écran principal et réglages avancés).
    auto bottomBand = rackArea.removeFromBottom (globalKnobsHeight);
    auto globalArea = bottomBand.reduced (40, 6);

    if (advanced && ! compact)
    {
        globalArea = globalArea.removeFromRight (rackWidth - 80);  // bandeau en bas à droite, comme sur l'écran principal

        if (mutationDock != nullptr)
            mutationDock->setBounds (bottomBand.withTrimmedRight (rackWidth).reduced (16, 6));
    }
    auto amountArea = globalArea.removeFromLeft (globalArea.getWidth() / 2);
    auto outputArea = globalArea;
    amountCaption.setBounds (amountArea.removeFromBottom (16));
    amountKnob.setBounds (amountArea.withSizeKeepingCentre (globalKnobSize, globalKnobSize));
    outputCaption.setBounds (outputArea.removeFromBottom (16));
    outputKnob.setBounds (outputArea.withSizeKeepingCentre (globalKnobSize, globalKnobSize));

    stripViewport.setBounds (rackArea.reduced (10, 0));
    rackViewport.setBounds (rackArea.reduced (10, 0));
    leftFade.setBounds (rackViewport.getBounds().removeFromLeft (28));
    rightFade.setBounds (rackViewport.getBounds().removeFromRight (28));
    layoutRack();


    if (guide != nullptr)
        guide->setBounds (content.getLocalBounds());
}

void ChrysalisEditor::layoutRack()
{
    // La barre de défilement n'apparaît que si la liste dépasse : on garde sa place pour ne pas tout décaler.
    const auto width = stripViewport.getWidth() - 8;
    stripList.setSize (width, juce::jmax (stripList.getContentHeight(), 1));

    // Colonnes (v14 A) : la largeur disponible partagée entre les modules affichés, jamais sous 250 px ; au-delà, la
    // liste défile. Avec peu de modules, les colonnes s'élargissent au lieu de laisser un vide.
    const auto count = juce::jmax (1, panelList.getNumRows());
    const auto available = rackViewport.getWidth() - (count - 1) * panelGap;
    const auto columnWidth = juce::jmax (AdvancedColumns::columnWidth, available / count);

    if (columnWidth != advancedColumnWidth)
    {
        advancedColumnWidth = columnWidth;
        panelList.resized();
    }

    // Colonnes : pleine hauteur (moins la barre horizontale) ; la liste fait la largeur du contenu.
    panelList.setSize (juce::jmax (panelList.getContentLength(), 1),
                       juce::jmax (1, rackViewport.getHeight() - AdvancedColumns::barThickness - 4));
    updateEdgeFades();
}

void ChrysalisEditor::updateEdgeFades()
{
    const auto x = rackViewport.getViewPositionX();
    const auto overflow = panelList.getWidth() - rackViewport.getMaximumVisibleWidth();
    leftFade.setVisible (advanced && x > 0);
    rightFade.setVisible (advanced && x < overflow);
}
