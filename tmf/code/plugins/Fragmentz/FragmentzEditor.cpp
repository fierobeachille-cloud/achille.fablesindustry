#include "FragmentzEditor.h"

using namespace frz;

namespace
{
    const juce::Colour plotBg { 0xff101013 };

    void styleBox (juce::ComboBox& box)
    {
        box.setColour (juce::ComboBox::backgroundColourId, Mix::raised);
        box.setColour (juce::ComboBox::outlineColourId, Mix::line);
        box.setColour (juce::ComboBox::textColourId, Mix::ink);
        box.setColour (juce::ComboBox::arrowColourId, Mix::muted);
    }

    juce::String shortFreq (double f)
    {
        if (f >= 1000.0)
            return juce::String (f / 1000.0, f >= 10000.0 ? 1 : 2) + " kHz";
        return juce::String (f, f < 100.0 ? 1 : 0) + " Hz";
    }
}

//==============================================================================
EqGraph::EqGraph (FragmentzProcessor& p) : processor (p), state (p.getState())
{
    setRepaintsOnMouseActivity (false);
    startTimerHz (30);
}

EqGraph::~EqGraph()
{
    processor.analyzerWanted = false;
}

void EqGraph::setSelected (int band)
{
    if (band == selected)
        return;
    selected = band;
    if (onSelect)
        onSelect (band);
    repaint();
}

void EqGraph::setAnalyzer (Analyzer a)
{
    analyzer = a;
    for (auto& s : spectrumDb)
        std::fill (s.begin(), s.end(), -120.0f);
    repaint();
}

juce::Rectangle<float> EqGraph::plotArea() const { return getLocalBounds().toFloat().reduced (1.0f); }

float EqGraph::freqToX (double f) const noexcept
{
    const auto a = plotArea();
    return a.getX() + a.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0));
}

double EqGraph::xToFreq (float x) const noexcept
{
    const auto a = plotArea();
    return 20.0 * std::pow (1000.0, (double) ((x - a.getX()) / a.getWidth()));
}

float EqGraph::dbToY (double db) const noexcept
{
    const auto a = plotArea();
    return a.getCentreY() - (float) (db / rangeDb) * (a.getHeight() * 0.5f - 14.0f);
}

double EqGraph::yToDb (float y) const noexcept
{
    const auto a = plotArea();
    return (double) ((a.getCentreY() - y) / (a.getHeight() * 0.5f - 14.0f) * rangeDb);
}

float EqGraph::specToY (double db) const noexcept
{
    const auto a = plotArea();
    return a.getBottom() - (float) ((db + 90.0) / 96.0) * a.getHeight();
}

void EqGraph::resized()
{
    const int columns = juce::jmax (2, getWidth() / 2 + 1);
    columnFreq.resize ((size_t) columns);
    for (int c = 0; c < columns; ++c)
        columnFreq[(size_t) c] = xToFreq (plotArea().getX() + (float) c * 2.0f);
    for (auto& s : spectrumDb)
        s.assign ((size_t) columns, -120.0f);
}

juce::Point<float> EqGraph::nodePosition (int band) const
{
    const auto s = processor.getBandSettings (band, false);
    const auto a = plotArea();
    const float y = hasGain (s.type) ? dbToY (s.gainDb) : dbToY (0.0);
    return { freqToX (s.freq), juce::jlimit (a.getY() + 8.0f, a.getBottom() - 8.0f, y) };
}

int EqGraph::hitNode (juce::Point<float> p) const
{
    int best = -1;
    float bestD = 12.0f;
    // La bande choisie a la priorité si deux poignées se chevauchent.
    for (int k = 0; k < numBands; ++k)
    {
        const int b = (selected >= 0 ? (selected + k) % numBands : k);
        if (! processor.isBandOn (b))
            continue;
        const auto d = nodePosition (b).getDistanceFrom (p);
        if (d < bestD) { bestD = d; best = b; }
    }
    return best;
}

void EqGraph::setParam (int band, const char* suffix, float value)
{
    if (auto* p = state.getParameter (bandId (band, suffix)))
        p->setValueNotifyingHost (p->convertTo0to1 (value));
}

void EqGraph::beginGesture (int band)
{
    for (auto* s : { "freq", "gain", "q" })
        if (auto* p = state.getParameter (bandId (band, s)))
            p->beginChangeGesture();
}

void EqGraph::endGesture()
{
    if (dragging < 0)
        return;
    for (auto* s : { "freq", "gain", "q" })
        if (auto* p = state.getParameter (bandId (dragging, s)))
            p->endChangeGesture();
}

void EqGraph::mouseMove (const juce::MouseEvent& e)
{
    const auto h = hitNode (e.position);
    if (h != hovered)
    {
        hovered = h;
        setMouseCursor (h >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void EqGraph::mouseExit (const juce::MouseEvent&)
{
    hovered = -1;
    repaint();
}

void EqGraph::mouseDown (const juce::MouseEvent& e)
{
    const auto h = hitNode (e.position);
    if (e.mods.isPopupMenu())
    {
        if (h >= 0)
        {
            setSelected (h);
            showBandMenu (h);
        }
        return;
    }

    if (h < 0)
    {
        setSelected (-1);
        return;
    }

    setSelected (h);
    dragging = h;
    dragStart = nodePosition (h);
    dragStartQ = processor.getBandSettings (h, false).q;
    beginGesture (h);
}

void EqGraph::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0)
        return;

    const float k = e.mods.isShiftDown() ? 0.15f : 1.0f;   // Maj : réglage fin
    const auto offset = (e.position - e.mouseDownPosition) * k;
    const auto target = dragStart + offset;
    const auto s = processor.getBandSettings (dragging, false);

    setParam (dragging, "freq", (float) juce::jlimit (20.0, 20000.0, xToFreq (target.x)));
    if (hasGain (s.type))
        setParam (dragging, "gain", (float) juce::jlimit (-24.0, 24.0, yToDb (target.y)));
    else
        setParam (dragging, "q", (float) juce::jlimit (0.1, 18.0, dragStartQ * std::exp (-(double) offset.y / 60.0)));
    repaint();
}

void EqGraph::mouseUp (const juce::MouseEvent&)
{
    endGesture();
    dragging = -1;
}

void EqGraph::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto h = hitNode (e.position);
    if (h >= 0)
    {
        // Double-clic sur une poignée : la bande s'éteint.
        if (auto* p = state.getParameter (bandId (h, "on")))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (0.0f);
            p->endChangeGesture();
        }
        setSelected (-1);
        return;
    }

    int free = -1;
    for (int b = 0; b < numBands && free < 0; ++b)
        if (! processor.isBandOn (b))
            free = b;
    if (free < 0)
        return;

    const double f = juce::jlimit (20.0, 20000.0, xToFreq (e.position.x));
    const auto type = f < 30.0 ? BandType::lowCut : f > 17000.0 ? BandType::highCut : BandType::bell;
    setParam (free, "type", (float) (int) type);
    setParam (free, "freq", (float) f);
    setParam (free, "gain", type == BandType::bell ? (float) juce::jlimit (-24.0, 24.0, yToDb (e.position.y)) : 0.0f);
    setParam (free, "q", type == BandType::bell ? 1.0f : 0.71f);
    setParam (free, "dyn", 0.0f);
    setParam (free, "on", 1.0f);
    setSelected (free);
}

void EqGraph::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    const int band = hovered >= 0 ? hovered : selected;
    if (band < 0 || ! processor.isBandOn (band))
        return;
    const auto q = processor.getBandSettings (band, false).q;
    if (auto* p = state.getParameter (bandId (band, "q")))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) juce::jlimit (0.1, 18.0, q * std::exp ((double) w.deltaY * 1.2))));
        p->endChangeGesture();
    }
}

void EqGraph::showBandMenu (int band)
{
    const auto s = processor.getBandSettings (band, false);
    static const juce::StringArray types { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch", "Band Pass", "Tilt" };
    static const juce::StringArray stereo { "Stereo", "Left", "Right", "Mid", "Side" };
    juce::PopupMenu menu, typeMenu, slopeMenu, stereoMenu;
    for (int i = 0; i < types.size(); ++i)
        typeMenu.addItem (100 + i, types[i], true, (int) s.type == i);
    for (int i = 0; i < (int) slopeDb.size(); ++i)
        slopeMenu.addItem (200 + i, juce::String (slopeDb[(size_t) i]) + " dB/oct", true, s.slope == i);
    for (int i = 0; i < stereo.size(); ++i)
        stereoMenu.addItem (300 + i, stereo[i], true, processor.getBandStereo (band) == i);
    menu.addSectionHeader ("BAND " + juce::String (band + 1));
    menu.addSubMenu ("Type", typeMenu);
    menu.addSubMenu ("Slope", slopeMenu, isCut (s.type));
    menu.addSubMenu ("Stereo", stereoMenu);
    menu.addSeparator();
    menu.addItem (2, "Static (no dynamics)", std::abs (state.getRawParameterValue (bandId (band, "dyn"))->load()) > 0.05f);
    menu.addItem (1, "Remove band");

    juce::Component::SafePointer<EqGraph> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, band] (int r)
    {
        if (safe == nullptr || r == 0)
            return;
        auto set = [safe, band] (const char* suffix, float v)
        {
            if (auto* p = safe->state.getParameter (bandId (band, suffix)))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (p->convertTo0to1 (v));
                p->endChangeGesture();
            }
        };
        if (r == 1)        { set ("on", 0.0f); safe->setSelected (-1); }
        else if (r == 2)   set ("dyn", 0.0f);
        else if (r >= 300) set ("stereo", (float) (r - 300));
        else if (r >= 200) set ("slope", (float) (r - 200));
        else if (r >= 100) set ("type", (float) (r - 100));
    });
}

void EqGraph::timerCallback()
{
    processor.analyzerWanted = analyzer != Analyzer::off && isShowing();
    pullAnalyzer();
    repaint();
}

void EqGraph::pullAnalyzer()
{
    AnalyzerFifo* fifos[2] = { &processor.preFifo, &processor.postFifo };
    for (int k = 0; k < 2; ++k)
    {
        auto& r = ring[(size_t) k];
        int n;
        while ((n = fifos[k]->pull (pullTmp.data(), (int) pullTmp.size())) > 0)
            for (int i = 0; i < n; ++i)
            {
                r[(size_t) ringPos[(size_t) k]] = pullTmp[(size_t) i];
                ringPos[(size_t) k] = (ringPos[(size_t) k] + 1) % fftSize;
            }
    }

    if (analyzer == Analyzer::off || columnFreq.empty())
        return;

    const double sr = processor.getCurrentSampleRate();
    for (int k = analyzer == Analyzer::post ? 1 : 0; k < 2; ++k)
    {
        const auto& r = ring[(size_t) k];
        for (int i = 0; i < fftSize; ++i)
            fftData[(size_t) i] = r[(size_t) ((ringPos[(size_t) k] + i) % fftSize)];
        std::fill (fftData.begin() + fftSize, fftData.end(), 0.0f);
        window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);
        fft.performFrequencyOnlyForwardTransform (fftData.data(), true);

        auto& spec = spectrumDb[(size_t) k];
        const double binHz = sr / fftSize;
        const int columns = (int) columnFreq.size();
        for (int c = 0; c < columns; ++c)
        {
            const double f = columnFreq[(size_t) c];
            const double fLo = c > 0 ? std::sqrt (f * columnFreq[(size_t) c - 1]) : f;
            const double fHi = c + 1 < columns ? std::sqrt (f * columnFreq[(size_t) c + 1]) : f;
            const int b0 = juce::jlimit (1, fftSize / 2 - 1, (int) std::floor (fLo / binHz));
            const int b1 = juce::jlimit (1, fftSize / 2 - 1, (int) std::ceil (fHi / binHz));
            double mag;
            if (b1 - b0 <= 1)
            {
                const double pos = juce::jlimit (1.0, (double) fftSize / 2 - 2, f / binHz);
                const int i0 = (int) pos;
                const double t = pos - i0;
                mag = fftData[(size_t) i0] * (1.0 - t) + fftData[(size_t) i0 + 1] * t;
            }
            else
            {
                mag = 0.0;
                for (int b = b0; b <= b1; ++b)
                    mag = std::max (mag, (double) fftData[(size_t) b]);
            }
            // Fenêtre de Hann (gain 0,5) ; pente de +3 dB/octave autour de 1 kHz pour une lecture « à l'oreille ».
            const double db = 20.0 * std::log10 (std::max (1.0e-9, mag * 4.0 / fftSize)) + 3.0 * std::log2 (f / 1000.0);
            auto& v = spec[(size_t) c];
            v = db > v ? (float) (v + (db - v) * 0.7) : (float) std::max (db, (double) v - 1.4);
        }
    }
}

void EqGraph::paint (juce::Graphics& g)
{
    const auto a = plotArea();
    g.setColour (plotBg);
    g.fillRoundedRectangle (a, 10.0f);

    g.saveState();
    juce::Path clip;
    clip.addRoundedRectangle (a, 10.0f);
    g.reduceClipRegion (clip);

    // Grille : fréquences et dB.
    g.setFont (Mix::Fonts::text (11.0f, 500));
    for (double decade : { 10.0, 100.0, 1000.0, 10000.0 })
        for (int m = 1; m < 10; ++m)
        {
            const double f = decade * m;
            if (f < 20.0 || f > 20000.0)
                continue;
            const float x = freqToX (f);
            const bool major = m == 1 || m == 2 || m == 5;
            g.setColour (Mix::line.withAlpha (major ? 0.9f : 0.45f));
            g.drawVerticalLine (juce::roundToInt (x), a.getY(), a.getBottom());
            if (major && f >= 50.0)
            {
                g.setColour (Mix::off);
                const auto label = f >= 1000.0 ? juce::String ((int) (f / 1000.0)) + "k" : juce::String ((int) f);
                g.drawText (label, juce::Rectangle<float> (x + 3.0f, a.getBottom() - 16.0f, 40.0f, 14.0f), juce::Justification::centredLeft);
            }
        }
    const float step = rangeDb <= 6.0f ? 2.0f : rangeDb <= 12.0f ? 3.0f : 6.0f;
    for (float db = -rangeDb; db <= rangeDb + 0.01f; db += step)
    {
        const float y = dbToY (db);
        g.setColour (std::abs (db) < 0.01f ? Mix::line.brighter (0.5f) : Mix::line.withAlpha (0.7f));
        g.drawHorizontalLine (juce::roundToInt (y), a.getX(), a.getRight());
        g.setColour (Mix::off);
        g.drawText ((db > 0 ? "+" : "") + juce::String ((int) db), juce::Rectangle<float> (a.getRight() - 34.0f, y - 7.0f, 30.0f, 14.0f), juce::Justification::centredRight);
    }

    // Analyseur.
    const int columns = (int) columnFreq.size();
    if (analyzer != Analyzer::off && columns > 1)
    {
        auto specPath = [&] (const std::vector<float>& s, bool closed)
        {
            juce::Path p;
            for (int c = 0; c < columns; ++c)
            {
                const float x = a.getX() + (float) c * 2.0f;
                const float y = juce::jlimit (a.getY(), a.getBottom() + 2.0f, specToY (s[(size_t) c]));
                if (c == 0) { if (closed) { p.startNewSubPath (x, a.getBottom() + 2.0f); p.lineTo (x, y); } else p.startNewSubPath (x, y); }
                else p.lineTo (x, y);
            }
            if (closed) { p.lineTo (a.getX() + (float) (columns - 1) * 2.0f, a.getBottom() + 2.0f); p.closeSubPath(); }
            return p;
        };

        if (analyzer == Analyzer::prePost)
        {
            g.setColour (Mix::muted.withAlpha (0.28f));
            g.strokePath (specPath (spectrumDb[0], false), juce::PathStrokeType (1.0f));
        }
        const auto post = specPath (spectrumDb[1], true);
        juce::ColourGradient grad (Mix::violet.withAlpha (0.42f), 0.0f, a.getY() + a.getHeight() * 0.25f,
                                   Mix::violet3.withAlpha (0.10f), 0.0f, a.getBottom(), false);
        g.setGradientFill (grad);
        g.fillPath (post);
        g.setColour (Mix::violet2.withAlpha (0.35f));
        g.strokePath (specPath (spectrumDb[1], false), juce::PathStrokeType (1.0f));
    }

    // Courbes des bandes, courbe totale, part dynamique.
    const double sr = processor.getCurrentSampleRate();
    std::vector<double> total ((size_t) columns, 0.0), totalDyn ((size_t) columns, 0.0), band ((size_t) columns, 0.0);
    bool anyOn = false, anyDyn = false;
    const float zeroY = dbToY (0.0);

    for (int b = 0; b < numBands; ++b)
    {
        if (! processor.isBandOn (b))
            continue;
        anyOn = true;
        std::array<Biquad, maxSections> sec {};
        auto s = processor.getBandSettings (b, true);
        const int n = designBand (s, sr, sec);
        for (int c = 0; c < columns; ++c)
            band[(size_t) c] = bandMagnitudeDb (sec, n, columnFreq[(size_t) c], sr);

        const float dyn = processor.getBandDynamicGainDb (b);
        if (std::abs (dyn) > 0.05f && hasGain (s.type))
        {
            anyDyn = true;
            s.gainDb += dyn;
            const int nd = designBand (s, sr, sec);
            for (int c = 0; c < columns; ++c)
                totalDyn[(size_t) c] += bandMagnitudeDb (sec, nd, columnFreq[(size_t) c], sr);
        }
        else
            for (int c = 0; c < columns; ++c)
                totalDyn[(size_t) c] += band[(size_t) c];

        juce::Path fill, stroke;
        fill.startNewSubPath (a.getX(), zeroY);
        for (int c = 0; c < columns; ++c)
        {
            total[(size_t) c] += band[(size_t) c];
            const float x = a.getX() + (float) c * 2.0f;
            const float y = juce::jlimit (a.getY() - 4.0f, a.getBottom() + 4.0f, dbToY (band[(size_t) c]));
            fill.lineTo (x, y);
            if (c == 0) stroke.startNewSubPath (x, y); else stroke.lineTo (x, y);
        }
        fill.lineTo (a.getX() + (float) (columns - 1) * 2.0f, zeroY);
        fill.closeSubPath();

        const auto colour = Mix::bandColour (b);
        const bool sel = b == selected;
        g.setColour (colour.withAlpha (sel ? 0.26f : 0.10f));
        g.fillPath (fill);
        g.setColour (colour.withAlpha (sel ? 0.95f : 0.45f));
        g.strokePath (stroke, juce::PathStrokeType (sel ? 1.6f : 1.1f));
    }

    auto curve = [&] (const std::vector<double>& v)
    {
        juce::Path p;
        for (int c = 0; c < columns; ++c)
        {
            const float x = a.getX() + (float) c * 2.0f;
            const float y = juce::jlimit (a.getY() - 4.0f, a.getBottom() + 4.0f, dbToY (v[(size_t) c]));
            if (c == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        return p;
    };

    if (anyOn)
    {
        g.setColour (Mix::white);
        g.strokePath (curve (total), juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (anyDyn)
        {
            g.setColour (Mix::lime.withAlpha (0.9f));
            g.strokePath (curve (totalDyn), juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }
    else
    {
        g.setColour (Mix::muted.withAlpha (0.7f));
        g.setFont (Mix::Fonts::text (14.0f, 500));
        g.drawText ("Double-click to add a band", a.withTrimmedTop (a.getHeight() * 0.62f).withHeight (24.0f), juce::Justification::centred);
    }

    // Poignées.
    for (int b = 0; b < numBands; ++b)
    {
        if (! processor.isBandOn (b))
            continue;
        const auto p = nodePosition (b);
        const bool sel = b == selected, hov = b == hovered || b == dragging;
        const float r = hov ? 9.5f : 8.0f;
        if (std::abs (processor.getBandDynamicGainDb (b)) > 0.1f)
        {
            g.setColour (Mix::lime);
            g.drawEllipse (juce::Rectangle<float> (r * 2.0f + 8.0f, r * 2.0f + 8.0f).withCentre (p), 1.6f);
        }
        g.setColour (Mix::bandColour (b));
        g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (p));
        if (sel)
        {
            g.setColour (Mix::white);
            g.drawEllipse (juce::Rectangle<float> (r * 2.0f + 3.0f, r * 2.0f + 3.0f).withCentre (p), 2.0f);
        }
        g.setColour (Mix::ground);
        g.setFont (Mix::Fonts::text (11.5f, 700));
        g.drawText (juce::String (b + 1), juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (p), juce::Justification::centred);
    }

    // Valeurs de la poignée tenue ou survolée.
    const int shown = dragging >= 0 ? dragging : hovered;
    if (shown >= 0)
    {
        const auto s = processor.getBandSettings (shown, false);
        juce::String text = shortFreq (s.freq);
        if (hasGain (s.type))
            text << "   " << (s.gainDb > 0.04 ? "+" : "") << juce::String (s.gainDb, 1) << " dB";
        text << "   Q " << juce::String (s.q, 2);
        const auto font = Mix::Fonts::text (12.5f, 600);
        const float w = juce::GlyphArrangement::getStringWidth (font, text) + 18.0f;
        const auto p = nodePosition (shown);
        auto box = juce::Rectangle<float> (w, 22.0f).withCentre ({ p.x, p.y - 26.0f });
        if (box.getY() < a.getY() + 2.0f) box.setY (p.y + 16.0f);
        box = box.constrainedWithin (a.reduced (4.0f));
        g.setColour (Mix::ground.withAlpha (0.92f));
        g.fillRoundedRectangle (box, 11.0f);
        g.setColour (Mix::bandColour (shown));
        g.drawRoundedRectangle (box, 11.0f, 1.0f);
        g.setColour (Mix::white);
        g.setFont (font);
        g.drawText (text, box, juce::Justification::centred);
    }

    g.restoreState();
    g.setColour (Mix::line);
    g.drawRoundedRectangle (a, 10.0f, 1.0f);
}

//==============================================================================
BandPanel::BandPanel (FragmentzProcessor& p) : processor (p)
{
    onButton.setClickingTogglesState (true);
    for (auto* b : { &typeBox, &slopeBox, &stereoBox })
    {
        styleBox (*b);
        addChildComponent (*b);
    }
    typeBox.addItemList ({ "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch", "Band Pass", "Tilt" }, 1);
    slopeBox.addItemList ({ "6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct" }, 1);
    stereoBox.addItemList ({ "Stereo", "Left", "Right", "Mid", "Side" }, 1);
    addChildComponent (onButton);
}

void BandPanel::setBand (int newBand)
{
    if (newBand == band)
        return;
    band = newBand;
    onAttach.reset(); typeAttach.reset(); slopeAttach.reset(); stereoAttach.reset();
    freq.reset(); gain.reset(); q.reset(); dyn.reset(); thr.reset();

    const bool visible = band >= 0;
    for (auto* c : std::initializer_list<juce::Component*> { &onButton, &typeBox, &slopeBox, &stereoBox })
        c->setVisible (visible);

    if (visible)
    {
        auto& st = processor.getState();
        onAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (st, bandId (band, "on"), onButton);
        typeAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (st, bandId (band, "type"), typeBox);
        slopeAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (st, bandId (band, "slope"), slopeBox);
        stereoAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (st, bandId (band, "stereo"), stereoBox);
        addAndMakeVisible (*(freq = std::make_unique<Mix::Knob> (st, bandId (band, "freq"), "Freq")));
        addAndMakeVisible (*(gain = std::make_unique<Mix::Knob> (st, bandId (band, "gain"), "Gain")));
        addAndMakeVisible (*(q = std::make_unique<Mix::Knob> (st, bandId (band, "q"), "Q")));
        addAndMakeVisible (*(dyn = std::make_unique<Mix::Knob> (st, bandId (band, "dyn"), "Dynamic")));
        addAndMakeVisible (*(thr = std::make_unique<Mix::Knob> (st, bandId (band, "thr"), "Threshold")));
    }
    refresh();
    resized();
    repaint();
}

void BandPanel::refresh()
{
    if (band < 0)
        return;
    const auto s = processor.getBandSettings (band, false);
    const bool g = hasGain (s.type);
    gain->setEnabled (g);
    dyn->setEnabled (g);
    thr->setEnabled (g && std::abs (processor.getState().getRawParameterValue (bandId (band, "dyn"))->load()) > 0.05f);
    slopeBox.setEnabled (isCut (s.type));
}

void BandPanel::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (28);
    top.removeFromLeft (92);
    onButton.setBounds (top.removeFromLeft (56));
    top.removeFromLeft (8);
    typeBox.setBounds (top.removeFromLeft (128));
    top.removeFromLeft (8);
    slopeBox.setBounds (top.removeFromLeft (110));
    top.removeFromLeft (8);
    stereoBox.setBounds (top.removeFromLeft (96));

    r.removeFromTop (10);
    const int w = r.getWidth() / 5;
    int i = 0;
    for (auto* k : { freq.get(), gain.get(), q.get(), dyn.get(), thr.get() })
    {
        if (k != nullptr)
            k->setBounds (r.getX() + i * w, r.getY(), w, juce::jmin (r.getHeight(), 112));
        ++i;
    }
}

void BandPanel::paint (juce::Graphics& g)
{
    if (band < 0)
    {
        g.setColour (Mix::muted);
        g.setFont (Mix::Fonts::text (14.0f, 500));
        g.drawText ("Select a band, or double-click the curve to add one.", getLocalBounds().withTrimmedTop (40), juce::Justification::centredTop);
        return;
    }
    const auto c = Mix::bandColour (band);
    g.setColour (c);
    g.fillEllipse (2.0f, 8.0f, 12.0f, 12.0f);
    g.setColour (Mix::white);
    g.setFont (Mix::Fonts::label (17.0f));
    g.drawText ("BAND " + juce::String (band + 1), juce::Rectangle<int> (20, 0, 72, 28), juce::Justification::centredLeft);
}

//==============================================================================
FragmentzEditor::FragmentzEditor (FragmentzProcessor& p)
    : AudioProcessorEditor (p), processor (p), graph (p), bandPanel (p),
      amount (p.getState(), "amount", "Amount", true), drive (p.getState(), "drive", "Drive"), output (p.getState(), "output", "Output")
{
    setLookAndFeel (&look);
    addAndMakeVisible (content);
    content.setSize (baseW, baseH);

    content.addAndMakeVisible (presetBar);
    presetBar.onStep = [this] (int d)
    {
        const int n = FragmentzProcessor::getNumPresets();
        processor.loadPreset ((juce::jmax (0, processor.getPresetIndex()) + d + n) % n);
    };
    presetBar.onNameClicked = [this]
    {
        juce::PopupMenu menu;
        for (int i = 0; i < FragmentzProcessor::getNumPresets(); ++i)
            menu.addItem (i + 1, factoryPresets()[(size_t) i].name, true, i == processor.getPresetIndex());
        juce::Component::SafePointer<FragmentzEditor> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBar),
                            [safe] (int r) { if (safe != nullptr && r > 0) safe->processor.loadPreset (r - 1); });
    };

    content.addAndMakeVisible (graph);
    content.addAndMakeVisible (bandPanel);
    graph.onSelect = [this] (int b)
    {
        bandPanel.setBand (b);
        for (int i = 0; i < numBands; ++i)
            chips[(size_t) i].setToggleState (i == b, juce::dontSendNotification);
    };

    for (int i = 0; i < numBands; ++i)
    {
        auto& c = chips[(size_t) i];
        c.setButtonText (juce::String (i + 1));
        c.onClick = [this, i] { selectBand (i); };
        content.addAndMakeVisible (c);
    }

    rangeButton.onClick = [this]
    {
        const float r = graph.getRange();
        graph.setRange (r <= 6.0f ? 12.0f : r <= 12.0f ? 18.0f : r <= 18.0f ? 30.0f : 6.0f);
        rangeButton.setButtonText (juce::String::charToString (0x00b1) + juce::String ((int) graph.getRange()) + " dB");
    };
    rangeButton.setButtonText (juce::String::charToString (0x00b1) + "18 dB");
    analyzerButton.onClick = [this]
    {
        using A = EqGraph::Analyzer;
        const auto a = graph.getAnalyzer();
        const auto next = a == A::prePost ? A::post : a == A::post ? A::off : A::prePost;
        graph.setAnalyzer (next);
        analyzerButton.setButtonText (next == A::prePost ? "Analyzer: in + out" : next == A::post ? "Analyzer: out" : "Analyzer: off");
    };
    analyzerButton.setButtonText ("Analyzer: in + out");
    content.addAndMakeVisible (rangeButton);
    content.addAndMakeVisible (analyzerButton);

    content.addAndMakeVisible (amount);
    content.addAndMakeVisible (drive);
    content.addAndMakeVisible (output);
    styleBox (characterBox);
    characterBox.addItemList ({ "Clean", "Tube", "Console", "Tape" }, 1);
    characterAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.getState(), "character", characterBox);
    content.addAndMakeVisible (characterBox);

    // Disposition (taille de base 900 x 660).
    presetBar.setBounds (250, 40, 400, 66);
    graph.setBounds (20, 112, baseW - 40, 340);
    for (int i = 0; i < numBands; ++i)
        chips[(size_t) i].setBounds (20 + i * 34, 460, 30, 24);
    analyzerButton.setBounds (baseW - 20 - 168, 460, 168, 24);
    rangeButton.setBounds (baseW - 20 - 168 - 8 - 84, 460, 84, 24);
    bandPanel.setBounds (20, 496, 530, 150);
    drive.setBounds (566, 500, 88, 100);
    characterBox.setBounds (562, 604, 96, 24);
    amount.setBounds (676, 482, 124, 124);
    output.setBounds (806, 500, 88, 100);

    setResizable (true, true);
    setResizeLimits ((int) (baseW * 0.75f), (int) (baseH * 0.75f), baseW * 2, baseH * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
    startTimerHz (20);

    // Première bande allumée choisie d'office.
    for (int b = 0; b < numBands; ++b)
        if (processor.isBandOn (b)) { selectBand (b); break; }
    timerCallback();
}

FragmentzEditor::~FragmentzEditor()
{
    setLookAndFeel (nullptr);
}

void FragmentzEditor::selectBand (int band) { graph.setSelected (band); }

void FragmentzEditor::resized()
{
    const auto scale = (float) getWidth() / (float) baseW;
    content.setTransform (juce::AffineTransform::scale (scale));
    content.setBounds (0, 0, baseW, baseH);
}

void FragmentzEditor::paint (juce::Graphics& g)
{
    const auto scale = (float) getWidth() / (float) baseW;
    g.addTransform (juce::AffineTransform::scale (scale));
    Mix::paintBackground (g, { 0, 0, baseW, baseH });
    Mix::paintHeader (g, { 18, 14, baseW - 36, 24 }, "Fragmentz");

    // Amount : nom et valeur sous le grand bouton.
    const auto name = juce::String ("AMOUNT");
    const auto value = amount.valueText();
    const auto fName = Mix::Fonts::label (13.0f), fVal = Mix::Fonts::text (15.0f, 700);
    const auto wName = juce::GlyphArrangement::getStringWidth (fName, name);
    const auto wVal = juce::GlyphArrangement::getStringWidth (fVal, value);
    const float cx = (float) amount.getBounds().getCentreX();
    const float x0 = cx - (wName + 8.0f + wVal) * 0.5f;
    const float y = (float) amount.getBottom() + 2.0f;
    g.setColour (Mix::muted);
    g.setFont (fName);
    g.drawText (name, juce::Rectangle<float> (x0, y, wName + 2.0f, 20.0f), juce::Justification::centredLeft);
    g.setColour (Mix::white);
    g.setFont (fVal);
    g.drawText (value, juce::Rectangle<float> (x0 + wName + 8.0f, y, wVal + 4.0f, 20.0f), juce::Justification::centredLeft);

    Mix::paintLogo (g, juce::Rectangle<float> ((float) baseW - 128.0f, (float) baseH - 44.0f, 110.0f, 34.0f));
}

void FragmentzEditor::paintOverChildren (juce::Graphics& g)
{
    Mix::paintGrain (g, getLocalBounds());
}

void FragmentzEditor::timerCallback()
{
    const int idx = processor.getPresetIndex();
    presetBar.setPreset (factoryPresets()[(size_t) juce::jlimit (0, FragmentzProcessor::getNumPresets() - 1, idx)].name,
                         idx, FragmentzProcessor::getNumPresets(), processor.isModifiedFromPreset());
    for (int i = 0; i < numBands; ++i)
    {
        auto& c = chips[(size_t) i];
        const auto colour = processor.isBandOn (i) ? Mix::bandColour (i) : Mix::off;
        if (c.findColour (juce::TextButton::textColourOffId) != colour)
            c.setColour (juce::TextButton::textColourOffId, colour);
    }
    bandPanel.refresh();
    const float scale = (float) getWidth() / (float) baseW;
    repaint (juce::Rectangle<int> (600, amount.getBottom(), 260, 26).toFloat().transformedBy (juce::AffineTransform::scale (scale)).getSmallestIntegerContainer());
}
