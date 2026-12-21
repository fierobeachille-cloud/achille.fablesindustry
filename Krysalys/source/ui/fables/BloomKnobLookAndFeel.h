#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <optional>
#include <vector>

#include "FablesTheme.h"

// Knob « Floraison » (brief v10) : onze pétales répartis sur la course du knob, qui s'ouvrent et s'éclairent un à un
// avec la valeur. Une seule couleur (brief v11 §1) : blanc en bas de course, couleur pleine de l'effet en haut ;
// l'intensité suit le niveau audio de l'effet (setLevel). Cœur en verre bombé, repère en point blanc.
// Remplace RingKnobLookAndFeel (même constructeur, même propriété « bipolar » : les pétales partent alors du milieu).
//
// Performance : la géométrie (pétales, contours déjà épaissis, grille de points en petits carrés) est calculée une
// fois par taille et gardée en cache ; paint() ne fait que remplir des formes déjà construites (pas de strokePath, qui
// recalcule le contour à chaque appel). Rien n'est dessiné dans une Image pendant paint().
//
// Style interchangeable (brief v12 §2.1) : TOUS les knobs passent par ce look-and-feel ; l'option interne KnobStyle
// change leur dessin sans toucher les contrôles. Défaut : Floraison (inchangé tant qu'Achille n'a pas choisi).
enum class KnobStyle { floraison, thinArc, haloLed, segments };

class BloomKnobLookAndFeel : public juce::LookAndFeel_V4
{
public:
    static inline const juce::Identifier bipolarProperty { "bipolar" };
    static constexpr int numPetals = 11;

    // Style de tous les knobs (option interne, pas de réglage utilisateur). Une instance peut le forcer (planche de
    // comparaison).
    static KnobStyle& defaultStyle() noexcept
    {
        static KnobStyle style = KnobStyle::floraison;
        return style;
    }

    void setStyleOverride (std::optional<KnobStyle> style) noexcept { styleOverride = style; }
    KnobStyle getStyle() const noexcept { return styleOverride.value_or (defaultStyle()); }

    explicit BloomKnobLookAndFeel (juce::Colour accentColour = Fables::chorus) : accent (accentColour) {}

    void setAccent (juce::Colour newAccent) noexcept { accent = newAccent; }

    // Niveau audio de l'effet, 0..1 (déjà lissé par LevelFollower). Thread GUI. Renvoie vrai s'il faut repeindre.
    bool setLevel (float newLevel) noexcept
    {
        newLevel = juce::jlimit (0.0f, 1.0f, newLevel);
        const bool changed = std::abs (newLevel - level) > 0.01f;
        level = newLevel;
        return changed;
    }

    float getLevel() const noexcept { return level; }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        switch (getStyle())
        {
            case KnobStyle::thinArc:  drawThinArc (g, x, y, width, height, sliderPos, startAngle, endAngle, slider); break;
            case KnobStyle::haloLed:  drawHaloLed (g, x, y, width, height, sliderPos, startAngle, endAngle, slider); break;
            case KnobStyle::segments: drawSegments (g, x, y, width, height, sliderPos, startAngle, endAngle, slider); break;
            case KnobStyle::floraison:
            default:                  drawFloraison (g, x, y, width, height, sliderPos, startAngle, endAngle, slider); break;
        }
    }

private:
    // Couleur de la valeur (brief v11 §1) : blanc en bas de course, couleur pleine de l'effet en haut.
    juce::Colour valueColour (float distance) const
    {
        return juce::Colours::white.interpolatedWith (accent, juce::jlimit (0.0f, 1.0f, distance));
    }

    // Valeur au survol ou pendant le réglage (tous les styles sauf Halo LED, qui l'affiche toujours au centre).
    static void drawValuePill (juce::Graphics& g, juce::Slider& slider, juce::Point<float> centre, float radius, float minWidth)
    {
        const auto text = slider.getTextFromValue (slider.getValue());
        g.setFont (Fables::value (juce::jlimit (10.0f, 14.0f, radius * 0.32f)));
        const auto textWidth = juce::jmax (minWidth, (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), text) + 12.0f);
        const auto pill = juce::Rectangle<float> (textWidth, 18.0f).withCentre (centre);
        g.setColour (Fables::well.withAlpha (0.88f));
        g.fillRoundedRectangle (pill, 9.0f);
        g.setColour (Fables::ink);
        g.drawText (text, pill, juce::Justification::centred, false);
    }

    // Origine et extrémité de la valeur (0 -> valeur, ou milieu -> valeur si bipolaire), en fraction de course.
    static std::pair<float, float> valueSpan (juce::Slider& slider, float sliderPos)
    {
        const bool bipolar = slider.getProperties()[bipolarProperty];
        return bipolar ? std::pair { juce::jmin (0.5f, sliderPos), juce::jmax (0.5f, sliderPos) } : std::pair { 0.0f, sliderPos };
    }

    // Disque central sombre et repère, partagé par Arc fin et Segments.
    static void drawFlatCore (juce::Graphics& g, juce::Point<float> centre, float coreRadius, float angle, bool enabled)
    {
        const auto core = juce::Rectangle<float> (coreRadius * 2.0f, coreRadius * 2.0f).withCentre (centre);
        juce::ColourGradient body (juce::Colour (0xff1b1e25), centre.translated (0.0f, -coreRadius), juce::Colour (0xff0b0c0f),
                                   centre.translated (0.0f, coreRadius), false);
        g.setGradientFill (body);
        g.fillEllipse (core);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawEllipse (core, 1.0f);
        g.setColour (enabled ? juce::Colours::white : Fables::inkOff);
        juce::Path pointer;
        pointer.startNewSubPath (centre.getPointOnCircumference (coreRadius * 0.35f, angle));
        pointer.lineTo (centre.getPointOnCircumference (coreRadius * 0.85f, angle));
        g.strokePath (pointer, juce::PathStrokeType (juce::jmax (1.5f, coreRadius * 0.09f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // 2. Arc fin : une ligne fine sur la course, la valeur en arc lumineux.
    void drawThinArc (juce::Graphics& g, int x, int y, int width, int height, float sliderPos, float startAngle, float endAngle, juce::Slider& slider)
    {
        const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (2.0f);
        const auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto centre = bounds.getCentre();
        const auto enabled = slider.isEnabled();
        const auto arcRadius = radius * 0.86f, thickness = juce::jmax (1.6f, radius * 0.07f);
        const juce::PathStrokeType stroke (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

        juce::Path track;
        track.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, endAngle, true);
        g.setColour (juce::Colours::white.withAlpha (enabled ? 0.12f : 0.07f));
        g.strokePath (track, stroke);

        const auto [from, to] = valueSpan (slider, sliderPos);
        const auto angleOf = [&] (float t) { return startAngle + t * (endAngle - startAngle); };

        if (to - from > 0.003f)
        {
            juce::Path value;
            value.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, angleOf (from), angleOf (to), true);
            const auto colour = enabled ? valueColour (sliderPos) : Fables::inkOff;

            if (enabled)
                Fables::softGlow (g, centre.getPointOnCircumference (arcRadius, angleOf (sliderPos)), thickness * 2.5f, thickness * 2.5f, colour, 0.25f + 0.35f * level);

            g.setColour (colour.withAlpha (enabled ? 0.95f : 0.5f));
            g.strokePath (value, stroke);
        }

        drawFlatCore (g, centre, radius * 0.6f, angleOf (sliderPos), enabled);

        if (slider.isMouseOverOrDragging() && enabled)
            drawValuePill (g, slider, centre, radius, radius * 0.9f);
    }

    // 3. Halo LED : un anneau lumineux qui s'allume avec la valeur, le nombre (000 à 100) toujours au centre.
    void drawHaloLed (juce::Graphics& g, int x, int y, int width, int height, float sliderPos, float startAngle, float endAngle, juce::Slider& slider)
    {
        const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (2.0f);
        const auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto centre = bounds.getCentre();
        const auto enabled = slider.isEnabled();
        const auto ringRadius = radius * 0.8f, thickness = juce::jmax (3.0f, radius * 0.16f);
        const auto angleOf = [&] (float t) { return startAngle + t * (endAngle - startAngle); };

        g.setColour (juce::Colour (0xff0d0f13));
        g.fillEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre));

        juce::Path track;
        track.addCentredArc (centre.x, centre.y, ringRadius, ringRadius, 0.0f, startAngle, endAngle, true);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.strokePath (track, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::butt));

        const auto [from, to] = valueSpan (slider, sliderPos);
        const auto colour = enabled ? valueColour (sliderPos) : Fables::inkOff;

        if (to - from > 0.003f)
        {
            juce::Path value;
            value.addCentredArc (centre.x, centre.y, ringRadius, ringRadius, 0.0f, angleOf (from), angleOf (to), true);

            if (enabled)
            {
                g.setColour (colour.withAlpha (0.18f + 0.2f * level));
                g.strokePath (value, juce::PathStrokeType (thickness * 2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
            }

            g.setColour (colour.withAlpha (enabled ? 0.9f : 0.4f));
            g.strokePath (value, juce::PathStrokeType (thickness * 0.55f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
        }

        const auto text = juce::String (juce::roundToInt (sliderPos * 100.0f)).paddedLeft ('0', 3);
        g.setFont (Fables::value (juce::jlimit (9.0f, 16.0f, radius * 0.36f)));
        g.setColour (enabled ? Fables::ink : Fables::inkOff);
        g.drawText (text, juce::Rectangle<float> (radius * 1.4f, radius * 0.6f).withCentre (centre), juce::Justification::centred, false);
    }

    // 4. Segments : une couronne de points façon LED ; ceux de la valeur s'allument.
    void drawSegments (juce::Graphics& g, int x, int y, int width, int height, float sliderPos, float startAngle, float endAngle, juce::Slider& slider)
    {
        constexpr int count = 21;
        const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (2.0f);
        const auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto centre = bounds.getCentre();
        const auto enabled = slider.isEnabled();
        const auto [from, to] = valueSpan (slider, sliderPos);
        const auto dot = juce::jmax (2.2f, radius * 0.11f);

        for (int i = 0; i < count; ++i)
        {
            const auto t = (float) i / (float) (count - 1);
            const auto lit = to - from > 0.003f && t >= from - 0.001f && t <= to + 0.001f;
            const auto head = lit && std::abs (t - sliderPos) < 0.5f / (float) (count - 1);
            const auto p = centre.getPointOnCircumference (radius * 0.86f, startAngle + t * (endAngle - startAngle));
            const auto size = head ? dot * 1.35f : dot;

            if (lit && enabled)
            {
                const auto colour = valueColour (t);
                Fables::softGlow (g, p, size * 1.4f, size * 1.4f, colour, head ? 0.45f + 0.3f * level : 0.12f + 0.2f * level);
                g.setColour (colour.withAlpha (head ? 1.0f : 0.8f));
            }
            else
            {
                g.setColour (juce::Colours::white.withAlpha (lit ? 0.3f : 0.1f));
            }

            g.fillEllipse (juce::Rectangle<float> (size, size).withCentre (p));
        }

        drawFlatCore (g, centre, radius * 0.6f, startAngle + sliderPos * (endAngle - startAngle), enabled);

        if (slider.isMouseOverOrDragging() && enabled)
            drawValuePill (g, slider, centre, radius, radius * 0.9f);
    }

    // 1. Floraison (défaut, brief v10).
    void drawFloraison (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                        float startAngle, float endAngle, juce::Slider& slider)
    {
        const auto& geo = geometryFor (width, height, startAngle, endAngle);
        const auto origin = juce::Point<float> ((float) x, (float) y);
        const auto centre = geo.centre + origin;
        const auto radius = geo.radius;
        const auto toScreen = juce::AffineTransform::translation (origin);

        const bool enabled = slider.isEnabled();
        const bool hot = slider.isMouseOverOrDragging();
        const auto lvl = enabled ? level : 0.0f;

        // Pétales et grille dessinés dans le repère de la géométrie (en cache) : une seule transformation.
        {
            juce::Graphics::ScopedSaveState state (g);
            g.addTransform (toScreen);

            // Grille de points du fond (la texture de la fleur) : petits carrés, beaucoup moins chers à remplir que
            // des disques et identiques à l'œil à cette taille.
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.fillRectList (geo.grid);

            // Pétales allumés : de l'origine (0, ou le milieu si bipolaire) jusqu'à la valeur.
            const bool bipolar = slider.getProperties()[bipolarProperty];
            const auto valueIndex = juce::roundToInt (sliderPos * (float) (numPetals - 1));
            const auto originIndex = bipolar ? (numPetals - 1) / 2 : 0;
            const bool anyLit = bipolar ? std::abs (sliderPos - 0.5f) > 0.02f : sliderPos > 0.004f;
            const auto lowIndex = juce::jmin (originIndex, valueIndex), highIndex = juce::jmax (originIndex, valueIndex);

            for (int i = 0; i < numPetals; ++i)
            {
                const bool lit = anyLit && i >= lowIndex && i <= highIndex;
                const bool head = lit && i == valueIndex;

                // Contours déjà épaissis (en cache) : on les remplit au lieu de les tracer à chaque image.
                if (! lit)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.14f));
                    g.fillPath (geo.closedOutline[(size_t) i]);
                    continue;
                }

                if (! enabled)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.06f));
                    g.fillPath (geo.half[(size_t) i]);
                    g.setColour (juce::Colours::white.withAlpha (0.2f));
                    g.fillPath (geo.halfOutline[(size_t) i]);
                    continue;
                }

                // Une seule couleur (brief v11 §1) : du blanc pour les pétales du bas de la course à la couleur pleine
                // de l'effet pour ceux du haut. Le son fait respirer l'intensité, jamais la teinte.
                const auto distance = bipolar ? (float) std::abs (i - originIndex) / (float) juce::jmax (1, (numPetals - 1) / 2)
                                              : (float) i / (float) (numPetals - 1);
                const auto petalColour = juce::Colours::white.interpolatedWith (accent, juce::jlimit (0.0f, 1.0f, distance));
                g.setColour (petalColour.withAlpha (head ? 0.75f : 0.38f + lvl * 0.32f));
                g.fillPath (geo.open[(size_t) i]);
                g.setColour (petalColour.withAlpha (head ? 1.0f : 0.7f + lvl * 0.3f));
                g.fillPath (geo.openOutline[(size_t) i]);
            }
        }

        // Cœur en verre : ombre portée, halo de l'effet (respire avec le son), corps, liseré, reflet.
        const auto coreRadius = radius * 0.3f;
        Fables::softGlow (g, centre.translated (0.0f, coreRadius * 0.45f), coreRadius * 1.5f, coreRadius * 1.5f, juce::Colours::black, 0.7f);

        if (enabled)
            Fables::softGlow (g, centre, coreRadius * 1.9f, coreRadius * 1.9f, accent, 0.16f + 0.34f * lvl + (hot ? 0.08f : 0.0f));

        const auto core = juce::Rectangle<float> (coreRadius * 2.0f, coreRadius * 2.0f).withCentre (centre);
        juce::ColourGradient body (accent.interpolatedWith (juce::Colour (0xff15171c), enabled ? 0.7f : 0.92f), centre.translated (0.0f, coreRadius * 0.2f),
                                   juce::Colour (0xff0b0c0f), centre.translated (coreRadius, coreRadius * 0.2f), true);
        g.setGradientFill (body);
        g.fillEllipse (core);

        juce::ColourGradient shade (juce::Colours::transparentBlack, centre.translated (0.0f, -coreRadius * 0.1f),
                                    juce::Colours::black.withAlpha (0.55f), centre.translated (0.0f, coreRadius), false);
        g.setGradientFill (shade);
        g.fillEllipse (core);

        g.setColour (juce::Colour (0xff0a0b0d));
        g.drawEllipse (core, 1.5f);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawEllipse (core.expanded (1.5f), 1.0f);

        Fables::softGlow (g, centre.translated (-coreRadius * 0.28f, -coreRadius * 0.4f), coreRadius * 0.34f, coreRadius * 0.26f,
                          juce::Colours::white, enabled ? 0.55f : 0.3f);

        // Repère : point blanc près du bord du cœur.
        const auto valueAngle = startAngle + sliderPos * (endAngle - startAngle);
        const auto dotSize = juce::jmax (2.5f, radius * 0.09f);
        const auto pointer = centre.getPointOnCircumference (coreRadius * 0.78f, valueAngle);
        g.setColour (enabled ? juce::Colours::white : Fables::inkOff);
        g.fillEllipse (juce::Rectangle<float> (dotSize, dotSize).withCentre (pointer));

        // Valeur : seulement au survol ou pendant le réglage.
        if (hot && enabled)
            drawValuePill (g, slider, centre, radius, coreRadius * 2.4f);
    }

    struct Geometry
    {
        int width = 0, height = 0;
        float startAngle = 0.0f, endAngle = 0.0f;
        juce::Point<float> centre;
        float radius = 0.0f;
        juce::RectangleList<float> grid;
        std::array<juce::Path, numPetals> open, half, openOutline, halfOutline, closedOutline;
        std::array<juce::Point<float>, numPetals> base, tip;
    };

    // Pétale pointé vers le haut, en unités de rayon : base à 0,34 R du centre, pointe à 0,89 R.
    static juce::Path petalShape (float radius)
    {
        juce::Path p;
        p.startNewSubPath (0.0f, -0.34f * radius);
        p.cubicTo (-0.108f * radius, -0.46f * radius, -0.104f * radius, -0.76f * radius, 0.0f, -0.89f * radius);
        p.cubicTo (0.104f * radius, -0.76f * radius, 0.108f * radius, -0.46f * radius, 0.0f, -0.34f * radius);
        p.closeSubPath();
        return p;
    }

    const Geometry& geometryFor (int width, int height, float startAngle, float endAngle)
    {
        for (auto& geo : cache)
            if (geo.width == width && geo.height == height && juce::exactlyEqual (geo.startAngle, startAngle) && juce::exactlyEqual (geo.endAngle, endAngle))
                return geo;

        if (cache.size() >= 4)
            cache.erase (cache.begin());

        Geometry geo;
        geo.width = width;
        geo.height = height;
        geo.startAngle = startAngle;
        geo.endAngle = endAngle;

        const auto bounds = juce::Rectangle<float> ((float) width, (float) height).reduced (1.0f);
        geo.radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        geo.centre = bounds.getCentre();

        const auto pitch = juce::jmax (3.2f, geo.radius * 0.09f);
        const auto dotSize = juce::jmax (1.0f, pitch * 0.32f);
        const auto gridArea = juce::Rectangle<float> (geo.radius * 1.88f, geo.radius * 1.88f).withCentre (geo.centre);
        const auto gridRadius = gridArea.getWidth() * 0.5f;

        for (auto py = gridArea.getY() + pitch * 0.5f; py < gridArea.getBottom(); py += pitch)
            for (auto px = gridArea.getX() + pitch * 0.5f; px < gridArea.getRight(); px += pitch)
                if (geo.centre.getDistanceFrom ({ px, py }) <= gridRadius - dotSize)
                    geo.grid.addWithoutMerging ({ px - dotSize * 0.5f, py - dotSize * 0.5f, dotSize, dotSize });

        const juce::PathStrokeType stroke (juce::jmax (0.9f, geo.radius * 0.028f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        auto outline = [&stroke] (const juce::Path& path)
        {
            juce::Path result;
            stroke.createStrokedPath (result, path);
            return result;
        };

        const auto shape = petalShape (geo.radius);
        const auto basePoint = juce::Point<float> (0.0f, -0.34f * geo.radius);

        for (int i = 0; i < numPetals; ++i)
        {
            const auto angle = startAngle + (endAngle - startAngle) * (float) i / (float) (numPetals - 1);
            const auto place = juce::AffineTransform::rotation (angle).translated (geo.centre);

            auto scaled = [&] (float scale)
            {
                juce::Path p (shape);
                p.applyTransform (juce::AffineTransform::scale (scale, scale, basePoint.x, basePoint.y).followedBy (place));
                return p;
            };

            geo.open[(size_t) i] = scaled (1.0f);
            geo.half[(size_t) i] = scaled (0.85f);
            geo.openOutline[(size_t) i] = outline (geo.open[(size_t) i]);
            geo.halfOutline[(size_t) i] = outline (geo.half[(size_t) i]);
            geo.closedOutline[(size_t) i] = outline (scaled (0.72f));
            geo.base[(size_t) i] = basePoint.transformedBy (place);
            geo.tip[(size_t) i] = juce::Point<float> (0.0f, -0.89f * geo.radius).transformedBy (place);
        }

        cache.push_back (std::move (geo));
        return cache.back();
    }

    juce::Colour accent;
    float level = 0.0f;
    std::vector<Geometry> cache;
    std::optional<KnobStyle> styleOverride;
};
