#include "ReflektEditor.h"

using namespace rfk;

//==============================================================================
void DecayView::timerCallback()
{
    glow = std::max (std::sqrt (juce::jlimit (0.0f, 1.0f, processor.takeWetPeak())), glow * 0.9f);
    repaint();
}

void DecayView::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff101013));
    g.fillRoundedRectangle (r, 10.0f);

    const auto s = processor.getShape();
    auto& st = processor.getState();
    const bool freeze = st.getRawParameterValue ("freeze")->load() > 0.5f;
    const float window = juce::jlimit (1.0f, 25.0f, juce::jmax (s.lowT60, s.midT60) * 1.25f + s.predelay);
    const auto plot = r.reduced (14.0f, 30.0f);
    auto xFor = [&] (float t) { return plot.getX() + t / window * plot.getWidth(); };
    auto yFor = [&] (float db) { return plot.getY() + juce::jlimit (0.0f, 1.0f, -db / 60.0f) * plot.getHeight(); };

    // Grille : secondes.
    g.setFont (Mix::Fonts::text (11.0f, 500));
    const float step = window > 12.0f ? 4.0f : window > 5.0f ? 2.0f : window > 2.0f ? 0.5f : 0.25f;
    for (float t = step; t < window; t += step)
    {
        g.setColour (Mix::line.withAlpha (0.7f));
        g.drawVerticalLine (juce::roundToInt (xFor (t)), plot.getY(), plot.getBottom());
        g.setColour (Mix::off);
        g.drawText (juce::String (t, step < 1.0f ? 2 : 0) + " s", juce::Rectangle<float> (xFor (t) + 3.0f, plot.getBottom() + 2.0f, 50.0f, 14.0f), juce::Justification::centredLeft);
    }

    // Trois bandes : grave, médium, aigu (déclin de 60 dB en T60), après le pré-délai.
    const float levelDb = juce::Decibels::gainToDecibels (juce::jmax (s.wet, 0.001f));
    const struct { float t60; juce::Colour c; } bandsDraw[3] { { s.lowT60, Mix::violet3.brighter (0.4f) }, { s.midT60, Mix::violet2 }, { s.highT60, Mix::lilac } };
    for (const auto& b : bandsDraw)
    {
        juce::Path p;
        const float x0 = xFor (s.predelay);
        p.startNewSubPath (x0, plot.getBottom());
        p.lineTo (x0, yFor (levelDb));
        const float tEnd = freeze ? window : juce::jmin (window - s.predelay, b.t60 * (60.0f + levelDb) / 60.0f);
        p.lineTo (xFor (s.predelay + juce::jmax (0.0f, tEnd)), freeze ? yFor (levelDb) : plot.getBottom());
        if (freeze) p.lineTo (xFor (window), plot.getBottom());
        p.closeSubPath();
        g.setColour (b.c.withAlpha (0.22f));
        g.fillPath (p);
        g.setColour (b.c.withAlpha (0.9f));
        g.strokePath (p, juce::PathStrokeType (1.4f));
    }

    // Niveau en direct (lime).
    if (glow > 0.01f)
    {
        const float h = glow * plot.getHeight();
        g.setColour (Mix::lime);
        g.fillRoundedRectangle (plot.getX() - 2.0f, plot.getBottom() - h, 4.0f, h, 2.0f);
    }

    g.setFont (Mix::Fonts::text (12.5f, 600));
    g.setColour (Mix::ink);
    g.drawText (juce::String (s.midT60, s.midT60 < 10.0f ? 2 : 1) + " s   pre " + juce::String (juce::roundToInt (s.predelay * 1000.0f)) + " ms",
                r.reduced (12.0f, 8.0f).removeFromTop (16.0f), juce::Justification::centredLeft);
    static const char* spaces[] { "PLATE", "HALL", "ROOM", "CLOUD" };
    static const char* eras[] { "1978", "1986", "NOW" };
    g.setFont (Mix::Fonts::label (13.0f));
    g.setColour (freeze ? Mix::lime : Mix::muted);
    g.drawText (juce::String (spaces[juce::jlimit (0, 3, juce::roundToInt (st.getRawParameterValue ("space")->load()))]) + "  "
                    + eras[juce::jlimit (0, 2, juce::roundToInt (st.getRawParameterValue ("era")->load()))] + (freeze ? "  FREEZE" : ""),
                r.reduced (12.0f, 8.0f).removeFromTop (16.0f), juce::Justification::centredRight);

    g.setColour (Mix::line);
    g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);
}

//==============================================================================
ChoiceRow::ChoiceRow (juce::AudioProcessorValueTreeState& s, const juce::String& paramId) : state (s), id (paramId)
{
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (id)))
        for (int i = 0; i < p->choices.size(); ++i)
        {
            auto* b = buttons.add (new juce::TextButton (p->choices[i]));
            b->onClick = [this, i]
            {
                if (auto* prm = state.getParameter (id))
                {
                    prm->beginChangeGesture();
                    prm->setValueNotifyingHost (prm->convertTo0to1 ((float) i));
                    prm->endChangeGesture();
                }
                refresh();
            };
            addAndMakeVisible (b);
        }
    refresh();
}

void ChoiceRow::refresh()
{
    const int v = juce::roundToInt (state.getRawParameterValue (id)->load());
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setToggleState (i == v, juce::dontSendNotification);
}

void ChoiceRow::resized()
{
    const int n = buttons.size();
    if (n == 0) return;
    const int gap = 6;
    const int w = (getWidth() - gap * (n - 1)) / n;
    for (int i = 0; i < n; ++i)
        buttons[i]->setBounds (i * (w + gap), 0, w, getHeight());
}

//==============================================================================
ReflektEditor::ReflektEditor (ReflektProcessor& p)
    : AudioProcessorEditor (p), processor (p), decayView (p),
      spaceRow (p.getState(), "space"), eraRow (p.getState(), "era"),
      size (p.getState(), "size", "Size"), tone (p.getState(), "tone", "Tone"), bass (p.getState(), "bass", "Low decay"),
      damping (p.getState(), "damping", "High decay"), width (p.getState(), "width", "Width"), modulation (p.getState(), "modulation", "Motion"),
      predelay (p.getState(), "predelay", "Pre-delay"), amount (p.getState(), "amount", "Amount", true), decay (p.getState(), "decay", "Decay")
{
    setLookAndFeel (&look);
    addAndMakeVisible (content);
    content.setSize (baseW, baseH);

    presetBar.onStep = [this] (int d)
    {
        const int n = ReflektProcessor::getNumPresets();
        processor.loadPreset ((juce::jmax (0, processor.getPresetIndex()) + d + n) % n);
    };
    presetBar.onNameClicked = [this]
    {
        juce::PopupMenu menu;
        for (int i = 0; i < ReflektProcessor::getNumPresets(); ++i)
            menu.addItem (i + 1, factoryPresets()[(size_t) i].name, true, i == processor.getPresetIndex());
        juce::Component::SafePointer<ReflektEditor> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBar),
                            [safe] (int r) { if (safe != nullptr && r > 0) safe->processor.loadPreset (r - 1); });
    };

    freezeButton.setClickingTogglesState (true);
    freezeAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.getState(), "freeze", freezeButton);

    for (auto* c : std::initializer_list<juce::Component*> { &presetBar, &decayView, &spaceRow, &eraRow, &freezeButton, &size, &tone, &bass,
                                                            &damping, &width, &modulation, &predelay, &amount, &decay })
        content.addAndMakeVisible (c);

    presetBar.setBounds (14, 48, baseW - 28, 76);
    decayView.setBounds (20, 134, baseW - 40, 184);
    spaceRow.setBounds (20, 328, baseW - 40, 26);
    eraRow.setBounds (20, 362, 270, 26);
    freezeButton.setBounds (300, 362, baseW - 320, 26);
    const int kw = (baseW - 40) / 6;
    int i = 0;
    for (auto* k : { &size, &tone, &bass, &damping, &width, &modulation })
        k->setBounds (20 + kw * i++, 402, kw, 92);
    predelay.setBounds (16, 530, 92, 96);
    amount.setBounds ((baseW - 132) / 2, 506, 132, 132);
    decay.setBounds (baseW - 108, 530, 92, 96);

    setResizable (true, true);
    setResizeLimits ((int) (baseW * 0.75f), (int) (baseH * 0.75f), baseW * 2, baseH * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
    timerCallback();
    startTimerHz (20);
}

ReflektEditor::~ReflektEditor() { setLookAndFeel (nullptr); }

void ReflektEditor::resized()
{
    const auto scale = (float) getWidth() / (float) baseW;
    content.setTransform (juce::AffineTransform::scale (scale));
    content.setBounds (0, 0, baseW, baseH);
}

void ReflektEditor::paint (juce::Graphics& g)
{
    const auto scale = (float) getWidth() / (float) baseW;
    g.addTransform (juce::AffineTransform::scale (scale));
    Mix::paintBackground (g, { 0, 0, baseW, baseH });
    Mix::paintHeader (g, { 18, 14, baseW - 36, 24 }, "Reflekt");

    const auto name = juce::String ("AMOUNT");
    const auto value = amount.valueText();
    const auto fName = Mix::Fonts::label (13.0f), fVal = Mix::Fonts::text (15.0f, 700);
    const auto wName = juce::GlyphArrangement::getStringWidth (fName, name);
    const auto wVal = juce::GlyphArrangement::getStringWidth (fVal, value);
    const float x0 = (float) baseW * 0.5f - (wName + 8.0f + wVal) * 0.5f;
    const float y = (float) amount.getBottom() + 2.0f;
    g.setColour (Mix::muted);
    g.setFont (fName);
    g.drawText (name, juce::Rectangle<float> (x0, y, wName + 2.0f, 20.0f), juce::Justification::centredLeft);
    g.setColour (Mix::white);
    g.setFont (fVal);
    g.drawText (value, juce::Rectangle<float> (x0 + wName + 8.0f, y, wVal + 4.0f, 20.0f), juce::Justification::centredLeft);

    Mix::paintLogo (g, juce::Rectangle<float> ((float) baseW - 128.0f, (float) baseH - 44.0f, 110.0f, 34.0f));
}

void ReflektEditor::paintOverChildren (juce::Graphics& g) { Mix::paintGrain (g, getLocalBounds()); }

void ReflektEditor::timerCallback()
{
    const int idx = processor.getPresetIndex();
    presetBar.setPreset (factoryPresets()[(size_t) juce::jlimit (0, ReflektProcessor::getNumPresets() - 1, idx)].name,
                         idx, ReflektProcessor::getNumPresets(), processor.isModifiedFromPreset());
    spaceRow.refresh();
    eraRow.refresh();
    const float scale = (float) getWidth() / (float) baseW;
    repaint (juce::Rectangle<int> (100, amount.getBottom(), 220, 26).toFloat().transformedBy (juce::AffineTransform::scale (scale)).getSmallestIntegerContainer());
}
