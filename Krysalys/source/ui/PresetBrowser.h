#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "fables/FablesTheme.h"

// Navigateur de presets (brief v12 §7.2) : DANS le plugin, par-dessus l'éditeur (comme PresetDialog).
// Recherche, filtre de source (tous, utilisateur, favoris, usine) et de type (Melody, Bass, Texture : catégorie
// ou tag), liste défilante : USER en tête (favoris d'abord), puis les presets d'usine rangés comme avant.
// Un clic charge le preset et laisse le navigateur ouvert (on écoute, on passe au suivant) ; Échap ou un clic à
// côté ferme ; flèches haut / bas = preset visible précédent / suivant, Entrée ferme.
class PresetBrowser : public juce::Component
{
public:
    struct Item
    {
        juce::String name, category;   // catégorie : Melody / Bass (vide pour Init)
        juce::StringArray tags;        // tags utilisateur (bass, melody, texture)
        bool user = false, favorite = false;
        int index = 0;                 // index dans la bibliothèque utilisateur ou dans les presets d'usine
        juce::String chain;            // effets du preset d'usine, dans l'ordre (« Chorus · Distortion ») : Q10
        bool flip = false;             // catégorie FLIP (v15) : usine, ou preset utilisateur rangé dans FLIP
        juce::String description;      // une ligne (FLIP), affichée à la place de la chaîne
    };

    // Couleur d'accent de la catégorie FLIP (en-tête, pastilles, filtre, bouton de la barre du haut).
    static juce::Colour flipAccent() { return Fables::flip; }

    enum class Source { all, user, favorites, factory };

    std::function<void (const Item&)> onChosen;
    std::function<void (const Item&)> onFavoriteToggled;
    std::function<void (juce::Rectangle<int> screenArea)> onManage;  // menu de gestion sous le bouton
    std::function<void()> onSave;
    std::function<void (bool still)> onStillChanged;
    std::function<void (juce::Rectangle<int> screenArea)> onOptions;  // menu des options sous le bouton (Q8)

    PresetBrowser()
    {
        setWantsKeyboardFocus (true);
        search.setFont (Fables::value (13.0f));
        search.setTextToShowWhenEmpty ("Search presets", Fables::inkMuted);
        search.setColour (juce::TextEditor::backgroundColourId, Fables::well);
        search.setColour (juce::TextEditor::textColourId, Fables::ink);
        search.setColour (juce::TextEditor::outlineColourId, Fables::inkOff);
        search.setColour (juce::TextEditor::focusedOutlineColourId, Fables::chorus);
        search.setColour (juce::CaretComponent::caretColourId, Fables::chorus);
        search.onTextChange = [this] { rebuildRows(); };
        search.onEscapeKey = [this] { close(); };
        search.onReturnKey = [this] { close(); };
        search.addKeyListener (&arrows);
        addAndMakeVisible (search);

        viewport.setViewedComponent (&list, false);
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollBarThickness (6);
        addAndMakeVisible (viewport);
    }

    void show (std::vector<Item> newItems, const juce::String& currentName, bool currentIsUser, bool fablesStill)
    {
        still = fablesStill;
        types = { "FLIP" };  // v15 : à l'ouverture, la catégorie FLIP est sélectionnée (un clic sur FLIP la retire)
        setItems (std::move (newItems), currentName, currentIsUser);
        setVisible (true);
        toFront (false);
        resized();
        scrollToCurrent();
        // L'éditeur coupe le clavier de tous ses éléments (FL garde la barre d'espace) : on le rend à la recherche.
        setWantsKeyboardFocus (true);
        search.setWantsKeyboardFocus (true);
        search.setMouseClickGrabsKeyboardFocus (true);
        search.grabKeyboardFocus();
    }

    ~PresetBrowser() override { search.removeKeyListener (&arrows); }

    bool canType() const { return search.getWantsKeyboardFocus(); }

    // Liste à jour (après une action de gestion) : garde la recherche, les filtres et le défilement.
    void setItems (std::vector<Item> newItems, const juce::String& currentName, bool currentIsUser)
    {
        items = std::move (newItems);
        current = currentName;
        currentUser = currentIsUser;
        rebuildRows();
    }

    void setCurrent (const juce::String& currentName, bool currentIsUser)
    {
        current = currentName;
        currentUser = currentIsUser;
        list.repaint();
    }

    // Fermé : le clavier retourne à l'hôte.
    void close()
    {
        if (hasKeyboardFocus (true))
            giveAwayKeyboardFocus();

        setVisible (false);
    }

    void setSearch (const juce::String& text) { search.setText (text, true); rebuildRows(); }
    void setSource (Source s) { source = s; rebuildRows(); }
    void toggleType (const juce::String& type)
    {
        if (types.contains (type))
            types.removeString (type);
        else
            types.add (type);

        rebuildRows();
    }

    // Presets visibles, dans l'ordre de la liste (tests, flèches).
    std::vector<Item> getVisibleItems() const
    {
        std::vector<Item> visible;

        for (const auto& r : rows)
            if (r.item >= 0)
                visible.push_back (items[(size_t) r.item]);

        return visible;
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.6f));
        const auto box = card.toFloat();
        g.setColour (Fables::panel);
        g.fillRoundedRectangle (box, 10.0f);
        g.setColour (Fables::inkOff);
        g.drawRoundedRectangle (box.reduced (0.5f), 10.0f, 1.0f);

        g.setColour (Fables::ink);
        g.setFont (Fables::title (15.0f));
        g.drawText ("PRESETS", headingArea, juce::Justification::centredLeft, false);

        for (int i = 0; i < (int) sourceNames().size(); ++i)
            drawPill (g, sourceBounds (i), sourceNames()[(size_t) i], (int) source == i);

        for (int i = 0; i < typeNames().size(); ++i)
            drawPill (g, typeBounds (i), typeNames()[i], types.contains (typeNames()[i]), typeNames()[i] == "FLIP" ? flipAccent() : Fables::chorus);

        for (int i = 0; i < (int) footerNames().size(); ++i)
            drawPill (g, footerBounds (i), footerNames()[(size_t) i], false);

        if (rows.empty())
        {
            g.setColour (Fables::inkMuted);
            g.setFont (Fables::label (12.0f));
            g.drawText ("No preset matches", viewport.getBounds(), juce::Justification::centred, false);
        }
    }

    void resized() override
    {
        card = getLocalBounds().withSizeKeepingCentre (juce::jmin (440, getWidth() - 24), juce::jmin (560, getHeight() - 24));
        auto area = card.reduced (18, 14);
        headingArea = area.removeFromTop (24);
        search.setBounds (area.removeFromTop (30));
        area.removeFromTop (10);
        sourceRow = area.removeFromTop (26);
        area.removeFromTop (6);
        typeRow = area.removeFromTop (26);
        area.removeFromTop (10);
        footerRow = area.removeFromBottom (30);
        area.removeFromBottom (10);
        viewport.setBounds (area);
        layoutList();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const auto p = e.getPosition();

        if (! card.contains (p))
            return close();

        for (int i = 0; i < (int) sourceNames().size(); ++i)
            if (sourceBounds (i).contains (p))
                setSource ((Source) i);

        for (int i = 0; i < typeNames().size(); ++i)
            if (typeBounds (i).contains (p))
                toggleType (typeNames()[i]);

        if (footerBounds (footerSave).contains (p) && onSave != nullptr)
            onSave();

        if (footerBounds (footerManage).contains (p) && onManage != nullptr)
            onManage (localAreaToGlobal (footerBounds (footerManage)));

        if (footerBounds (footerOptions).contains (p) && onOptions != nullptr)
            onOptions (localAreaToGlobal (footerBounds (footerOptions)));

        if (footerBounds (footerClose).contains (p))
            return close();

        repaint();
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey || key == juce::KeyPress::returnKey)
            close();
        else if (key == juce::KeyPress::upKey || key == juce::KeyPress::downKey)
            step (key == juce::KeyPress::upKey ? -1 : 1);
        else
            return false;

        return true;
    }

    // Flèches : preset visible précédent / suivant (la recherche garde le focus, on écoute en descendant la liste).
    void step (int delta)
    {
        const auto visible = getVisibleItems();

        if (visible.empty())
            return;

        int at = -1;

        for (int i = 0; i < (int) visible.size(); ++i)
            if (isCurrent (visible[(size_t) i]))
                at = i;

        const auto next = at < 0 ? (delta > 0 ? 0 : (int) visible.size() - 1)
                                  : juce::jlimit (0, (int) visible.size() - 1, at + delta);
        choose (visible[(size_t) next]);
        scrollToCurrent();
    }

    void choose (const Item& item)
    {
        if (onChosen != nullptr)
            onChosen (item);

        setCurrent (item.name, item.user);
    }

private:
    static constexpr int rowHeight = 26, headerHeight = 24;
    enum { footerSave, footerManage, footerOptions, footerClose };

    struct Row
    {
        juce::String header;  // ligne de titre de section si item < 0
        int item = -1;
    };

    static const std::vector<juce::String>& sourceNames()
    {
        static const std::vector<juce::String> names { "All", "User", juce::String (juce::CharPointer_UTF8 ("\xe2\x98\x85 Favorites")), "Factory" };
        return names;
    }

    static const juce::StringArray& typeNames()
    {
        static const juce::StringArray names { "FLIP", "Melody", "Bass", "Texture" };
        return names;
    }

    static const std::vector<juce::String>& footerNames()
    {
        static const std::vector<juce::String> names { "Save...", "Manage", "Options", "Close" };
        return names;
    }

    bool isCurrent (const Item& item) const { return item.user == currentUser && item.name == current; }

    bool matches (const Item& item) const
    {
        if ((source == Source::user && ! item.user) || (source == Source::factory && item.user)
            || (source == Source::favorites && ! item.favorite))
            return false;

        // Type : catégorie ou tag (« Bass » trouve la catégorie Bass et le tag bass).
        for (const auto& type : types)
            if (! (type == "FLIP" && item.flip) && ! item.category.equalsIgnoreCase (type) && ! item.tags.contains (type, true))
                return false;

        const auto query = search.getText().trim();

        if (query.isEmpty())
            return true;

        // Chaque mot doit se trouver dans le nom, la catégorie ou un tag.
        for (const auto& word : juce::StringArray::fromTokens (query, " ", ""))
            if (! item.name.containsIgnoreCase (word) && ! item.category.containsIgnoreCase (word)
                && ! item.tags.joinIntoString (" ").containsIgnoreCase (word) && ! item.chain.containsIgnoreCase (word)
                && ! item.description.containsIgnoreCase (word) && ! (item.flip && juce::String ("flip").containsIgnoreCase (word)))
                return false;

        return true;
    }

    void rebuildRows()
    {
        rows.clear();

        auto section = [this] (const juce::String& header, auto&& accept)
        {
            const auto first = rows.size();

            for (int pass = 0; pass < 2; ++pass)  // favoris d'abord
                for (int i = 0; i < (int) items.size(); ++i)
                    if (const auto& it = items[(size_t) i]; accept (it) && it.favorite == (pass == 0) && matches (it))
                        rows.push_back ({ {}, i });

            if (rows.size() > first)
                rows.insert (rows.begin() + (std::ptrdiff_t) first, Row { header, -1 });
        };

        // v15 : la section FLIP en premier (presets d'usine qui transforment la mélodie), avec leur nombre.
        const auto flipCount = (int) std::count_if (items.begin(), items.end(), [this] (const Item& it) { return ! it.user && it.flip && matches (it); });
        section ("FLIP  " + juce::String (flipCount), [] (const Item& it) { return ! it.user && it.flip; });
        section ("USER", [] (const Item& it) { return it.user; });
        section ("FACTORY", [] (const Item& it) { return ! it.user && ! it.flip && it.category.isEmpty(); });
        section ("MELODY", [] (const Item& it) { return ! it.user && ! it.flip && it.category == "Melody"; });
        section ("BASS", [] (const Item& it) { return ! it.user && it.category == "Bass"; });
        layoutList();
        repaint();
    }

    void layoutList()
    {
        int height = 0;

        for (const auto& r : rows)
            height += r.item < 0 ? headerHeight : rowHeight;

        list.setSize (juce::jmax (0, viewport.getMaximumVisibleWidth()), height);
        list.repaint();
    }

    void scrollToCurrent()
    {
        int y = 0;

        for (const auto& r : rows)
        {
            if (r.item >= 0 && isCurrent (items[(size_t) r.item]))
            {
                const auto top = viewport.getViewPositionY();

                if (y < top || y + rowHeight > top + viewport.getViewHeight())
                    viewport.setViewPosition (0, juce::jmax (0, y - viewport.getViewHeight() / 2));

                return;
            }

            y += r.item < 0 ? headerHeight : rowHeight;
        }
    }

    static void drawPill (juce::Graphics& g, juce::Rectangle<int> b, const juce::String& label, bool on,
                          juce::Colour accent = Fables::chorus)
    {
        const auto r = b.toFloat().reduced (0.5f);
        g.setColour (on ? accent.withAlpha (0.22f) : Fables::panelRaised);
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (on ? accent : Fables::inkOff);
        g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
        g.setColour (on ? Fables::ink : Fables::inkMuted);
        g.setFont (Fables::label (10.5f));
        g.drawText (label.toUpperCase(), b, juce::Justification::centred, false);
    }

    static juce::Rectangle<int> spread (juce::Rectangle<int> row, int index, int count, int maxWidth)
    {
        const auto width = juce::jmin (maxWidth, (row.getWidth() - 6 * (count - 1)) / juce::jmax (1, count));
        return { row.getX() + index * (width + 6), row.getY(), width, row.getHeight() };
    }

    juce::Rectangle<int> sourceBounds (int i) const { return spread (sourceRow, i, (int) sourceNames().size(), 110); }
    juce::Rectangle<int> typeBounds (int i) const { return spread (typeRow, i, typeNames().size(), 96); }
    juce::Rectangle<int> footerBounds (int i) const { return spread (footerRow, i, (int) footerNames().size(), 110); }

    // Liste dessinée d'un bloc (pas un composant par ligne) : rapide avec des centaines de presets.
    struct List : public juce::Component
    {
        explicit List (PresetBrowser& o) : owner (o) {}

        void paint (juce::Graphics& g) override
        {
            g.fillAll (Fables::panel);
            const auto clip = g.getClipBounds();
            int y = 0;

            for (const auto& r : owner.rows)
            {
                const auto h = r.item < 0 ? headerHeight : rowHeight;
                const juce::Rectangle<int> b (0, y, getWidth(), h);
                y += h;

                if (! b.intersects (clip))
                    continue;

                if (r.item < 0)
                {
                    // En-tête FLIP (v15) : couleur d'accent et trait lumineux, pour qu'on le voie en premier.
                    const auto isFlip = r.header.startsWith ("FLIP");
                    g.setColour (isFlip ? flipAccent() : Fables::inkMuted);
                    g.setFont (Fables::label (isFlip ? 11.0f : 10.0f));
                    g.drawText (r.header, b.withTrimmedLeft (8).withTrimmedTop (6), juce::Justification::centredLeft, false);

                    if (isFlip)
                    {
                        g.setColour (flipAccent().withAlpha (0.5f));
                        g.fillRect ((float) b.getX() + 8.0f, (float) b.getBottom() - 1.0f, (float) b.getWidth() - 16.0f, 1.0f);
                    }
                    continue;
                }

                const auto& it = owner.items[(size_t) r.item];
                const auto selected = owner.isCurrent (it);
                const auto hovered = b.contains (hover);

                if (selected || hovered)
                {
                    g.setColour (selected ? Fables::chorus.withAlpha (0.18f) : Fables::panelRaised);
                    g.fillRoundedRectangle (b.reduced (2, 1).toFloat(), 6.0f);
                }

                auto text = b.reduced (10, 0);

                if (it.user)
                {
                    const auto star = text.removeFromRight (22);
                    g.setColour (it.favorite ? Fables::distortion : Fables::inkOff);
                    g.setFont (Fables::label (13.0f));
                    g.drawText (juce::String (juce::CharPointer_UTF8 (it.favorite ? "\xe2\x98\x85" : "\xe2\x98\x86")), star,
                                juce::Justification::centred, false);
                }

                if (it.flip)
                {
                    // Pastille FLIP (v15) à la place de la catégorie.
                    const auto badge = text.removeFromRight (44).withSizeKeepingCentre (38, 15).toFloat();
                    g.setColour (flipAccent().withAlpha (0.18f));
                    g.fillRoundedRectangle (badge, 7.5f);
                    g.setColour (flipAccent());
                    g.drawRoundedRectangle (badge.reduced (0.5f), 7.5f, 1.0f);
                    g.setFont (Fables::label (9.0f));
                    g.drawText ("FLIP", badge, juce::Justification::centred, false);
                    text.removeFromRight (6);
                }
                else if (it.category.isNotEmpty())
                {
                    g.setColour (Fables::inkMuted);  // Q5 : texte d'information, pas un état éteint (contraste 6:1)
                    g.setFont (Fables::label (10.0f));
                    g.drawText (it.category.toUpperCase(), text.removeFromRight (64), juce::Justification::centredRight, false);
                }

                g.setColour (selected ? Fables::ink : Fables::inkMuted);
                g.setFont (Fables::value (13.0f));
                const auto nameWidth = juce::jmin (text.getWidth(), juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), it.name) + 4);
                g.drawText (it.name, text.removeFromLeft (nameWidth), juce::Justification::centredLeft, true);

                // Chaîne d'effets à la suite du nom (Q10) : on sait ce que fait le preset sans le charger.
                // FLIP : la description d'une ligne (ce qu'on va entendre) remplace la chaîne d'effets.
                const auto subtitle = it.description.isNotEmpty() ? it.description : it.chain;

                if (subtitle.isNotEmpty() && text.getWidth() > 40)
                {
                    g.setColour (Fables::inkMuted.withAlpha (0.7f));
                    g.setFont (Fables::label (10.0f));
                    g.drawText (subtitle, text.withTrimmedLeft (10), juce::Justification::centredLeft, true);
                }
            }
        }

        int rowAt (juce::Point<int> p, bool& onStar) const
        {
            int y = 0;

            for (const auto& r : owner.rows)
            {
                const auto h = r.item < 0 ? headerHeight : rowHeight;

                if (p.y >= y && p.y < y + h)
                {
                    onStar = r.item >= 0 && owner.items[(size_t) r.item].user && p.x >= getWidth() - 32;
                    return r.item;
                }

                y += h;
            }

            return -1;
        }

        void mouseMove (const juce::MouseEvent& e) override { hover = e.getPosition(); repaint(); }
        void mouseExit (const juce::MouseEvent&) override { hover = { -1, -1 }; repaint(); }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.mouseWasDraggedSinceMouseDown())
                return;

            bool onStar = false;
            const auto index = rowAt (e.getPosition(), onStar);

            if (index < 0)
                return;

            const auto item = owner.items[(size_t) index];

            if (onStar)
            {
                if (owner.onFavoriteToggled != nullptr)
                    owner.onFavoriteToggled (item);
            }
            else
            {
                owner.choose (item);
            }
        }

        PresetBrowser& owner;
        juce::Point<int> hover { -1, -1 };
    };

    // Flèches haut / bas captées avant le champ de recherche (qui s'en servirait pour déplacer le curseur).
    struct Arrows : public juce::KeyListener
    {
        explicit Arrows (PresetBrowser& o) : owner (o) {}

        bool keyPressed (const juce::KeyPress& key, juce::Component*) override
        {
            if (key != juce::KeyPress::upKey && key != juce::KeyPress::downKey)
                return false;

            owner.step (key == juce::KeyPress::upKey ? -1 : 1);
            return true;
        }

        PresetBrowser& owner;
    };

    std::vector<Item> items;
    std::vector<Row> rows;
    juce::String current;
    bool currentUser = false, still = false;
    Source source = Source::all;
    juce::StringArray types;

    juce::TextEditor search;
    juce::Viewport viewport;
    List list { *this };
    Arrows arrows { *this };
    juce::Rectangle<int> card, headingArea, sourceRow, typeRow, footerRow;
};
