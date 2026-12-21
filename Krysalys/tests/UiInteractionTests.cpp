// Gestes de souris sur l'interface (sans fenêtre) : molette, défilement, effets éteints.

#include "helpers/AudioTestHelpers.h"
#include "PluginEditor.h"

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <set>

namespace
{
    // Sélecteur de choix (LOOP, SPEED...) : un tube qui n'est pas le bouton de mode.
    TubeSelector* asChoiceTube (juce::Component* c)
    {
        return dynamic_cast<ModeCycleButton*> (c) != nullptr ? nullptr : dynamic_cast<TubeSelector*> (c);
    }
}

using namespace TestAudio;

namespace
{
    // Valeurs de tous les paramètres (pour vérifier qu'aucun n'a bougé).
    std::vector<float> allValues (ChrysalisProcessor& p)
    {
        std::vector<float> values;

        for (auto* parameter : p.getParameters())
            values.push_back (std::isfinite (parameter->getValue()) ? parameter->getValue() : -1.0f);

        return values;
    }

    // Visible à l'écran (sans fenêtre, isShowing() est toujours faux) : lui et tous ses parents jusqu'à root.
    bool isVisibleIn (const juce::Component& component, const juce::Component& root)
    {
        for (auto* c = &component; c != nullptr && c != &root; c = c->getParentComponent())
            if (! c->isVisible())
                return false;

        return true;
    }

    // Un cran de molette envoyé au composant qui se trouve sous ce point de l'éditeur.
    void wheelAt (juce::Component& editor, juce::Point<int> point, float deltaY)
    {
        auto* target = editor.getComponentAt (point);

        if (target == nullptr)
            return;

        const auto local = target->getLocalPoint (&editor, point).toFloat();
        const juce::MouseEvent event (juce::Desktop::getInstance().getMainMouseSource(), local, {},
                                      juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f,
                                      target, target, juce::Time::getCurrentTime(), local, juce::Time::getCurrentTime(), 0, false);
        juce::MouseWheelDetails wheel;
        wheel.deltaX = 0.0f;
        wheel.deltaY = deltaY;
        wheel.isReversed = false;
        wheel.isSmooth = false;
        wheel.isInertial = false;
        target->mouseWheelMove (event, wheel);
    }

    juce::Slider* findKnob (juce::Component& root, const std::function<bool (juce::Slider&)>& predicate)
    {
        for (auto* child : root.getChildren())
        {
            if (auto* slider = dynamic_cast<juce::Slider*> (child); slider != nullptr && predicate (*slider))
                return slider;

            if (auto* found = findKnob (*child, predicate))
                return found;
        }

        return nullptr;
    }
}

TEST_CASE ("Molette : défiler toute la fenêtre avancée ne change aucune valeur", "[ui][wheel]")
{
    auto p = makeProcessor();
    loadPreset (*p, "Midnight Bloom");

    for (const auto& module : p->getRack().getModules())
        set (*p, module->getInfo().onParamId, 1.0f);  // tous allumés : leurs knobs prendraient la molette

    std::unique_ptr<ChrysalisEditor> editor (dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive()));
    REQUIRE (editor != nullptr);
    editor->setVisible (true);  // sans fenêtre, un éditeur est invisible : la recherche par position l'ignorerait
    editor->setAdvanced (true);
    editor->advanceAnimation (0.1f);

    const auto before = allValues (*p);
    ScrollGuard::lastScrollTime() = 0;

    // Advanced en colonnes (v12 §3) : la souris reste sur le titre d'une colonne (pas un knob) ; on défile à droite
    // jusqu'au bout, puis à gauche : toutes les colonnes passent sous le curseur, aucune valeur ne doit bouger.
    const auto top = TopBar::fullHeight + 36 + 14;

    int deepest = 0;

    auto& viewport = editor->getAdvancedViewport();
    INFO ("zone " << viewport.getBounds().toString() << ", contenu " << viewport.getViewedComponent()->getBounds().toString());

    for (const auto x : { 120, 520, 900 })
    {
        for (int i = 0; i < 60; ++i)
        {
            wheelAt (*editor, { x, top }, -0.15f);
            deepest = juce::jmax (deepest, editor->getAdvancedViewport().getViewPositionX());
        }

        for (int i = 0; i < 60; ++i)
            wheelAt (*editor, { x, top }, 0.15f);
    }

    // On a bien défilé (jusqu'à la dernière colonne), et rien n'a bougé.
    CHECK (deepest > 0);
    CHECK (deepest == viewport.getViewedComponent()->getWidth() - viewport.getMaximumVisibleWidth());
    CHECK (allValues (*p) == before);
    p->editorBeingDeleted (editor.get());
}

TEST_CASE ("Molette : un effet éteint ignore la molette, un effet allumé la prend (hors défilement)", "[ui][wheel]")
{
    auto p = makeProcessor();
    std::unique_ptr<ChrysalisEditor> editor (dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive()));
    REQUIRE (editor != nullptr);
    editor->setVisible (true);
    editor->setAdvanced (true);
    editor->advanceAnimation (0.1f);

    // Un knob du phaser (éteint par défaut) : figé et grisé.
    auto* knob = findKnob (*editor, [&editor] (juce::Slider& s)
                           { return isVisibleIn (s, *editor) && ! s.isEnabled() && s.findParentComponentOfClass<MutationDock>() == nullptr; });
    REQUIRE (knob != nullptr);
    const auto before = knob->getValue();
    ScrollGuard::lastScrollTime() = 0;
    const auto centre = editor->getLocalPoint (knob, knob->getLocalBounds().getCentre());
    wheelAt (*editor, centre, 0.5f);
    CHECK (knob->getValue() == before);

    // Effet allumé, pas de défilement en cours : la molette règle le knob survolé.
    set (*p, "phaser_on", 1.0f);
    set (*p, "chorus_on", 1.0f);
    set (*p, "eq_on", 1.0f);
    set (*p, "dist_on", 1.0f);
    set (*p, "halftime_on", 1.0f);
    REQUIRE (knob->isEnabled());
    ScrollGuard::lastScrollTime() = 0;
    wheelAt (*editor, editor->getLocalPoint (knob, knob->getLocalBounds().getCentre()), 0.5f);
    CHECK (knob->getValue() != before);

    p->editorBeingDeleted (editor.get());
}

TEST_CASE ("Menu EFFECTS : une ligne affiche / masque son effet sans fermer le menu", "[ui]")
{
    auto p = makeProcessor();
    const auto chorus = p->getRack().indexOf ("chorus");
    set (*p, "chorus_on", 1.0f);

    auto isVisible = [&] (int module) { return p->getVisibleModules()[(size_t) module]; };
    auto setVisible = [&] (int module, bool shouldBeVisible) { p->setModuleVisible (module, shouldBeVisible); };

    const auto& info = p->getRack().getModules()[(size_t) chorus]->getInfo();
    EffectsMenu::Row row ({ chorus, info.name, info.colour, info.category }, isVisible, setVisible);
    row.setSize (230, 28);

    // La ligne ne déclenche pas le menu (il reste ouvert) : elle bascule l'effet elle-même.
    CHECK_FALSE (row.isTriggeredAutomatically());
    REQUIRE (isVisible (chorus));

    CHECK (row.keyPressed (juce::KeyPress (juce::KeyPress::returnKey)));
    CHECK_FALSE (isVisible (chorus));
    CHECK (p->apvts.getRawParameterValue ("chorus_on")->load() < 0.5f);  // masqué = éteint

    CHECK (row.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)));
    CHECK (isVisible (chorus));

    // Le menu complet : un en-tête par catégorie présente, une ligne par effet.
    std::vector<EffectsMenu::Entry> entries;

    for (int i = 0; i < (int) p->getRack().getModules().size(); ++i)
    {
        const auto& m = p->getRack().getModules()[(size_t) i]->getInfo();
        entries.push_back ({ i, m.name, m.colour, m.category });
    }

    const auto menu = EffectsMenu::build (entries, isVisible, setVisible);
    int items = 0, headers = 0;

    for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
        (it.getItem().isSectionHeader ? headers : items) += 1;

    std::set<ModuleCategory> categories;

    for (const auto& entry : entries)
        categories.insert (entry.category);

    CHECK (items == (int) entries.size());
    CHECK (headers == (int) categories.size());  // un en-tête par catégorie présente
}

TEST_CASE ("Dry / Wet global : la fleur se désature mais continue de bouger (v11 §3)", "[ui]")
{
    // Part des pixels nettement colorés (écart entre composantes > 16) ; le fond du thème, gris à peine bleuté,
    // n'y compte pas.
    auto saturationOf = [] (const juce::Image& image)
    {
        int coloured = 0, count = 0;

        for (int y = 0; y < image.getHeight(); y += 3)
            for (int x = 0; x < image.getWidth(); x += 3)
            {
                const auto c = image.getPixelAt (x, y);
                const auto hi = juce::jmax (c.getRed(), c.getGreen(), c.getBlue());
                const auto lo = juce::jmin (c.getRed(), c.getGreen(), c.getBlue());
                coloured += hi - lo > 16 ? 1 : 0;
                ++count;
            }

        return (double) coloured / juce::jmax (1, count);
    };

    auto p = makeProcessor();
    loadPreset (*p, "Midnight Bloom");
    std::unique_ptr<ChrysalisEditor> editor (dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive()));
    REQUIRE (editor != nullptr);
    editor->setVisible (true);
    auto& flower = editor->getFlowerComponent();

    editor->advanceAnimation (1.0f);
    const auto colourful = saturationOf (flower.createComponentSnapshot (flower.getLocalBounds(), true, 1.0f));

    set (*p, ParamIDs::amount, 0.0f);
    editor->advanceAnimation (1.0f);  // transition douce : terminée après 1 s
    const auto first = flower.createComponentSnapshot (flower.getLocalBounds(), true, 1.0f);
    const auto grey = saturationOf (first);

    editor->advanceAnimation (0.5f);
    const auto second = flower.createComponentSnapshot (flower.getLocalBounds(), true, 1.0f);

    INFO ("pixels colorés : " << colourful * 100.0 << " % (Dry / Wet 100 %), " << grey * 100.0 << " % (0 %)");
    CHECK (colourful > 0.1);
    CHECK (grey < colourful * 0.05);

    // Toujours animée (différent du bypass, qui fige la fleur).
    int differences = 0;

    for (int y = 0; y < first.getHeight(); y += 4)
        for (int x = 0; x < first.getWidth(); x += 4)
            if (first.getPixelAt (x, y) != second.getPixelAt (x, y))
                ++differences;

    CHECK (differences > 50);
}

TEST_CASE ("Bande HalfTime : 3 éléments sur l'écran principal (v11 §5)", "[ui][halftime]")
{
    auto p = makeProcessor();
    std::unique_ptr<ChrysalisEditor> editor (dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive()));
    REQUIRE (editor != nullptr);

    // La bande du halftime : celle qui contient une rangée de 5 choix (LOOP).
    std::vector<EffectStrip*> strips;
    std::function<void (juce::Component&)> collect = [&] (juce::Component& c)
    {
        if (auto* strip = dynamic_cast<EffectStrip*> (&c))
            strips.push_back (strip);

        for (auto* child : c.getChildren())
            collect (*child);
    };
    collect (*editor);

    EffectStrip* halftimeStrip = nullptr;

    for (auto* strip : strips)
        for (auto* child : strip->getChildren())
            if (auto* chips = asChoiceTube (child); chips != nullptr && chips->getNumVisibleChoices() == 5)
                halftimeStrip = strip;

    REQUIRE (halftimeStrip != nullptr);

    std::vector<int> choiceCounts;
    int knobs = 0;

    for (auto* child : halftimeStrip->getChildren())
    {
        if (auto* chips = asChoiceTube (child))
            choiceCounts.push_back (chips->getNumVisibleChoices());

        if (dynamic_cast<juce::Slider*> (child) != nullptr)
            ++knobs;
    }

    CHECK (choiceCounts == std::vector<int> { 5, 2 });  // LOOP (1/8 à 2 Bars), SPEED (2X, 4X) ; plus de caractères
    CHECK (knobs == 1);                                  // la macro Color
}

TEST_CASE ("HalfTime, macro Color : 50 % neutre, à gauche plus sombre", "[halftime]")
{
    // Énergie au-dessus de 3 kHz de la sortie (dents de scie), Mix 100 %.
    auto brightness = [] (float macro)
    {
        auto p = makeProcessor();
        set (*p, "halftime_on", 1.0f);
        set (*p, "halftime_macro", macro);
        set (*p, "halftime_highcut", 20000.0f);

        Source saw;
        saw.saw = true;
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        double energy = 0.0, previous = 0.0;

        for (int b = 0; b < blocksFor (2.0); ++b)
        {
            saw.fill (buffer, defaultBlock);
            p->processBlock (buffer, midi);

            if (b > blocksFor (1.0))
                for (int i = 0; i < defaultBlock; ++i)
                {
                    const auto x = (double) buffer.getSample (0, i);
                    energy += (x - previous) * (x - previous);  // différence : favorise les aigus
                    previous = x;
                }
        }

        return energy;
    };

    const auto neutral = brightness (50.0f), dark = brightness (0.0f);
    INFO ("énergie des aigus : " << neutral << " (50 %), " << dark << " (0 %)");
    CHECK (dark < neutral * 0.25);
}

TEST_CASE ("Avancé HalfTime : deux groupes, 6 contrôles au plus chacun, réglages des caractères masqués (v11 §5)", "[ui][halftime]")
{
    auto p = makeProcessor();
    const auto& info = p->getRack().getModules()[(size_t) p->getRack().indexOf ("halftime")]->getInfo();

    REQUIRE (info.groups.size() == 2);
    CHECK (info.groups[0].title == "Timing");
    CHECK (info.groups[1].title == "Sound");

    // Band (curseur à part) compte dans SOUND : au plus 6 contrôles par groupe.
    CHECK (info.groups[0].paramIds.size() <= 6);
    CHECK (info.groups[1].paramIds.size() + 1 <= 6);

    // Le panneau ne montre ni Grain, ni Jitter, ni les autres réglages posés par les caractères.
    ModulePanel panel (info, p->apvts);
    panel.setSize (400, panel.getPreferredHeight());
    int knobs = 0, choiceRows = 0, modeButtons = 0;

    for (auto* child : panel.getChildren())
    {
        knobs += dynamic_cast<juce::Slider*> (child) != nullptr ? 1 : 0;
        choiceRows += asChoiceTube (child) != nullptr ? 1 : 0;
        modeButtons += dynamic_cast<ModeCycleButton*> (child) != nullptr ? 1 : 0;
    }

    CHECK (knobs == 2);       // Smooth, Mix
    CHECK (choiceRows == 5);  // Loop, Speed, Fade in, Fade out, Trigger
    CHECK (modeButtons == 1); // Character : un seul bouton (v12 §2.2)
}

TEST_CASE ("Lisibilité : 2 à 5 éléments sur chaque bande, avancé en groupes de 6 au plus (v11 §5)", "[ui]")
{
    auto p = makeProcessor();

    for (const auto& module : p->getRack().getModules())
    {
        const auto& info = module->getInfo();
        INFO (info.name);

        // Écran principal : modes (s'ils y sont), choix en plus, macro.
        const auto mainElements = (info.modesOnMainScreen && info.modeParamId.isNotEmpty() ? 1 : 0) + (int) info.mainChoices.size()
                                + (info.macroParamId.isNotEmpty() ? 1 : 0);
        CHECK (mainElements >= 2);
        CHECK (mainElements <= 5);

        // Avancé : tout réglage affiché appartient à un groupe titré, 6 au plus par groupe.
        CHECK (! info.groups.empty());

        for (const auto& group : info.groups)
            CHECK (group.paramIds.size() <= 6);

        for (const auto& control : info.controls)
        {
            if (control.custom || info.hiddenParamIds.contains (control.paramId))
                continue;

            bool grouped = false;

            for (const auto& group : info.groups)
                grouped = grouped || group.paramIds.contains (control.paramId);

            INFO (control.paramId);
            CHECK (grouped);
        }
    }
}

TEST_CASE ("Delay, boutons T et D : exclusifs au clic, l'automation de l'hôte passe telle quelle", "[ui][delay]")
{
    auto p = makeProcessor();
    p->setModuleVisible (p->getRack().indexOf ("delay"), true);
    std::unique_ptr<ChrysalisEditor> editor (dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive()));
    REQUIRE (editor != nullptr);

    // La bande qui porte un bouton D (pointé) : celle du Delay, avec son T à côté.
    LetterToggle* triplet = nullptr;
    LetterToggle* dotted = nullptr;
    std::function<void (juce::Component&)> collect = [&] (juce::Component& c)
    {
        if (auto* strip = dynamic_cast<EffectStrip*> (&c))
        {
            LetterToggle *t = nullptr, *d = nullptr;

            for (auto* child : strip->getChildren())
                if (auto* letter = dynamic_cast<LetterToggle*> (child))
                    (letter->getButtonText() == "D" ? d : t) = letter;

            if (d != nullptr)
            {
                triplet = t;
                dotted = d;
            }
        }

        for (auto* child : c.getChildren())
            collect (*child);
    };
    collect (*editor);

    REQUIRE (triplet != nullptr);
    REQUIRE (dotted != nullptr);

    auto value = [&] (const char* id) { return p->apvts.getParameter (id)->getValue(); };

    triplet->setToggleState (true, juce::sendNotificationSync);  // clic sur T
    CHECK (value ("delay_triplet") > 0.5f);

    dotted->setToggleState (true, juce::sendNotificationSync);  // clic sur D : T s'éteint
    CHECK (value ("delay_dotted") > 0.5f);
    CHECK (value ("delay_triplet") < 0.5f);
    CHECK_FALSE (triplet->getToggleState());

    set (*p, "delay_triplet", 1.0f);  // l'hôte allume T : rien d'autre ne bouge
    CHECK (value ("delay_dotted") > 0.5f);
    CHECK (value ("delay_triplet") > 0.5f);
    CHECK (triplet->getToggleState());
}

TEST_CASE ("Liste des presets : un preset USER se charge, la gestion agit, un preset d'usine reste à sa place", "[ui][userpresets]")
{
    juce::TemporaryFile folder { juce::String(), juce::TemporaryFile::useHiddenFile };
    auto p = makeProcessor();
    p->setUserPresetRoot (folder.getFile());
    loadPreset (*p, "Midnight Bloom");
    set (*p, "chorus_mix", 37.0f);
    REQUIRE (p->saveUserPreset ("Moss Iris", "Melody", {}, false) == UserPresetLibrary::SaveResult::saved);
    loadPreset (*p, "Glass Iris");

    auto* editor = dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    auto& bar = editor->getTopBar();

    // Ligne USER n° 0 : le preset utilisateur, pas un preset d'usine.
    bar.handlePresetMenuResult (TopBar::userPresetItemBase + 0);
    CHECK (p->getPresets().isUserPreset());
    CHECK (p->getPresets().getCurrentName() == "Moss Iris");
    CHECK (p->apvts.getRawParameterValue ("chorus_mix")->load() == 37.0f);

    // Gestion : favori, puis supprimer (fenêtre de confirmation dans le plugin).
    bar.handlePresetMenuResult (TopBar::userActionItemBase + (int) TopBar::UserAction::favorite);
    p->getUserPresets().scan();
    REQUIRE (p->getUserPresets().find ("Moss Iris") != nullptr);
    CHECK (p->getUserPresets().find ("Moss Iris")->favorite);

    bar.handlePresetMenuResult (TopBar::userActionItemBase + (int) TopBar::UserAction::remove);
    CHECK (editor->getPresetDialog().isVisible());
    editor->getPresetDialog().close();

    // Preset d'usine : son index + 1.
    bar.handlePresetMenuResult (3);
    CHECK_FALSE (p->getPresets().isUserPreset());
    CHECK (p->getPresets().getCurrentIndex() == 2);

    p->editorBeingDeleted (editor);
    delete editor;
    folder.getFile().deleteRecursively();
}

TEST_CASE ("Navigateur de presets : recherche, filtres, USER en tête, un clic charge, on peut taper", "[ui][userpresets]")
{
    juce::TemporaryFile folder { juce::String(), juce::TemporaryFile::useHiddenFile };
    auto p = makeProcessor();
    p->setUserPresetRoot (folder.getFile());
    loadPreset (*p, "Midnight Bloom");
    set (*p, "chorus_mix", 41.0f);
    REQUIRE (p->saveUserPreset ("Moss Iris", "Bass", { "texture" }, false) == UserPresetLibrary::SaveResult::saved);
    REQUIRE (p->saveUserPreset ("Amber Fern", "Melody", {}, false) == UserPresetLibrary::SaveResult::saved);
    loadPreset (*p, "Glass Iris");

    auto* editor = dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    editor->openPresetBrowser();
    auto& browser = editor->getPresetBrowser();
    REQUIRE (browser.isVisible());
    CHECK (browser.canType());

    // v15 : à l'ouverture, le filtre FLIP est sélectionné : seuls les presets FLIP sont listés, avec leur description.
    const auto flips = browser.getVisibleItems();
    CHECK (flips.size() >= 10);

    for (const auto& it : flips)
    {
        CHECK (it.flip);
        CHECK (it.description.isNotEmpty());
    }

    browser.toggleType ("FLIP");

    // Tout : la section FLIP en premier, puis les presets utilisateur, puis le reste de l'usine.
    auto visible = browser.getVisibleItems();
    REQUIRE (visible.size() == 2 + (size_t) p->getPresets().getNumPresets());
    const auto firstUser = flips.size();
    CHECK (visible[0].flip);
    CHECK (visible[firstUser].user);
    CHECK (visible[firstUser + 1].user);
    CHECK_FALSE (visible[firstUser + 2].user);

    // Recherche « glass iris » : chaque mot doit être trouvé ; « iris » : Moss Iris en tête, puis ceux d'usine.
    browser.setSearch ("glass iris");
    visible = browser.getVisibleItems();
    REQUIRE (visible.size() == 1);
    CHECK (visible[0].name == "Glass Iris");

    // Q10 : la chaîne d'effets est affichée et cherchable (« flanger » trouve Jet Lavender).
    CHECK (visible[0].chain.isNotEmpty());
    browser.setSearch ("flanger");
    visible = browser.getVisibleItems();
    REQUIRE_FALSE (visible.empty());
    CHECK (std::any_of (visible.begin(), visible.end(), [] (const auto& it) { return it.name == "Jet Lavender"; }));

    for (const auto& it : visible)
        CHECK ((it.chain.containsIgnoreCase ("flanger") || it.name.containsIgnoreCase ("flanger")));

    browser.setSearch ("iris");
    visible = browser.getVisibleItems();
    REQUIRE (visible.size() >= 2);
    CHECK (visible[0].name == "Backwards Iris");  // FLIP en tête (v15)
    CHECK (visible[1].name == "Moss Iris");

    for (const auto& it : visible)
        CHECK (it.name.containsIgnoreCase ("iris"));

    // Filtre Texture (tag) : Moss Iris seulement ; Bass : la catégorie ou le tag.
    browser.setSearch ({});
    browser.toggleType ("Texture");
    visible = browser.getVisibleItems();
    REQUIRE (visible.size() == 1);
    CHECK (visible[0].name == "Moss Iris");
    browser.toggleType ("Texture");

    browser.toggleType ("Bass");
    for (const auto& it : browser.getVisibleItems())
        CHECK (it.category == "Bass");
    browser.toggleType ("Bass");

    // Source : usine seulement, puis favoris (aucun, puis Amber Fern).
    browser.setSource (PresetBrowser::Source::factory);
    for (const auto& it : browser.getVisibleItems())
        CHECK_FALSE (it.user);

    browser.setSource (PresetBrowser::Source::favorites);
    CHECK (browser.getVisibleItems().empty());
    browser.setSource (PresetBrowser::Source::all);

    const auto all = browser.getVisibleItems();
    const auto amber = *std::find_if (all.begin(), all.end(), [] (const auto& it) { return it.user; });  // après la section FLIP
    REQUIRE (amber.name == "Amber Fern");
    browser.onFavoriteToggled (amber);
    browser.setSource (PresetBrowser::Source::favorites);
    REQUIRE (browser.getVisibleItems().size() == 1);
    CHECK (browser.getVisibleItems()[0].name == "Amber Fern");
    browser.setSource (PresetBrowser::Source::all);

    // Un clic charge le preset utilisateur ; le navigateur reste ouvert.
    browser.setSearch ("moss");
    browser.choose (browser.getVisibleItems()[0]);
    CHECK (p->getPresets().isUserPreset());
    CHECK (p->getPresets().getCurrentName() == "Moss Iris");
    CHECK (p->apvts.getRawParameterValue ("chorus_mix")->load() == 41.0f);
    CHECK (browser.isVisible());

    // Flèche bas : preset visible suivant dans la recherche « iris » (FLIP en tête, puis Moss Iris, puis l'usine).
    browser.setSearch ("iris");
    const auto next = browser.getVisibleItems()[2];
    browser.step (1);
    CHECK (p->getPresets().getCurrentName() == next.name);
    CHECK_FALSE (p->getPresets().isUserPreset());

    // Fenêtre d'enregistrement : le champ du nom accepte le clavier.
    editor->runUserAction (TopBar::UserAction::saveAs);
    CHECK (editor->getPresetDialog().canType());
    editor->getPresetDialog().close();

    browser.close();
    CHECK_FALSE (browser.isVisible());

    p->editorBeingDeleted (editor);
    delete editor;
    folder.getFile().deleteRecursively();
}

TEST_CASE ("Bouton de mode unique : clic = suivant, clic droit = précédent, en boucle, figé si éteint (v12 §2.2)", "[ui][modes]")
{
    auto p = makeProcessor();
    std::unique_ptr<ChrysalisEditor> editor (dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive()));
    REQUIRE (editor != nullptr);

    std::map<juce::String, std::pair<EffectStrip*, ModeCycleButton*>> found;
    std::function<void (juce::Component&)> collect = [&] (juce::Component& c)
    {
        if (auto* strip = dynamic_cast<EffectStrip*> (&c))
        {
            found[strip->getComponentID()].first = strip;

            for (auto* child : strip->getChildren())
                if (auto* button = dynamic_cast<ModeCycleButton*> (child))
                    found[strip->getComponentID()].second = button;
        }

        for (auto* child : c.getChildren())
            collect (*child);
    };
    collect (*editor);

    // Chaque bande d'effet à modes : un seul bouton, plus de Constellation pour les modes ; bande plus basse.
    for (const auto& [id, pair] : found)
    {
        INFO (id);
        const auto& info = p->getRack().getModules()[(size_t) p->getRack().indexOf (id)]->getInfo();

        if (info.modesOnMainScreen && ! info.modes.empty())
        {
            REQUIRE (pair.second != nullptr);
            CHECK (pair.second->getNumModes() == (int) info.modes.size());
            CHECK (pair.second->getWidth() >= 28);
            CHECK (pair.second->getHeight() >= 28);
        }

        if (info.mainChoices.empty())
            CHECK (pair.first->getPreferredHeight() <= 84);
    }

    REQUIRE (found["chorus"].second != nullptr);
    auto& chorus = *found["chorus"].second;
    const auto modeOf = [&] { return juce::roundToInt (p->apvts.getRawParameterValue ("chorus_mode")->load()); };

    // Éteint : figé.
    set (*p, "chorus_on", 0.0f);
    const auto before = modeOf();
    chorus.step (1);
    CHECK (modeOf() == before);

    // Allumé : suivant, précédent, et la boucle (Classic <- précédent = dernier mode).
    set (*p, "chorus_on", 1.0f);
    p->selectMode (p->getRack().indexOf ("chorus"), 0);
    chorus.step (1);
    CHECK (modeOf() == 1);
    CHECK (chorus.getSelected() == 1);
    chorus.step (-1);
    CHECK (modeOf() == 0);
    chorus.step (-1);
    CHECK (modeOf() == chorus.getNumModes() - 1);

    // Le mode pose son mini-preset (réglages avancés), comme avant.
    const auto& lush = p->getRack().getModules()[(size_t) p->getRack().indexOf ("chorus")]->getInfo().modes[1];
    chorus.step (1);
    chorus.step (1);
    REQUIRE (modeOf() == 1);

    for (const auto& [suffix, value] : lush.values)
        CHECK (std::abs (p->apvts.getRawParameterValue ("chorus_" + suffix)->load() - value) < 0.01f);

    // Libellé court : HYPER FAST -> H.FAST quand il ne tient pas.
    CHECK (ModeCycleButton::shortLabel ("Hyper Fast", Fables::label (11.0f), 40.0f) == "H.FAST");
    CHECK (ModeCycleButton::shortLabel ("Lush", Fables::label (11.0f), 100.0f) == "LUSH");
}

TEST_CASE ("Dry / Wet et Output : 64 à 72 px, même taille en fenêtre compacte (v12 §2.3)", "[ui]")
{
    auto p = makeProcessor();
    std::unique_ptr<ChrysalisEditor> editor (dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive()));
    REQUIRE (editor != nullptr);

    auto check = [&]
    {
        int found = 0;

        // L'interface vit dans le conteneur mis à l'échelle (Suite 4) : tailles en pixels de base.
        for (auto* child : editor->getContent().getChildren())
            if (auto* slider = dynamic_cast<juce::Slider*> (child))
                if (slider->getTooltip().startsWith ("Dry / Wet") || slider->getTooltip() == "Output level")
                {
                    ++found;
                    CHECK (slider->getWidth() >= 64);
                    CHECK (slider->getWidth() <= 72);
                    CHECK (editor->getContent().getLocalBounds().contains (slider->getBounds()));
                }

        CHECK (found == 2);
    };

    check();
    editor->setFlowerHidden (true, false);
    check();
}

TEST_CASE ("Règle « vue simple » (v12 §5) : 1 bouton de mode, 1 à 3 knobs, pas de Mix sur l'écran principal ; Hyper Chorus 2 knobs au plus", "[ui]")
{
    auto p = makeProcessor();

    for (int i = 0; i < (int) p->getRack().getModules().size(); ++i)
        p->setModuleVisible (i, true);  // une bande par effet
    std::unique_ptr<ChrysalisEditor> editor (dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive()));
    REQUIRE (editor != nullptr);

    for (const auto& module : p->getRack().getModules())
    {
        const auto& info = module->getInfo();
        INFO (info.name);
        CHECK_FALSE (info.macroParamId.endsWith ("_mix"));

        if (info.featured)
            continue;  // Mutation : panneau à part sous la fleur, pas de bande

        juce::Component* strip = nullptr;
        std::function<juce::Component* (juce::Component&)> find = [&] (juce::Component& c) -> juce::Component*
        {
            if (dynamic_cast<EffectStrip*> (&c) != nullptr && c.getComponentID() == info.id)
                return &c;

            for (auto* child : c.getChildren())
                if (auto* hit = find (*child))
                    return hit;

            return nullptr;
        };
        strip = find (*editor);
        REQUIRE (strip != nullptr);

        int knobs = 0, modeButtons = 0;

        for (auto* child : strip->getChildren())
        {
            knobs += dynamic_cast<juce::Slider*> (child) != nullptr ? 1 : 0;
            modeButtons += dynamic_cast<ModeCycleButton*> (child) != nullptr ? 1 : 0;
        }

        CHECK (knobs >= 1);
        CHECK (knobs <= (info.id == "chorus" ? 2 : 3));
        CHECK (modeButtons <= 1);
    }
}

TEST_CASE ("Advanced en colonnes (v12 §3) : ordre de gauche à droite = ordre audio, glisser-déposer, fleur arrêtée", "[ui][advanced]")
{
    auto p = makeProcessor();
    loadPreset (*p, "Midnight Bloom");

    for (int i = 0; i < (int) p->getRack().getModules().size(); ++i)
        p->setModuleVisible (i, true);

    std::unique_ptr<ChrysalisEditor> editor (dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive()));
    REQUIRE (editor != nullptr);
    editor->setAdvanced (true);
    editor->advanceAnimation (0.1f);

    // La fleur est arrêtée (masquée) ; les colonnes prennent la largeur de la fenêtre.
    CHECK_FALSE (editor->getFlowerComponent().isVisible());
    CHECK (editor->getAdvancedViewport().getWidth() > ChrysalisEditor::fullWidth - 60);

    // Position x de chaque panneau dans la liste des colonnes.
    auto columnX = [&]
    {
        std::map<juce::String, int> xs;
        std::function<void (juce::Component&)> collect = [&] (juce::Component& c)
        {
            if (dynamic_cast<ModulePanel*> (&c) != nullptr)
                xs[c.getComponentID()] = editor->getAdvancedViewport().getViewedComponent()->getLocalPoint (&c, juce::Point<int>()).x;

            for (auto* child : c.getChildren())
                collect (*child);
        };
        collect (*editor->getAdvancedViewport().getViewedComponent());
        return xs;
    };

    auto checkOrder = [&]
    {
        const auto xs = columnX();
        int previous = -1;

        for (auto index : p->getRack().getOrder())
        {
            const auto& id = p->getRack().getModules()[(size_t) index]->getInfo().id;
            INFO (id);
            REQUIRE (xs.count (id) == 1);
            CHECK (xs.at (id) > previous);
            previous = xs.at (id);
        }
    };

    checkOrder();

    // Glisser la première colonne (sa poignée) au-delà de la deuxième : l'ordre audio change, les colonnes suivent.
    const auto orderBefore = p->getRack().getOrder();
    const auto first = orderBefore[0];
    ModulePanel* panel = nullptr;
    std::function<void (juce::Component&)> find = [&] (juce::Component& c)
    {
        if (auto* m = dynamic_cast<ModulePanel*> (&c); m != nullptr && c.getComponentID() == p->getRack().getModules()[(size_t) first]->getInfo().id)
            panel = m;

        for (auto* child : c.getChildren())
            find (*child);
    };
    find (*editor);
    REQUIRE (panel != nullptr);

    auto& handle = panel->getHandle();
    auto eventAt = [&] (juce::Point<float> inHandle)
    {
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), inHandle, {}, juce::MouseInputSource::defaultPressure,
                                 0.0f, 0.0f, 0.0f, 0.0f, &handle, &handle, juce::Time::getCurrentTime(), {}, juce::Time::getCurrentTime(), 1, false);
    };
    REQUIRE (handle.onDragStart != nullptr);
    handle.onDragStart (eventAt ({ 2.0f, 2.0f }));
    handle.onDrag (eventAt ({ 2.0f + 0.8f * AdvancedColumns::columnWidth, 2.0f }));
    handle.onDragEnd (eventAt ({ 2.0f + 0.8f * AdvancedColumns::columnWidth, 2.0f }));

    const auto orderAfter = p->getRack().getOrder();
    juce::String trace;

    for (auto i : orderBefore) trace << i << " ";
    trace << "-> ";
    for (auto i : orderAfter) trace << i << " ";
    INFO (trace);
    CHECK (orderAfter != orderBefore);
    CHECK (orderAfter[1] == first);
    editor->advanceAnimation (0.3f);
    checkOrder();

    // Sortir d'Advanced : la fleur revient.
    editor->setAdvanced (false);
    CHECK (editor->getFlowerComponent().isVisible());
    p->editorBeingDeleted (editor.get());
}

TEST_CASE ("Fleurs de plusieurs instances : budget d'images partagé, même dessin (Q4)", "[ui][flower]")
{
    CHECK (FlowerView::frameIntervalFor (1) == 1.0f / 30.0f);
    CHECK (FlowerView::frameIntervalFor (2) == 1.0f / 30.0f);
    CHECK (FlowerView::frameIntervalFor (3) == 1.0f / 15.0f);
    CHECK (FlowerView::frameIntervalFor (6) == 1.0f / 10.0f);

    const auto before = FlowerView::getVisibleFlowerCount();
    std::vector<std::unique_ptr<ChrysalisProcessor>> processors;
    std::vector<std::unique_ptr<juce::AudioProcessorEditor>> editors;

    for (int i = 0; i < 5; ++i)
    {
        processors.push_back (makeProcessor());
        editors.emplace_back (processors.back()->createEditorAndMakeActive());
        dynamic_cast<ChrysalisEditor&> (*editors.back()).setFlowerHidden (false, false);
    }

    CHECK (FlowerView::getVisibleFlowerCount() == before + 5);

    // Masquer une fleur la retire du compte ; fermer les fenêtres aussi.
    dynamic_cast<ChrysalisEditor&> (*editors.front()).setFlowerHidden (true, false);
    CHECK (FlowerView::getVisibleFlowerCount() == before + 4);

    for (size_t i = 0; i < editors.size(); ++i)
    {
        processors[i]->editorBeingDeleted (editors[i].get());
        editors[i].reset();
    }

    CHECK (FlowerView::getVisibleFlowerCount() == before);
}

TEST_CASE ("Ergonomie (Q6) : Ctrl + glisser fin sur tous les knobs, molette sur le nom du preset", "[ui][ergonomie]")
{
    auto p = makeProcessor();
    std::unique_ptr<ChrysalisEditor> editor (dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive()));
    REQUIRE (editor != nullptr);
    editor->setVisible (true);

    // Tous les knobs (macros, Dry / Wet, Output, réglages avancés) : Ctrl passe en réglage fin, double-clic = défaut.
    int knobs = 0;
    std::function<void (juce::Component&)> visit = [&] (juce::Component& c)
    {
        if (auto* slider = dynamic_cast<juce::Slider*> (&c); slider != nullptr && slider->isRotary())
        {
            ++knobs;
            CHECK (slider->getVelocityModeIsSwappable());
            CHECK (slider->getVelocitySensitivity() < 0.5);
            CHECK (slider->isDoubleClickReturnEnabled());
        }

        for (auto* child : c.getChildren())
            visit (*child);
    };
    visit (*editor);
    CHECK (knobs > 20);

    // Molette vers le bas sur la capsule du preset : preset suivant ; vers le haut : précédent.
    loadPreset (*p, "Glass Iris");
    const auto start = p->getPresets().getCurrentIndex();
    auto& bar = editor->getTopBar();
    const auto centre = editor->getLocalPoint (&bar, bar.getPresetBoxBounds().getCentre());
    wheelAt (*editor, centre, -0.2f);
    CHECK (p->getPresets().getCurrentIndex() == start + 1);
    wheelAt (*editor, centre, 0.2f);
    CHECK (p->getPresets().getCurrentIndex() == start);

    p->editorBeingDeleted (editor.get());
}

TEST_CASE ("Taille de la fenêtre : 75 à 200 %, rapport fixe, interface identique en pixels de base (Suite 4)", "[ui]")
{
    auto p = makeProcessor();
    std::unique_ptr<ChrysalisEditor> editor (dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive()));
    REQUIRE (editor != nullptr);
    const auto before = editor->getUiScale();

    editor->setUiScale (1.0f);
    const auto baseWidth = editor->getWidth(), baseHeight = editor->getHeight();
    const auto topBarBounds = editor->getTopBar().getBounds();

    for (const auto scale : { 0.75f, 1.5f, 2.0f })
    {
        editor->setUiScale (scale);
        INFO ("échelle " << scale);
        CHECK (editor->getWidth() == juce::roundToInt ((float) baseWidth * scale));
        CHECK (editor->getHeight() == juce::roundToInt ((float) baseHeight * scale));
        CHECK (editor->getContent().getWidth() == baseWidth);           // mise en page inchangée...
        CHECK (editor->getTopBar().getBounds() == topBarBounds);
        CHECK (editor->getContent().getTransform().mat00 == scale);     // ... agrandie d'un bloc
    }

    // Bornes : jamais sous 75 % ni au-dessus de 200 %. Le coin (taille posée de l'extérieur) suit la même règle.
    editor->setUiScale (5.0f);
    CHECK (editor->getUiScale() == ChrysalisEditor::maxScale);
    editor->setSize (juce::roundToInt ((float) baseWidth * 1.25f), juce::roundToInt ((float) baseHeight * 1.25f));
    CHECK (std::abs (editor->getUiScale() - 1.25f) < 0.01f);

    // Fleur masquée : la fenêtre compacte garde l'échelle.
    editor->setUiScale (1.5f);
    editor->setFlowerHidden (true, false);
    CHECK (editor->getWidth() == juce::roundToInt ((float) ChrysalisEditor::compactWidth * 1.5f));
    CHECK (std::abs (editor->getUiScale() - 1.5f) < 0.001f);
    editor->setFlowerHidden (false, false);

    editor->setUiScale (before);  // préférence remise comme avant le test
    p->editorBeingDeleted (editor.get());
}

TEST_CASE ("Taille de la fenêtre : captures à 75 % et 150 %", "[.scale]")
{
    auto p = makeProcessor();
    std::unique_ptr<ChrysalisEditor> editor (dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive()));
    REQUIRE (editor != nullptr);
    const auto before = editor->getUiScale();

    for (const auto scale : { 0.75f, 1.5f })
    {
        editor->setUiScale (scale);
        const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                              .getChildFile ("chrysalis-scale-" + juce::String (juce::roundToInt (scale * 100)) + ".png");
        file.deleteFile();
        juce::FileOutputStream out (file);
        REQUIRE (juce::PNGImageFormat().writeImageToStream (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f), out));
        WARN ("Capture : " << file.getFullPathName().toStdString());
    }

    editor->setUiScale (before);
    p->editorBeingDeleted (editor.get());
}

TEST_CASE ("Image figée de la fleur : PNG haute définition, dessin inchangé (Suite 8)", "[ui]")
{
    auto p = makeProcessor();
    loadPreset (*p, "Midnight Bloom");
    std::unique_ptr<ChrysalisEditor> editor (dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive()));
    REQUIRE (editor != nullptr);

    const auto& flower = editor->getFlowerComponent();
    const auto image = editor->renderFlowerImage (3.0f);
    CHECK (image.getWidth() == flower.getWidth() * 3);
    CHECK (image.getHeight() == flower.getHeight() * 3);

    // Pas une image vide : des pixels clairs (la fleur) sur le fond sombre.
    int bright = 0;

    for (int y = 0; y < image.getHeight(); y += 7)
        for (int x = 0; x < image.getWidth(); x += 7)
            bright += image.getPixelAt (x, y).getBrightness() > 0.4f ? 1 : 0;

    CHECK (bright > 50);

    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("chrysalis-fables-export.png");
    REQUIRE (editor->writeFlowerImage (file));
    CHECK (file.getSize() > 10000);
    p->editorBeingDeleted (editor.get());
}

TEST_CASE ("Advanced pleine largeur : colonnes réparties, pas de vide à gauche (v14 A)", "[ui]")
{
    const auto folder = juce::File (__FILE__).getParentDirectory().getParentDirectory().getChildFile ("docs/audit");
    const bool writeCaptures = juce::SystemStats::getEnvironmentVariable ("CHRYSALIS_AUDIT_CAPTURES", {}).isNotEmpty();

    if (writeCaptures)
        folder.createDirectory();

    for (const auto count : { 4, 8, 17 })
        for (const auto scale : { 0.75f, 1.0f, 2.0f })
            for (const auto narrow : { false, true })
            {
                auto p = makeProcessor();
                const auto numModules = (int) p->getRack().getModules().size();

                for (int m = 0; m < numModules; ++m)
                    p->setModuleVisible (m, m < count);

                std::unique_ptr<ChrysalisEditor> editor (dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive()));
                REQUIRE (editor != nullptr);
                const auto before = editor->getUiScale();
                editor->setUiScale (scale);
                editor->setFlowerHidden (narrow, false);
                editor->setAdvanced (true);

                auto& viewport = editor->getAdvancedViewport();
                const auto margin = 12;
                INFO (count << " modules, " << scale * 100.0f << " %, " << (narrow ? "étroite" : "large")
                            << " : zone " << viewport.getBounds().toString() << ", colonnes de " << editor->getAdvancedColumnWidth());

                // La zone des colonnes part du bord gauche de la fenêtre (sous la barre du haut)...
                CHECK (viewport.getX() <= margin);
                CHECK (viewport.getRight() >= editor->getContent().getWidth() - margin);

                // ... les colonnes commencent à gauche, jamais écrasées, et remplissent la largeur s'il y a la place.
                int left = std::numeric_limits<int>::max(), right = 0, shown = 0;

                for (auto* column : viewport.getViewedComponent()->getChildren())
                    if (column->isVisible() && column->getWidth() > 20)
                    {
                        left = juce::jmin (left, column->getX());
                        right = juce::jmax (right, column->getRight());
                        CHECK (column->getWidth() >= AdvancedColumns::columnWidth);
                        ++shown;
                    }

                const auto visible = p->getVisibleModules();
                CHECK (shown == (int) std::count (visible.begin(), visible.end(), true));  // Mutation toujours comprise
                CHECK (left <= margin);

                if (right <= viewport.getMaximumVisibleWidth())
                    CHECK (right >= viewport.getMaximumVisibleWidth() - margin);

                if (writeCaptures)
                {
                    const auto file = folder.getChildFile ("advanced-" + juce::String (count) + "-" + juce::String (juce::roundToInt (scale * 100))
                                                           + (narrow ? "-etroite" : "-large") + ".png");
                    file.deleteFile();
                    juce::FileOutputStream out (file);
                    // Captures ramenées à la taille de base (le dépôt reste léger).
                    REQUIRE (juce::PNGImageFormat().writeImageToStream (
                        editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f / scale), out));
                }

                editor->setUiScale (before);
                p->editorBeingDeleted (editor.get());
            }
}

