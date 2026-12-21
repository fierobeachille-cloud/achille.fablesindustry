#include "WaveformStrip.h"

#include "PluginProcessor.h"
#include "fables/FablesTheme.h"

const juce::Colour WaveformStrip::inputColour { 0xffcfe0ff };       // blanc bleuté, points doux
const juce::Colour WaveformStrip::differenceColour { 0xffff7ab8 };  // couleur d'accent : ce que les effets ajoutent

namespace
{
    constexpr float dotSize = 2.0f;
    constexpr float laneGap = 6.0f;

    // Amplitude affichée : courbe douce pour que les passages calmes restent visibles (0..1).
    float shown (float peak) noexcept { return std::pow (juce::jlimit (0.0f, 1.0f, peak), 0.7f); }

    // Hasard stable attaché à une colonne du son (et non à la position à l'écran) : les dentelures et les tranches
    // glitch défilent avec la waveform au lieu de scintiller. 0..1.
    float hashOf (juce::uint64 column, juce::uint32 salt) noexcept
    {
        auto h = (juce::uint32) (column * 0x9E3779B1u) ^ (salt * 0x85EBCA77u);
        h ^= h >> 15;
        h *= 0x2C1B3C6Du;
        h ^= h >> 12;
        h *= 0x297A2D39u;
        h ^= h >> 15;
        return (float) (h & 0xffffff) / (float) 0xffffff;
    }

    const juce::Colour warmTint { 0xffffb36b }, coldTint { 0xff7cc4ff }, heatTint { 0xffff6a3d };
}

WaveformStrip::WaveformStrip (ChrysalisProcessor& p)
    : processor (p), outputColour (inputColour)
{
    setOpaque (true);
    setInterceptsMouseClicks (true, false);  // les deux petits boutons de vue
}

WaveformStrip::~WaveformStrip()
{
    processor.getWaveformTap().setEnabled (false);
}

void WaveformStrip::visibilityChanged()
{
    processor.getWaveformTap().setEnabled (isVisible());
}

void WaveformStrip::setView (bool shouldShowOutputOnly, bool shouldShowDifference)
{
    outputOnly = shouldShowOutputOnly;
    difference = shouldShowDifference;
    layoutLanes();
    repaint();
}

void WaveformStrip::mouseUp (const juce::MouseEvent& e)
{
    const auto p = e.getPosition();

    if (viewButton.contains (p))
        setView (! outputOnly, difference);
    else if (differenceButton.contains (p))
        setView (outputOnly, ! difference);
    else
        return;

    if (onViewChanged != nullptr)
        onViewChanged (outputOnly, difference);
}

void WaveformStrip::resized()
{
    layoutLanes();
}

// Lignes empilées (entrée, sortie, différence selon la vue) et grille éteinte dessinée une fois ici, à l'échelle de
// l'écran : nette en HiDPI, jamais refaite pendant paint().
void WaveformStrip::layoutLanes()
{
    auto area = getLocalBounds().toFloat().reduced (8.0f, 6.0f);
    viewButton = getLocalBounds().removeFromRight (96).removeFromTop (14).removeFromLeft (52).translated (-6, 1);
    differenceButton = viewButton.translated (54, 0).withWidth (36);

    std::vector<Lane> order;

    if (! outputOnly)
        order.push_back (Lane::input);

    order.push_back (Lane::output);

    if (difference)
        order.push_back (Lane::difference);

    lanes.clear();
    const auto laneHeight = (area.getHeight() - laneGap * (float) (order.size() - 1)) / (float) order.size();

    for (size_t i = 0; i < order.size(); ++i)
    {
        lanes.push_back ({ order[i], area.removeFromTop (laneHeight) });
        area.removeFromTop (laneGap);
    }

    const auto scale = juce::jmax (1.0f, juce::Component::getApproximateScaleFactorForComponent (this));
    unlitDots = juce::Image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt ((float) getWidth() * scale)),
                             juce::jmax (1, juce::roundToInt ((float) getHeight() * scale)), true);
    juce::Graphics g (unlitDots);
    g.addTransform (juce::AffineTransform::scale (scale));
    g.setColour (Fables::ledOff.withAlpha (0.9f));

    for (const auto& [kind, lane] : lanes)
        for (auto y = lane.getY(); y + dotSize <= lane.getBottom(); y += dotPitch)
            for (auto x = lane.getX(); x + dotSize <= lane.getRight(); x += dotPitch)
                g.fillRect (x, y, dotSize, dotSize);
}

void WaveformStrip::tick()
{
    auto& tap = processor.getWaveformTap();
    const auto written = tap.getWritten();
    auto fresh = written - lastWritten;
    lastWritten = written;

    if (fresh > (juce::uint64) history.size())
        fresh = history.size();

    // Nouvelles colonnes à droite, les anciennes glissent vers la gauche.
    if (fresh > 0)
    {
        std::move (history.begin() + (std::ptrdiff_t) fresh, history.end(), history.begin());

        for (juce::uint64 k = 0; k < fresh; ++k)
            history[history.size() - (size_t) fresh + (size_t) k] = tap.read (written - fresh + k);

        received += fresh;
    }

    const auto previousColour = outputColour;
    updateOutputColour();
    updateAlterations();
    irisPhase = std::fmod (irisPhase + 0.012f, 1.0f);  // tick à ~30 i/s : un tour en ~3 s

    if (fresh > 0 || outputColour != previousColour || alterations.iris > 0.0f)
        repaint();
}

// Couleur de la sortie : mélange des couleurs des effets allumés, pondéré par leur Mix et le Dry / Wet global, posé
// sur la couleur d'entrée (rien d'allumé ou bypass : la couleur d'entrée).
void WaveformStrip::updateOutputColour()
{
    const auto& apvts = processor.apvts;
    const auto bypassed = apvts.getRawParameterValue (ParamIDs::bypass)->load() >= 0.5f;
    const auto amount = apvts.getRawParameterValue (ParamIDs::amount)->load() * 0.01f;

    float r = 0.0f, g = 0.0f, b = 0.0f, total = 0.0f;

    if (! bypassed)
    {
        for (const auto& module : processor.getRack().getModules())
        {
            const auto& info = module->getInfo();

            const auto* on = apvts.getRawParameterValue (info.onParamId);

            if (on == nullptr || on->load() < 0.5f)
                continue;

            const auto* mix = apvts.getRawParameterValue (info.mixParamId);
            const auto weight = mix != nullptr ? mix->load() * 0.01f : 1.0f;
            r += weight * info.colour.getFloatRed();
            g += weight * info.colour.getFloatGreen();
            b += weight * info.colour.getFloatBlue();
            total += weight;
        }
    }

    if (total <= 0.0f)
    {
        outputColour = inputColour;
        return;
    }

    // Une moyenne de couleurs vives tire vers le gris : on lui rend de la saturation (la teinte reste celle du mélange).
    const auto mixed = juce::Colour::fromFloatRGBA (r / total, g / total, b / total, 1.0f);
    const auto effects = mixed.withSaturation (juce::jmin (1.0f, mixed.getSaturation() * 2.2f + 0.15f));
    outputColour = inputColour.interpolatedWith (effects, juce::jlimit (0.0f, 1.0f, total * amount));
}

// Force des altérations : Mix de l'effet x Dry / Wet, rien si l'effet est coupé ou en bypass.
void WaveformStrip::updateAlterations()
{
    const auto& apvts = processor.apvts;
    alterations = {};

    if (apvts.getRawParameterValue (ParamIDs::bypass)->load() >= 0.5f)
        return;

    const auto amount = apvts.getRawParameterValue (ParamIDs::amount)->load() * 0.01f;

    auto weightOf = [&] (const char* moduleId)
    {
        const auto id = juce::String (moduleId);
        const auto* on = apvts.getRawParameterValue (id + "_on");
        const auto* mix = apvts.getRawParameterValue (id + "_mix");

        if (on == nullptr || on->load() < 0.5f)
            return 0.0f;

        return juce::jlimit (0.0f, 1.0f, (mix != nullptr ? mix->load() * 0.01f : 1.0f) * amount);
    };

    auto value = [&] (const char* id) { const auto* v = apvts.getRawParameterValue (id); return v != nullptr ? v->load() : 0.0f; };

    alterations.ghost = juce::jmax (weightOf ("chorus"), weightOf ("doubler"), weightOf ("flanger"));
    alterations.iris = weightOf ("phaser");
    alterations.square = weightOf ("dist");
    alterations.steps = juce::jmax (weightOf ("bitcrusher"), weightOf ("lofi"));

    // EQ : graves contre aigus (et pente) -> chaud ou froid.
    const auto balance = (value ("eq_low") - value ("eq_high") - 0.5f * value ("eq_tilt")) / 12.0f;
    alterations.warmth = weightOf ("eq") * juce::jlimit (-1.0f, 1.0f, balance);
}

void WaveformStrip::paint (juce::Graphics& g)
{
    g.fillAll (Fables::well);
    g.setOpacity (1.0f);
    g.drawImage (unlitDots, getLocalBounds().toFloat());

    for (const auto& [kind, lane] : lanes)
        drawLane (g, lane, kind);

    // Petits boutons de vue, en haut à droite (texte discret, sans valeur technique).
    g.setFont (Fables::label (9.0f));

    auto button = [&g] (juce::Rectangle<int> r, const juce::String& text, bool lit)
    {
        g.setColour (Fables::well.withAlpha (0.85f));
        g.fillRoundedRectangle (r.toFloat(), 3.0f);
        g.setColour (lit ? Fables::ink : Fables::inkMuted);
        g.drawText (text, r, juce::Justification::centred, false);
    };

    button (viewButton, outputOnly ? "OUT" : "IN / OUT", true);
    button (differenceButton, "DIFF", difference);
}

void WaveformStrip::drawLane (juce::Graphics& g, juce::Rectangle<float> lane, Lane kind) const
{
    const bool output = kind == Lane::output;
    const auto columns = (int) ((lane.getWidth() - dotSize) / dotPitch) + 1;
    const auto rows = (int) ((lane.getHeight() - dotSize) / dotPitch) + 1;

    if (columns <= 0 || rows <= 0)
        return;

    const auto centreRow = (float) (rows - 1) * 0.5f;
    const auto perDot = (float) history.size() / (float) columns;
    const auto firstColumn = received > history.size() ? received - history.size() : 0;  // n° de la colonne la plus ancienne
    const auto a = output ? alterations : Alterations {};

    // Couleur de la ligne : sortie + température de l'EQ + chaleur de la distorsion.
    auto colour = kind == Lane::difference ? differenceColour : output ? outputColour : inputColour;

    if (a.warmth != 0.0f)
        colour = colour.interpolatedWith (a.warmth > 0.0f ? warmTint : coldTint, 0.6f * std::abs (a.warmth));

    if (a.square > 0.0f)
        colour = colour.interpolatedWith (heatTint, 0.35f * a.square);

    // Reflet irisé du phaser : la teinte glisse le long de la ligne, en quelques bandes de couleur.
    constexpr int irisBands = 8;
    const auto bands = a.iris > 0.0f ? irisBands : 1;
    std::array<juce::RectangleList<float>, irisBands> body, peaks;
    juce::RectangleList<float> glow, ghost;
    float previous = 0.0f;

    for (int c = 0; c < columns; ++c)
    {
        const auto first = (size_t) ((float) c * perDot);
        const auto last = juce::jmin (history.size(), (size_t) ((float) (c + 1) * perDot) + 1);
        const auto columnId = firstColumn + first;
        float lo = 0.0f, hi = 0.0f;

        for (auto k = first; k < last; ++k)
        {
            const auto& column = history[k];
            lo = juce::jmin (lo, kind == Lane::output ? column.outMin : kind == Lane::input ? column.inMin : column.diffMin);
            hi = juce::jmax (hi, kind == Lane::output ? column.outMax : kind == Lane::input ? column.inMax : column.diffMax);
        }

        auto up = shown (hi) * centreRow, down = shown (-lo) * centreRow;
        const auto loudness = juce::jmax (hi, -lo);
        const bool transient = loudness > previous * 1.5f + 0.05f;
        previous = loudness;

        if (up < 0.5f && down < 0.5f)
            continue;

        auto x = lane.getX() + (float) c * dotPitch;
        auto rowShift = 0;
        bool plateau = false;

        // Distorsion : crêtes aplaties sous un plafond, bords dentelés, quelques pixels décalés.
        if (a.square > 0.0f)
        {
            const auto ceiling = centreRow * (1.0f - 0.3f * a.square);
            plateau = up > ceiling || down > ceiling;
            up = juce::jmin (up, ceiling);
            down = juce::jmin (down, ceiling);

            if (hashOf (columnId, 1) < 0.5f * a.square)
                up += hashOf (columnId, 2) < 0.5f ? -1.0f : 1.0f;

            if (hashOf (columnId, 3) < 0.12f * a.square)
                x += dotPitch;
        }

        // Bitcrusher / lo-fi : paliers verticaux, et de petites tranches glitch (colonne décalée ou éteinte).
        if (a.steps > 0.0f)
        {
            const auto step = 1.0f + std::round (2.0f * a.steps);
            up = std::round (up / step) * step;
            down = std::round (down / step) * step;

            const auto glitch = hashOf (columnId, 4);

            if (glitch < 0.04f * a.steps)
                continue;

            if (glitch < 0.10f * a.steps)
                rowShift = hashOf (columnId, 5) < 0.5f ? -1 : 1;
        }

        const auto top = (int) std::floor (centreRow - up) + rowShift, bottom = (int) std::ceil (centreRow + down) + rowShift;
        const auto band = bands == 1 ? 0 : (int) ((float) bands * std::fmod ((float) c / (float) columns * 1.5f + irisPhase, 1.0f)) % bands;

        for (int row = juce::jmax (0, top); row <= juce::jmin (rows - 1, bottom); ++row)
        {
            const juce::Rectangle<float> dot (x, lane.getY() + (float) row * dotPitch, dotSize, dotSize);
            const bool edge = row == top || row == bottom;
            (transient || edge || (plateau && edge) ? peaks : body)[(size_t) band].add (dot);
            glow.add (dot.expanded (1.0f));

            // Chorus : copie fantôme décalée (deux points à gauche, un rang plus haut) qui dédouble la ligne.
            if (a.ghost > 0.0f && edge)
                ghost.add (dot.translated (-2.0f * dotPitch, -dotPitch));
        }
    }

    g.setColour (colour.withAlpha (0.16f));
    g.fillRectList (glow);

    if (! ghost.isEmpty())
    {
        g.setColour (colour.withAlpha (0.45f * a.ghost));
        g.fillRectList (ghost);
    }

    for (int b = 0; b < bands; ++b)
    {
        // Phaser : la teinte de chaque bande tourne d'un cran autour de la couleur de la ligne.
        auto bandColour = colour;

        if (bands > 1)
        {
            const auto shift = 0.14f * a.iris * std::sin (juce::MathConstants<float>::twoPi * (float) b / (float) bands);
            bandColour = colour.withRotatedHue (shift).withMultipliedBrightness (1.0f + 0.15f * a.iris * (float) (b % 2));
        }

        g.setColour (bandColour.withAlpha (output ? 0.72f : 0.55f));
        g.fillRectList (body[(size_t) b]);
        g.setColour (bandColour.brighter (0.25f));
        g.fillRectList (peaks[(size_t) b]);
    }
}
