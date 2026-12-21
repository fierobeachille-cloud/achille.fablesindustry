#include "GuideOverlay.h"
#include "fables/FablesTheme.h"

#include "Glyphs.h"

#include <map>

namespace
{
    constexpr float pi = juce::MathConstants<float>::pi;
    constexpr float twoPi = juce::MathConstants<float>::twoPi;

    // Textes de chaque effet : très courts, en anglais. Les modes suivent l'ordre du module.
    struct Card
    {
        const char* useFor;
        const char* watchOut;
        const char* bestPlace;
        std::vector<const char*> modes;  // 2 ou 3 mots par mode
        const char* modesTitle = "MODES";
        const char* mainScreen = nullptr;  // ce que montre la bande, si ce ne sont pas les modes (ex. HalfTime)
    };

    const Card* cardFor (const juce::String& id)
    {
        static const std::map<juce::String, Card> cards {
            { "chorus", { "Pads, keys, plucks that need width", "Too much mix = thin in mono", "After distortion, before EQ",
                          { "soft and natural", "big stereo", "dense ensemble" } } },
            { "phaser", { "Movement on chords and leads", "High feedback = whistling", "Early in the chain",
                          { "warm classic", "fluid and wide", "intense, almost vocal" } } },
            { "eq", { "Shaping the tone fast", "Boosting lows eats headroom", "First to clean, last to polish",
                      { "warm and muffled", "round lows", "crisp highs", "open top", "huge lows and highs" } } },
            { "dist", { "Grit, presence, bass weight", "High heat = loud and harsh", "Early, before modulation",
                        { "gentle warmth", "tube colour", "rich drive", "edgy clip", "glassy fold", "full crunch" } } },
            { "halftime", { "Breakdowns, drops, transitions", "Long loops lag behind the beat", "First, so others colour it",
                            { "slower, octave down", "slower, same pitch", "smooth, clean", "dark and saturated",
                              "big grainy chunks", "4X, very heavy", "wobbly speed", "turntable stop" },
                            "CHARACTERS (WRENCH)", "Loop + T (triplet), 2X / 4X, Color knob" } },
            { "delay", { "Space on leads, vocals, snares", "Long repeats blur fast notes", "Last, after the colour",
                         { "clean repeats", "warm tape repeats", "three tape heads", "dark analog chip", "echoes in a cloud" },
                         "MODES", "Time + T / D, Amount, MONO / STEREO / PING PONG, DUCK" } },
            { "reverb", { "Depth on pads, keys, vocals", "Long tails blur the low end", "Last, after the delay",
                          { "big and smooth", "small and close", "bright and dense", "endless wash", "octave halo",
                            "dark and wobbly", "70s studio plate", "80s digital hall", "endless soft cloud" },
                          "MODES", "Modes, Size knob (Freeze: wrench)" } },
            { "stereo", { "Wider leads, tighter basses", "Wide lows sound weak on phones", "Last, after the space",
                          { "as it is", "wider", "very wide", "narrower", "lows centred", "wide highs" },
                          "MODES", "Modes, Width knob (left = mono)" } },
            { "pumper", { "Sidechain feel on pads, basses, chords", "Deep pumping can hide the attack", "Last, so the space pumps too",
                          { "classic sidechain", "soft breathing", "short and hard", "gentle glue", "on / off chop" },
                          "MODES", "Modes, Rate (1/16 to 1 bar), Pump knob" } },
            { "flanger", { "Jet sweeps on leads, pads, drums", "High resonance = whistle", "After distortion, before space",
                           { "smooth and fluid", "deep jet sweep", "metal ring" },
                           "MODES", "Modes, Amount knob" } },
            { "modulation", { "Movement on keys, pads, guitars", "Fast deep tremolo = choppy", "Anywhere ; pan last",
                              { "volume wave", "rhythmic gate", "pitch wobble", "slow seasick", "left right", "random drift" },
                              "MODES", "Modes, Rate (1/16 to 1 bar), Depth knob" } },
            { "doubler", { "Thicker leads, vocals, synths", "Too much on bass = blurry lows", "Early, before the space",
                           { "two takes", "close and tight", "wide stereo", "four takes", "dark tape" },
                           "MODES", "Modes, Thick knob" } },
            { "bitcrusher", { "Retro grit on leads, drums, basses", "Very low bits = harsh noise", "Early, so the space smooths it",
                              { "12-bit sampler", "8-bit chip", "game console", "low resolution", "broken digital" },
                              "MODES", "Modes, Crush knob" } },
            { "lofi", { "Old records, tapes, radios", "Lots of wow = out of tune", "Last, like the old medium",
                        { "light dust", "vinyl crackle", "worn cassette", "small radio", "broken tape" },
                        "MODES", "Modes, Wear knob" } },
            { "reverse", { "Swells, transitions, ear candy", "Long segments lag behind the beat", "Early, before the space",
                           { "one beat back", "rising swell", "a whole bar", "fast stutter", "triplet flips" },
                           "MODES", "Modes, Length (1/16 to 2 bars) + T, Swell knob" } },
            { "pitch", { "Octaves, harmonies, subs", "Big shifts sound grainy", "Early, before the space",
                         { "octave above", "octave below", "fifth above", "fourth below", "two octaves down" },
                         "MODES", "Modes, Spread knob" } },
            { "granular", { "Clouds, textures, glitchy pads", "Lots of chaos = random notes", "Before the space, after the colour",
                            { "soft cloud", "octave sparkle", "slow texture", "broken pieces", "fine dust" },
                            "MODES", "Modes, Chaos knob (Freeze: wrench)" } },
            { "mutation", { "Beats and loops that slowly evolve", "Plays the last bar: one bar of delay at first", "Early, before the space",
                            { "slow evolution", "changes every bar", "eighth notes", "frozen genome" },
                            "CHARACTERS (wrench)", "Evolve (off to 8 bars), Mutate knob, GENE" } },
            { "scatter", { "Cut-up beats, chopped loops, new grooves", "Plays the last bar: one bar of delay at first", "Early, before the space",
                           { "shuffled 1/16", "fast repeats", "sparse with rests", "with glitches" },
                           "CHARACTERS (wrench)", "Step + T, Amount knob, RANDOMIZE, CHAOS" } },
        };

        const auto it = cards.find (id);
        return it != cards.end() ? &it->second : nullptr;
    }

    void frame (juce::Graphics& g, juce::Rectangle<float> box, juce::Colour colour)
    {
        g.setColour (Theme::background);
        g.fillRoundedRectangle (box, 6.0f);
        g.setColour (colour.withAlpha (0.35f));
        g.drawRoundedRectangle (box.reduced (0.5f), 6.0f, 1.0f);
    }

    juce::Path wave (juce::Rectangle<float> area, float cycles, float amplitude, float phase,
                     const std::function<float (float)>& shape = {})
    {
        juce::Path p;

        for (int i = 0; i <= 120; ++i)
        {
            const auto t = (float) i / 120.0f;
            auto v = std::sin (twoPi * cycles * t + phase);

            if (shape)
                v = shape (v);

            const juce::Point<float> point (area.getX() + t * area.getWidth(), area.getCentreY() - v * amplitude * area.getHeight() * 0.5f);

            if (i == 0)
                p.startNewSubPath (point);
            else
                p.lineTo (point);
        }

        return p;
    }

    void stroke (juce::Graphics& g, const juce::Path& p, juce::Colour colour, float width = 1.8f)
    {
        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void arrow (juce::Graphics& g, juce::Point<float> from, juce::Point<float> to, juce::Colour colour)
    {
        juce::Path p;
        p.addArrow ({ from, to }, 1.6f, 8.0f, 7.0f);
        g.setColour (colour);
        g.fillPath (p);
    }

    // Mini-schéma de ce que l'effet fait au son.
    void drawSchema (juce::Graphics& g, const juce::String& id, juce::Rectangle<float> area, juce::Colour colour)
    {
        auto inner = area.reduced (14.0f, 12.0f);
        const auto dim = Theme::textDim.withAlpha (0.8f);

        if (id == "chorus")
        {
            // Copies décalées qui dédoublent l'onde.
            for (int i = 0; i < 4; ++i)
                stroke (g, wave (inner, 2.0f, 0.8f - 0.08f * (float) i, 0.35f * (float) i), colour.withAlpha (1.0f - 0.2f * (float) i), 1.6f);
        }
        else if (id == "phaser")
        {
            // Spectre plat creusé de trois encoches qui glissent.
            juce::Path p;

            for (int i = 0; i <= 160; ++i)
            {
                const auto t = (float) i / 160.0f;
                auto dip = 0.0f;

                for (const auto centre : { 0.25f, 0.5f, 0.75f })
                    dip = juce::jmax (dip, std::exp (-juce::square ((t - centre) / 0.035f)));

                const juce::Point<float> point (inner.getX() + t * inner.getWidth(), inner.getY() + inner.getHeight() * (0.3f + 0.6f * dip));
                i == 0 ? p.startNewSubPath (point) : p.lineTo (point);
            }

            stroke (g, p, colour);

            for (const auto centre : { 0.25f, 0.5f, 0.75f })
            {
                const auto x = inner.getX() + centre * inner.getWidth();
                arrow (g, { x + 4.0f, inner.getBottom() - 2.0f }, { x + 22.0f, inner.getBottom() - 2.0f }, dim);
            }
        }
        else if (id == "eq")
        {
            // Courbe d'égalisation : graves relevés, médiums creusés, aigus en pente.
            juce::Path p;

            for (int i = 0; i <= 160; ++i)
            {
                const auto t = (float) i / 160.0f;
                const auto low = 0.35f / (1.0f + std::exp ((t - 0.2f) * 25.0f));
                const auto mid = -0.25f * std::exp (-juce::square ((t - 0.5f) / 0.1f));
                const auto high = 0.3f / (1.0f + std::exp (-(t - 0.8f) * 25.0f));
                const juce::Point<float> point (inner.getX() + t * inner.getWidth(), inner.getCentreY() - (low + mid + high) * inner.getHeight());
                i == 0 ? p.startNewSubPath (point) : p.lineTo (point);
            }

            g.setColour (Theme::grid.brighter (0.4f));
            g.drawHorizontalLine (juce::roundToInt (inner.getCentreY()), inner.getX(), inner.getRight());
            stroke (g, p, colour, 2.2f);
        }
        else if (id == "dist")
        {
            // Onde pure -> arrondie -> écrêtée.
            auto third = inner.getWidth() / 3.0f;
            auto a = inner.withWidth (third - 14.0f);
            auto b = a.translated (third, 0.0f);
            auto c = b.translated (third, 0.0f);
            stroke (g, wave (a, 1.0f, 0.8f, 0.0f), dim);
            stroke (g, wave (b, 1.0f, 0.9f, 0.0f, [] (float v) { return std::tanh (2.2f * v) / std::tanh (2.2f); }), colour.withAlpha (0.8f));
            stroke (g, wave (c, 1.0f, 0.9f, 0.0f, [] (float v) { return juce::jlimit (-0.55f, 0.55f, 1.6f * v) / 0.55f; }), colour);
            arrow (g, { a.getRight() + 1.0f, a.getCentreY() }, { b.getX() - 1.0f, b.getCentreY() }, dim);
            arrow (g, { b.getRight() + 1.0f, b.getCentreY() }, { c.getX() - 1.0f, c.getCentreY() }, dim);
        }
        else if (id == "halftime")
        {
            // Un segment court, puis le même étiré sur deux fois plus de temps (plus grave).
            auto top = inner.removeFromTop (inner.getHeight() * 0.45f);
            auto bottom = inner.withTrimmedTop (4.0f);
            stroke (g, wave (top.withWidth (top.getWidth() * 0.5f), 3.0f, 0.8f, 0.0f), dim);
            stroke (g, wave (bottom, 3.0f, 0.8f, 0.0f), colour, 2.0f);
            arrow (g, { top.getX() + top.getWidth() * 0.52f, top.getCentreY() }, { top.getRight() - 4.0f, top.getCentreY() }, colour.withAlpha (0.7f));
        }
        else if (id == "delay")
        {
            // Une note, puis ses échos de plus en plus faibles, régulièrement espacés.
            const auto step = inner.getWidth() / 5.0f;

            for (int i = 0; i < 5; ++i)
            {
                const auto height = inner.getHeight() * 0.9f * std::pow (0.6f, (float) i);
                const auto x = inner.getX() + step * (float) i + 6.0f;
                g.setColour (i == 0 ? dim : colour.withAlpha (1.0f - 0.15f * (float) i));
                g.fillRoundedRectangle (x, inner.getBottom() - height, 6.0f, height, 3.0f);
            }

            for (int i = 1; i < 4; ++i)
            {
                const auto x = inner.getX() + step * (float) i;
                arrow (g, { x - step + 16.0f, inner.getY() + 4.0f }, { x + 2.0f, inner.getY() + 4.0f }, dim);
            }
        }
        else if (id == "reverb")
        {
            // Une note, puis une queue dense qui s'éteint en douceur (plein de petits reflets).
            const auto noteWidth = 6.0f;
            g.setColour (dim);
            g.fillRoundedRectangle (inner.getX() + 6.0f, inner.getY() + inner.getHeight() * 0.1f, noteWidth, inner.getHeight() * 0.9f, 3.0f);

            const auto start = inner.getX() + 22.0f;
            const auto width = inner.getRight() - start;
            juce::Random random (7);
            juce::Path envelope;

            for (int i = 0; i <= 90; ++i)
            {
                const auto t = (float) i / 90.0f;
                const auto level = std::exp (-3.2f * t) * (1.0f - std::exp (-40.0f * t));
                const auto x = start + t * width;
                const auto height = inner.getHeight() * 0.85f * level * (0.55f + 0.45f * random.nextFloat());
                g.setColour (colour.withAlpha (0.35f + 0.5f * level));
                g.fillRect (x, inner.getBottom() - height, 1.6f, height);

                const juce::Point<float> point (x, inner.getBottom() - inner.getHeight() * 0.85f * level);
                i == 0 ? envelope.startNewSubPath (point) : envelope.lineTo (point);
            }

            stroke (g, envelope, colour, 1.4f);
        }
        else if (id == "mutation")
        {
            // Deux générations : la même rangée de pas, un seul pas a muté (flèche), le reste est hérité.
            const auto count = 8;
            const auto w = inner.getWidth() / (float) count;
            const int first[] { 0, 1, 0, 0, 2, 0, 1, 0 };
            const int second[] { 0, 1, 0, 1, 2, 0, 1, 0 };

            for (int row = 0; row < 2; ++row)
                for (int i = 0; i < count; ++i)
                {
                    const auto gene = row == 0 ? first[i] : second[i];
                    const auto cell = juce::Rectangle<float> (inner.getX() + (float) i * w, inner.getY() + 6.0f + (float) row * 26.0f, w, 16.0f).reduced (2.0f, 0.0f);
                    g.setColour (gene == 0 ? dim.withAlpha (0.5f) : gene == 1 ? colour : colour.withAlpha (0.55f));
                    g.fillRoundedRectangle (cell, 3.0f);
                }

            arrow (g, { inner.getX() + 3.5f * w, inner.getY() + 24.0f }, { inner.getX() + 3.5f * w, inner.getY() + 30.0f }, colour);
        }
        else if (id == "scatter")
        {
            // Une rangée de tranches : la plupart à leur place, quelques-unes déplacées (couleur), une en silence.
            const auto count = 8;
            const auto w = inner.getWidth() / (float) count;
            const int moved[] { 0, 1, 0, 0, 1, 2, 0, 1 };

            for (int i = 0; i < count; ++i)
            {
                const auto cell = juce::Rectangle<float> (inner.getX() + (float) i * w, inner.getCentreY() - 10.0f, w, 20.0f).reduced (2.0f, 0.0f);

                if (moved[i] == 2)
                {
                    g.setColour (dim);
                    g.drawRoundedRectangle (cell, 3.0f, 1.0f);
                    continue;
                }

                g.setColour (moved[i] == 1 ? colour : dim.withAlpha (0.5f));
                g.fillRoundedRectangle (cell, 3.0f);
            }

            arrow (g, { inner.getX() + 4.5f * w, inner.getY() + 6.0f }, { inner.getX() + 1.5f * w, inner.getY() + 6.0f }, colour);
        }
        else if (id == "stereo")
        {
            // Une source au centre qui s'ouvre vers la gauche et la droite ; les graves restent au centre.
            const auto centre = inner.getCentre();
            g.setColour (dim);
            g.fillEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre (centre));

            for (int i = 1; i <= 3; ++i)
            {
                const auto offset = inner.getWidth() * 0.13f * (float) i;
                const auto size = 12.0f - 2.0f * (float) i;
                g.setColour (colour.withAlpha (1.0f - 0.22f * (float) i));
                g.fillEllipse (juce::Rectangle<float> (size, size).withCentre ({ centre.x - offset, centre.y }));
                g.fillEllipse (juce::Rectangle<float> (size, size).withCentre ({ centre.x + offset, centre.y }));
            }

            arrow (g, { centre.x - 14.0f, inner.getY() + 4.0f }, { inner.getX() + 8.0f, inner.getY() + 4.0f }, dim);
            arrow (g, { centre.x + 14.0f, inner.getY() + 4.0f }, { inner.getRight() - 8.0f, inner.getY() + 4.0f }, dim);
            g.setColour (dim);
            g.fillRoundedRectangle (juce::Rectangle<float> (6.0f, inner.getHeight() * 0.35f).withCentre ({ centre.x, inner.getBottom() - inner.getHeight() * 0.18f }), 3.0f);
        }
        else
        {
            stroke (g, wave (inner, 2.0f, 0.8f, 0.0f), colour);
        }
    }

    // Petite icône : le même dessin, en plus petit.
    void drawIcon (juce::Graphics& g, const juce::String& id, juce::Rectangle<float> area, juce::Colour colour)
    {
        g.setColour (colour.withAlpha (0.15f));
        g.fillRoundedRectangle (area, 6.0f);
        drawSchema (g, id, area.reduced (-6.0f, -2.0f), colour);
    }
}

GuideOverlay::GuideOverlay (std::vector<Effect> effectList)
    : effects (std::move (effectList)),
      previousButton ("Previous page", [] { juce::Path p; p.startNewSubPath (0.62f, 0.15f); p.lineTo (0.32f, 0.5f); p.lineTo (0.62f, 0.85f); return p; }()),
      nextButton ("Next page", [] { juce::Path p; p.startNewSubPath (0.38f, 0.15f); p.lineTo (0.68f, 0.5f); p.lineTo (0.38f, 0.85f); return p; }())
{
    previousButton.onClick = [this] { showPage (page - 1); };
    nextButton.onClick = [this] { showPage (page + 1); };
    closeButton.onClick = [this] { if (onClose != nullptr) onClose(); };

    for (auto* c : { (juce::Component*) &previousButton, (juce::Component*) &nextButton, (juce::Component*) &closeButton })
        addAndMakeVisible (c);

    setWantsKeyboardFocus (true);
    showPage (0);
}

void GuideOverlay::visibilityChanged()
{
    if (isShowing())
        grabKeyboardFocus();
}

void GuideOverlay::showPage (int index)
{
    page = juce::jlimit (0, getNumPages() - 1, index);
    previousButton.setEnabled (page > 0);
    nextButton.setEnabled (page < getNumPages() - 1);
    repaint();
}

juce::Rectangle<int> GuideOverlay::cardBounds() const
{
    return getLocalBounds().withSizeKeepingCentre (juce::jmin (640, getWidth() - 24), juce::jmin (520, getHeight() - 24));
}

void GuideOverlay::resized()
{
    auto footer = cardBounds().removeFromBottom (52).reduced (16, 10);
    previousButton.setBounds (footer.removeFromLeft (34));
    nextButton.setBounds (footer.removeFromRight (34));
    closeButton.setBounds (footer.withSizeKeepingCentre (96, 30));
}

void GuideOverlay::paint (juce::Graphics& g)
{
    g.fillAll (Theme::background.withAlpha (0.78f));

    auto card = cardBounds().toFloat();
    g.setColour (Theme::panel);
    g.fillRoundedRectangle (card, 10.0f);
    g.setColour (Theme::cyan.withAlpha (0.4f));
    g.drawRoundedRectangle (card.reduced (0.5f), 10.0f, 1.0f);

    paintPage (g, card.withTrimmedBottom (52.0f), page);

    // Points de pagination.
    const auto dots = card.removeFromBottom (52.0f).withTrimmedBottom (4.0f).removeFromBottom (8.0f);
    const auto startX = dots.getCentreX() - 7.0f * (float) (getNumPages() - 1);

    for (int i = 0; i < getNumPages(); ++i)
    {
        g.setColour (i == page ? Theme::cyan : Theme::grid.brighter (0.6f));
        g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ startX + 14.0f * (float) i, dots.getCentreY() }));
    }
}

void GuideOverlay::paintPage (juce::Graphics& g, juce::Rectangle<float> area, int index) const
{
    const auto flipPages = flips.empty() ? 0 : 1;
    const auto effect = index - 1 - flipPages;

    if (index <= 0)
        paintIntro (g, area.reduced (24.0f, 18.0f));
    else if (flipPages == 1 && index == 1)
        paintFlip (g, area.reduced (24.0f, 18.0f));
    else if (effect >= (int) effects.size())
        paintAbout (g, area.reduced (24.0f, 18.0f));
    else
        paintEffect (g, area.reduced (24.0f, 18.0f), effects[(size_t) effect]);
}

// Carte FLIP (v15) : les presets qui transforment la mélodie, une phrase chacun.
void GuideOverlay::paintFlip (juce::Graphics& g, juce::Rectangle<float> area) const
{
    g.setFont (Fonts::get (Fonts::Role::title, 18.0f));
    Theme::drawDigitalText (g, "FLIP", area.removeFromTop (30.0f), juce::Justification::centredLeft, Fables::flip);
    g.setFont (Theme::font (12.0f));
    g.setColour (Theme::textDim);
    g.drawFittedText ("Presets that transform your melody. Press FLIP next to the preset name, play a melody, scroll with the arrows. "
                      "Turn the knobs down to bring back your original sound.",
                      area.removeFromTop (34.0f).toNearestInt(), juce::Justification::topLeft, 2, 0.9f);
    area.removeFromTop (10.0f);

    const auto columns = area.getWidth() > 560.0f ? 2 : 1;
    const auto perColumn = ((int) flips.size() + columns - 1) / columns;
    const auto columnWidth = area.getWidth() / (float) columns;
    const auto rowHeight = juce::jmin (52.0f, area.getHeight() / (float) juce::jmax (1, perColumn));

    for (int i = 0; i < (int) flips.size(); ++i)
    {
        auto row = juce::Rectangle<float> (area.getX() + columnWidth * (float) (i / perColumn),
                                           area.getY() + rowHeight * (float) (i % perColumn), columnWidth - 14.0f, rowHeight);
        g.setColour (Fables::flip);
        g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ row.getX() + 3.0f, row.getY() + 9.0f }));
        row.removeFromLeft (14.0f);
        g.setFont (Theme::font (13.0f, true));
        g.setColour (Theme::text);
        g.drawText (flips[(size_t) i].first, row.removeFromTop (18.0f), juce::Justification::centredLeft, true);
        g.setFont (Theme::font (11.0f));
        g.setColour (Theme::textDim);
        g.drawFittedText (flips[(size_t) i].second, row.toNearestInt(), juce::Justification::topLeft, 2, 0.85f);
    }
}

void GuideOverlay::paintAbout (juce::Graphics& g, juce::Rectangle<float> area) const
{
    g.setFont (Fonts::get (Fonts::Role::title, 18.0f));
    Theme::drawDigitalText (g, "ABOUT", area.removeFromTop (30.0f), juce::Justification::centredLeft, Theme::text);
    g.setFont (Theme::mono (12.0f));
    g.setColour (Theme::textDim);
    g.drawText ("Chrysalis v" CHRYSALIS_VERSION "  //  prototype, not for sale", area.removeFromTop (20.0f), juce::Justification::centredLeft, false);
    area.removeFromTop (14.0f);

    // Crédits et licences : tout le code tiers compilé dans le plugin (Suite 2), d'après JUCE/JUCE.spdx.json et les
    // fichiers objets du build. Texte complet des licences : dossier Licences du paquet, THIRD_PARTY_LICENSES.md.
    struct Credit { const char* name; const char* licence; const char* copyright; };
    const Credit credits[] {
        { "JUCE 9", "JUCE 9 commercial licence", "Raw Material Software Limited" },
        { "VST3 SDK", "MIT", "Steinberg Media Technologies GmbH" },
        { "zlib", "zlib licence", "1995-2026 Jean-loup Gailly and Mark Adler" },
        { "libpng", "libpng licence v2", "1995-2026 The PNG Reference Library Authors" },
        { "libjpeg", "IJG licence", "This software is based in part on the work of the Independent JPEG Group" },
        { "HarfBuzz", "Old MIT", "2010-2022 Google, Inc. and the HarfBuzz authors" },
        { "SheenBidi", "Apache 2.0", "Muhammad Tayyab Akram" },
        { "LunaSVG, PlutoVG", "MIT", "2020-2025 Samuel Ugochukwu" },
        { "melatonin_inspector", "MIT", "2021 Sudara Williams" },
        { "CLAP SDK, clap-helpers", "MIT", "2021 Alexandre Bique (CLAP version only)" },
        { "clap-juce-extensions", "MIT", "2019-2020 Paul Walker (CLAP version only)" },
        { "Signalsmith Stretch, Linear", "MIT", "2022-2025 Geraint Luff / Signalsmith Audio Ltd." },
        { "Orbitron font", "SIL OFL 1.1", "2018 The Orbitron Project Authors" },
        { "Share Tech Mono font", "SIL OFL 1.1", "2012 Carrois Type Design, Ralph du Carrois" },
        { "Chakra Petch font", "SIL OFL 1.1", "2018 The Chakra Petch Project Authors" },
        { "Doto font", "SIL OFL 1.1", "2024 The Doto Project Authors" },
        { "Archivo font", "SIL OFL 1.1", "2020 The Archivo Project Authors" },
        { "Martian Mono font", "SIL OFL 1.1", "2021 The Martian Mono Project Authors" },
    };

    constexpr int numCredits = (int) std::size (credits);
    auto footer = area.removeFromBottom (34.0f);

    // Deux colonnes dès que la page est assez large ; chaque ligne : nom, puis licence et copyright.
    const auto columns = area.getWidth() > 560.0f ? 2 : 1;
    const auto perColumn = (numCredits + columns - 1) / columns;
    const auto columnWidth = area.getWidth() / (float) columns;
    const auto rowHeight = juce::jmin (46.0f, area.getHeight() / (float) perColumn);
    const auto nameSize = juce::jlimit (9.0f, 12.0f, rowHeight * 0.3f);

    for (int i = 0; i < numCredits; ++i)
    {
        const auto& credit = credits[(size_t) i];
        auto row = juce::Rectangle<float> (area.getX() + columnWidth * (float) (i / perColumn),
                                           area.getY() + rowHeight * (float) (i % perColumn),
                                           columnWidth - 12.0f, rowHeight);
        g.setFont (Theme::font (nameSize, true));
        g.setColour (Theme::text);
        g.drawText (credit.name, row.removeFromTop (nameSize + 4.0f), juce::Justification::bottomLeft, true);
        g.setFont (Theme::font (nameSize - 1.0f));
        g.setColour (Theme::textDim);
        // Jamais coupée : la mention passe sur deux lignes (ou se resserre un peu) plutôt que de finir par « ... ».
        g.drawFittedText (juce::String (credit.licence) + "  -  " + credit.copyright, row.toNearestInt(),
                          juce::Justification::topLeft, 2, 0.8f);
    }

    g.setFont (Theme::font (11.0f));
    g.setColour (Theme::textDim.brighter (0.2f));
    g.drawFittedText ("Licence texts ship with the plugin (Licences folder). The fonts are free to use, never sold on their own.",
                      footer.toNearestInt(), juce::Justification::bottomLeft, 2, 0.9f);
}

void GuideOverlay::paintIntro (juce::Graphics& g, juce::Rectangle<float> area) const
{
    g.setFont (Fonts::get (Fonts::Role::title, 18.0f));
    Theme::drawDigitalText (g, "HOW CHRYSALIS WORKS", area.removeFromTop (30.0f), juce::Justification::centredLeft, Theme::text);
    g.setFont (Theme::font (11.0f));
    g.setColour (Theme::textDim);
    g.drawFittedText ("Four steps. No technical knobs on the main screen.", area.removeFromTop (20.0f).toNearestInt(),
                      juce::Justification::centredLeft, 1, 0.85f);
    area.removeFromTop (12.0f);

    // 4 cases : preset, Dry / Wet, modes, dé + cadenas.
    const auto columns = area.getWidth() > 520.0f ? 4 : 2;
    const auto rows = 4 / columns;
    const auto cellWidth = area.getWidth() / (float) columns, cellHeight = area.getHeight() / (float) rows;
    const char* titles[] { "1  PICK A PRESET", "2  SET DRY / WET", "3  CHOOSE MODES", "4  DICE + LOCK" };
    const char* lines[] { "Browse with the arrows or the list", "Blend your sound and the effects", "Click the word: next mode. Right-click: back", "Right-click the dice for the type. Lock what you like" };

    for (int i = 0; i < 4; ++i)
    {
        auto cell = juce::Rectangle<float> (area.getX() + (float) (i % columns) * cellWidth, area.getY() + (float) (i / columns) * cellHeight,
                                            cellWidth, cellHeight).reduced (6.0f);
        auto drawing = cell.removeFromTop (cell.getHeight() * 0.58f);
        frame (g, drawing, Theme::cyan);
        const auto d = drawing.reduced (14.0f);
        const auto c = d.getCentre();

        if (i == 0)
        {
            const auto box = d.withSizeKeepingCentre (d.getWidth() * 0.7f, 26.0f);
            g.setColour (Theme::grid.brighter (0.5f));
            g.drawRoundedRectangle (box, 5.0f, 1.2f);
            g.setFont (Fonts::get (Fonts::Role::title, 10.0f));
            g.setColour (Theme::text);
            g.drawText ("GLASS IRIS", box, juce::Justification::centred, false);
            arrow (g, { box.getX() - 4.0f, c.y }, { d.getX(), c.y }, Theme::cyan);
            arrow (g, { box.getRight() + 4.0f, c.y }, { d.getRight(), c.y }, Theme::cyan);
        }
        else if (i == 1)
        {
            const auto radius = juce::jmin (d.getWidth(), d.getHeight()) * 0.38f;
            juce::Path ring;
            ring.addCentredArc (c.x, c.y, radius, radius, 0.0f, -2.4f, 2.4f, true);
            stroke (g, ring, Theme::grid.brighter (0.5f), 3.0f);
            juce::Path value;
            value.addCentredArc (c.x, c.y, radius, radius, 0.0f, -2.4f, 0.6f, true);
            stroke (g, value, Theme::violet, 3.0f);
            g.setFont (Theme::font (9.0f));
            g.setColour (Theme::textDim);
            g.drawText ("DRY", juce::Rectangle<float> (c.x - radius - 30.0f, c.y + radius * 0.4f, 30.0f, 14.0f), juce::Justification::centredRight, false);
            g.drawText ("WET", juce::Rectangle<float> (c.x + radius, c.y + radius * 0.4f, 30.0f, 14.0f), juce::Justification::centredLeft, false);
        }
        else if (i == 2)
        {
            // Un seul bouton de mode (v12 §2.2) : le mot du mode, les points de position, une flèche « clic ».
            const auto button = d.withSizeKeepingCentre (juce::jmin (d.getWidth() * 0.6f, 110.0f), 30.0f);
            g.setColour (Theme::cyan.withAlpha (0.15f));
            g.fillRoundedRectangle (button, 5.0f);
            g.setColour (Theme::cyan);
            g.drawRoundedRectangle (button, 5.0f, 1.0f);
            g.setFont (Theme::font (10.0f));
            g.setColour (Theme::text);
            g.drawText ("LUSH", button.withTrimmedBottom (7.0f), juce::Justification::centred, false);

            for (int k = 0; k < 4; ++k)
            {
                const auto dot = juce::Rectangle<float> (k == 1 ? 3.4f : 2.4f, k == 1 ? 3.4f : 2.4f)
                                     .withCentre ({ button.getCentreX() + 7.0f * ((float) k - 1.5f), button.getBottom() - 6.0f });
                g.setColour (k == 1 ? Theme::cyan : Theme::textDim.withAlpha (0.5f));
                g.fillEllipse (dot);
            }

            arrow (g, { button.getRight() + 26.0f, button.getY() - 6.0f }, { button.getRight() + 4.0f, button.getCentreY() }, Theme::cyan);
        }
        else
        {
            const auto size = juce::jmin (d.getWidth() * 0.35f, d.getHeight() * 0.8f);
            auto dice = Glyphs::dice();
            dice.applyTransform (dice.getTransformToScaleToFit (juce::Rectangle<float> (size, size).withCentre (c.translated (-size * 0.6f, 0.0f)), true));
            stroke (g, dice, Theme::cyan);
            auto padlock = Glyphs::padlock();
            padlock.applyTransform (padlock.getTransformToScaleToFit (juce::Rectangle<float> (size * 0.8f, size * 0.8f).withCentre (c.translated (size * 0.6f, 0.0f)), true));
            stroke (g, padlock, Theme::orange);
        }

        g.setFont (Theme::font (10.0f));
        g.setColour (Theme::text);
        g.drawText (titles[i], cell.removeFromTop (22.0f).withTrimmedTop (6.0f), juce::Justification::centredLeft, false);
        g.setFont (Theme::font (12.0f));
        g.setColour (Theme::textDim);
        g.drawFittedText (lines[i], cell.toNearestInt(), juce::Justification::topLeft, 3, 0.9f);
    }
}

void GuideOverlay::paintEffect (juce::Graphics& g, juce::Rectangle<float> area, const Effect& effect) const
{
    const auto* card = cardFor (effect.id);

    // Icône et nom.
    auto header = area.removeFromTop (44.0f);
    drawIcon (g, effect.id, header.removeFromLeft (64.0f).reduced (0.0f, 4.0f), effect.colour);
    header.removeFromLeft (12.0f);
    g.setFont (Fonts::get (Fonts::Role::title, 18.0f));
    Theme::drawDigitalText (g, effect.name.toUpperCase(), header, juce::Justification::centredLeft, effect.colour.brighter (0.3f));
    area.removeFromTop (10.0f);

    // Ce qu'il fait au son.
    auto schema = area.removeFromTop (juce::jmin (120.0f, area.getHeight() * 0.32f));
    frame (g, schema, effect.colour);
    drawSchema (g, effect.id, schema, effect.colour);
    area.removeFromTop (12.0f);

    if (card == nullptr)
        return;

    // À utiliser pour / attention à / meilleure place.
    auto line = [&] (const char* label, const char* text, juce::Colour colour)
    {
        auto row = area.removeFromTop (22.0f);
        g.setFont (Theme::font (10.0f));
        g.setColour (colour);
        g.drawText (label, row.removeFromLeft (110.0f), juce::Justification::centredLeft, false);
        g.setFont (Theme::font (13.0f));
        g.setColour (Theme::text);
        g.drawText (text, row, juce::Justification::centredLeft, true);
    };

    line ("USE FOR", card->useFor, Theme::mint);
    line ("WATCH OUT", card->watchOut, Theme::orange);
    line ("BEST PLACE", card->bestPlace, Theme::iris);

    if (card->mainScreen != nullptr)
        line ("ON SCREEN", card->mainScreen, effect.colour);

    area.removeFromTop (10.0f);

    // Modes : mot + 2 ou 3 mots d'explication, sur deux colonnes.
    g.setFont (Theme::font (10.0f));
    g.setColour (Theme::textDim);
    g.drawText (card->modesTitle, area.removeFromTop (18.0f), juce::Justification::centredLeft, false);

    const auto count = juce::jmin (effect.modes.size(), (int) card->modes.size());
    const auto columns = area.getWidth() > 420.0f ? 2 : 1;
    const auto perColumn = (count + columns - 1) / columns;
    const auto columnWidth = area.getWidth() / (float) columns;
    const auto rowHeight = juce::jmin (24.0f, area.getHeight() / (float) juce::jmax (1, perColumn));

    for (int m = 0; m < count; ++m)
    {
        auto row = juce::Rectangle<float> (area.getX() + (float) (m / perColumn) * columnWidth, area.getY() + (float) (m % perColumn) * rowHeight,
                                           columnWidth - 8.0f, rowHeight);
        auto key = row.removeFromLeft (96.0f).reduced (0.0f, 2.0f);
        g.setColour (effect.colour.withAlpha (0.18f));
        g.fillRoundedRectangle (key, 3.0f);
        g.setColour (effect.colour.withAlpha (0.7f));
        g.drawRoundedRectangle (key, 3.0f, 1.0f);
        g.setFont (Theme::font (10.0f));
        g.setColour (Theme::text);
        g.drawText (effect.modes[m].toUpperCase(), key, juce::Justification::centred, false);

        g.setFont (Theme::font (12.0f));
        g.setColour (Theme::textDim.brighter (0.3f));
        g.drawText (card->modes[(size_t) m], row.withTrimmedLeft (10.0f), juce::Justification::centredLeft, true);
    }
}

void GuideOverlay::mouseUp (const juce::MouseEvent& e)
{
    if (! cardBounds().contains (e.getPosition()) && onClose != nullptr)
        onClose();
}

bool GuideOverlay::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey && onClose != nullptr)
    {
        onClose();
        return true;
    }

    if (key == juce::KeyPress::leftKey)
    {
        showPage (page - 1);
        return true;
    }

    if (key == juce::KeyPress::rightKey)
    {
        showPage (page + 1);
        return true;
    }

    return false;
}
