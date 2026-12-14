#include "ThrowzEditor.h"

using namespace thz;

namespace
{
    void setParam (juce::AudioProcessorValueTreeState& s, const char* id, bool on)
    {
        if (auto* p = s.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (on ? 1.0f : 0.0f);
            p->endChangeGesture();
        }
    }

    bool isOn (juce::AudioProcessorValueTreeState& s, const char* id) { return s.getRawParameterValue (id)->load() > 0.5f; }
}

//==============================================================================
ThrowPad::ThrowPad (ThrowzProcessor& p) : processor (p)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setTitle ("Throw");
    startTimerHz (30);
}

void ThrowPad::setThrow (bool on) { setParam (processor.getState(), "throw", on); }

void ThrowPad::setKill (bool on)
{
    killDown = on;
    setParam (processor.getState(), "kill", on);
}

void ThrowPad::mouseDown (const juce::MouseEvent& e)
{
    auto& st = processor.getState();
    if (e.mods.isPopupMenu())
    {
        setThrow (false);
        setKill (true);   // clic droit maintenu = KILL
        return;
    }
    setThrow (isOn (st, "latch") ? ! isOn (st, "throw") : true);
}

void ThrowPad::mouseUp (const juce::MouseEvent&)
{
    if (killDown)
    {
        setKill (false);
        return;
    }
    if (! isOn (processor.getState(), "latch"))
        setThrow (false);
}

void ThrowPad::timerCallback()
{
    history[(size_t) head] = std::sqrt (juce::jlimit (0.0f, 1.0f, processor.takeWetPeak()));
    head = (head + 1) % (int) history.size();
    send = processor.getSendLevel();
    repaint();
}

void ThrowPad::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    auto& st = processor.getState();
    const bool throwing = isOn (st, "throw");

    g.setColour (juce::Colour (0xff101013));
    g.fillRoundedRectangle (r, 10.0f);
    if (send > 0.001f)
    {
        juce::ColourGradient glow (Mix::violet.withAlpha (0.55f * send), r.getCentreX(), r.getCentreY(),
                                   Mix::violet3.withAlpha (0.0f), r.getX(), r.getY(), true);
        g.setGradientFill (glow);
        g.fillRoundedRectangle (r, 10.0f);
    }

    // Le retour en direct : barres qui défilent (la plus récente à droite).
    const auto plot = r.reduced (14.0f, 30.0f);
    const int count = (int) history.size();
    const float bw = plot.getWidth() / (float) count;
    for (int i = 0; i < count; ++i)
    {
        const float v = history[(size_t) ((head + i) % count)];
        if (v < 0.005f) continue;
        const float h = v * plot.getHeight();
        g.setColour ((i == count - 1 ? Mix::lime : Mix::lilac).withAlpha (0.25f + 0.45f * (float) i / (float) count));
        g.fillRect (plot.getX() + bw * (float) i + 0.5f, plot.getCentreY() - h * 0.5f, juce::jmax (1.0f, bw - 1.0f), h);
    }

    // THROW en très grand.
    g.setColour (throwing ? Mix::white : Mix::ink.withAlpha (0.85f));
    g.setFont (Mix::Fonts::title (r.getHeight() * 0.42f));
    g.drawText ("THROW", r.reduced (10.0f), juce::Justification::centred);

    // Haut : mode et temps ; état. Bas : mode d'emploi.
    static const char* modes[] { "PLATE", "HALL", "CLOUD", "ECHO", "PING", "ECHO+VERB" };
    const int mode = juce::jlimit (0, 5, juce::roundToInt (st.getRawParameterValue ("mode")->load()));
    auto top = r.reduced (12.0f, 8.0f).removeFromTop (16.0f);
    g.setFont (Mix::Fonts::label (13.0f));
    g.setColour (Mix::muted);
    g.drawText (juce::String (modes[mode]) + "  " + st.getParameter ("division")->getCurrentValueAsText(), top, juce::Justification::centredLeft);
    juce::StringArray flags;
    if (isOn (st, "reverse")) flags.add ("REVERSE");
    if (isOn (st, "hold")) flags.add ("HOLD");
    if (isOn (st, "always")) flags.add ("ALWAYS");
    g.setColour (flags.isEmpty() ? Mix::muted : Mix::lime);
    g.drawText (flags.joinIntoString ("  "), top, juce::Justification::centredRight);

    g.setFont (Mix::Fonts::text (11.5f, 500));
    g.setColour (Mix::off);
    g.drawText (juce::String (isOn (st, "latch") ? "clic : throw on / off" : "maintenir le clic : throw") + "   -   clic droit : kill",
                r.reduced (12.0f, 8.0f).removeFromBottom (14.0f), juce::Justification::centred);

    g.setColour (throwing ? Mix::lime : Mix::line);
    g.drawRoundedRectangle (r.reduced (throwing ? 1.0f : 0.5f), 10.0f, throwing ? 2.0f : 1.0f);
}

//==============================================================================
Dropdown::Dropdown (juce::String labelText, juce::StringArray items, std::function<int()> getter, std::function<void (int)> setter)
    : label (labelText.toUpperCase()), choices (items), get (std::move (getter)), set (std::move (setter))
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setTitle (labelText);
}

void Dropdown::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    const auto radius = juce::jmin (r.getHeight() * 0.5f, 10.0f);
    g.setColour (isMouseOver() ? Mix::raised.brighter (0.1f) : Mix::raised);
    g.fillRoundedRectangle (r, radius);
    g.setColour (Mix::line.brighter (0.2f));
    g.drawRoundedRectangle (r, radius, 1.2f);

    auto area = getLocalBounds().reduced (12, 0);
    auto chevron = area.removeFromRight (12).toFloat().withSizeKeepingCentre (10.0f, 6.0f);
    juce::Path p;
    p.startNewSubPath (chevron.getX(), chevron.getY());
    p.lineTo (chevron.getCentreX(), chevron.getBottom());
    p.lineTo (chevron.getRight(), chevron.getY());
    g.setColour (Mix::lime);
    g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const auto fLabel = Mix::Fonts::label (11.5f);
    const auto wLabel = (int) std::ceil (juce::GlyphArrangement::getStringWidth (fLabel, label));
    g.setColour (Mix::muted);
    g.setFont (fLabel);
    if (label.isNotEmpty())
        g.drawText (label, area.removeFromLeft (wLabel + 8), juce::Justification::centredLeft);
    g.setColour (Mix::white);
    g.setFont (Mix::Fonts::label (15.0f));
    g.drawFittedText (choices[juce::jlimit (0, choices.size() - 1, get())].toUpperCase(), area, juce::Justification::centredLeft, 1, 0.8f);
}

void Dropdown::mouseDown (const juce::MouseEvent&)
{
    juce::PopupMenu menu;
    const int current = get();
    for (int i = 0; i < choices.size(); ++i)
        menu.addItem (i + 1, choices[i], true, i == current);
    juce::Component::SafePointer<Dropdown> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()),
                        [safe] (int r)
                        {
                            if (safe != nullptr && r > 0)
                            {
                                safe->set (r - 1);
                                safe->repaint();
                            }
                        });
}

//==============================================================================
ThrowzEditor::ThrowzEditor (ThrowzProcessor& p)
    : AudioProcessorEditor (p), processor (p), pad (p),
      modeMenu ("Mode", { "Plate", "Hall", "Cloud", "Echo", "Ping-pong", "Echo + Verb" },
                [&p] { return juce::roundToInt (p.getState().getRawParameterValue ("mode")->load()); },
                [&p] (int i)
                {
                    if (auto* prm = p.getState().getParameter ("mode"))
                    {
                        prm->beginChangeGesture();
                        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) i));
                        prm->endChangeGesture();
                    }
                }),
      // Déclenchement : Tenir (clic tenu), Latch (un clic allume, un autre éteint), Toujours (envoi permanent).
      triggerMenu ({}, { "Tenir", "Latch", "Toujours" },
                   [&p] { return isOn (p.getState(), "always") ? 2 : isOn (p.getState(), "latch") ? 1 : 0; },
                   [&p] (int i)
                   {
                       setParam (p.getState(), "latch", i == 1);
                       setParam (p.getState(), "always", i == 2);
                   }),
      time (p.getState(), "division", "Time"), length (p.getState(), "length", "Length"), lowCut (p.getState(), "lowcut", "Low cut"),
      highCut (p.getState(), "highcut", "High cut"), duck (p.getState(), "duck", "Duck"),
      swell (p.getState(), "swell", "Swell"), level (p.getState(), "level", "Level", true), dryCut (p.getState(), "drycut", "Dry cut")
{
    setLookAndFeel (&look);
    addAndMakeVisible (content);
    content.setSize (baseW, baseH);

    presetBar.onStep = [this] (int d)
    {
        const int n = ThrowzProcessor::getNumPresets();
        processor.loadPreset ((juce::jmax (0, processor.getPresetIndex()) + d + n) % n);
    };
    presetBar.onNameClicked = [this]
    {
        juce::PopupMenu menu;
        for (int i = 0; i < ThrowzProcessor::getNumPresets(); ++i)
            menu.addItem (i + 1, factoryPresets()[(size_t) i].name, true, i == processor.getPresetIndex());
        juce::Component::SafePointer<ThrowzEditor> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBar),
                            [safe] (int r) { if (safe != nullptr && r > 0) safe->processor.loadPreset (r - 1); });
    };

    for (const auto& [b, id] : { std::pair<juce::TextButton*, const char*> { &reverseButton, "reverse" }, { &holdButton, "hold" } })
    {
        b->setClickingTogglesState (true);
        attachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.getState(), id, *b));
    }
    reverseButton.setTooltip ("Retourne la traîne : elle monte jusqu'au temps suivant");
    holdButton.setTooltip ("Fige la traîne");

    for (auto* c : std::initializer_list<juce::Component*> { &presetBar, &pad, &modeMenu, &triggerMenu, &reverseButton, &holdButton,
                                                            &time, &length, &lowCut, &highCut, &duck, &swell, &level, &dryCut })
        content.addAndMakeVisible (c);

    presetBar.setBounds (14, 48, baseW - 28, 76);
    pad.setBounds (20, 134, baseW - 40, 212);
    modeMenu.setBounds (20, 358, 136, 32);
    triggerMenu.setBounds (162, 358, 98, 32);
    reverseButton.setBounds (266, 358, 72, 32);
    holdButton.setBounds (344, 358, 56, 32);
    const int kw = (baseW - 40) / 5;
    int i = 0;
    for (auto* k : { &time, &length, &lowCut, &highCut, &duck })
        k->setBounds (20 + kw * i++, 402, kw, 92);
    swell.setBounds (16, 530, 92, 96);
    level.setBounds ((baseW - 132) / 2, 506, 132, 132);
    dryCut.setBounds (baseW - 108, 530, 92, 96);

    setResizable (true, true);
    setResizeLimits ((int) (baseW * 0.75f), (int) (baseH * 0.75f), baseW * 2, baseH * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
    timerCallback();
    startTimerHz (20);
}

ThrowzEditor::~ThrowzEditor() { setLookAndFeel (nullptr); }

void ThrowzEditor::resized()
{
    const auto scale = (float) getWidth() / (float) baseW;
    content.setTransform (juce::AffineTransform::scale (scale));
    content.setBounds (0, 0, baseW, baseH);
}

void ThrowzEditor::paint (juce::Graphics& g)
{
    const auto scale = (float) getWidth() / (float) baseW;
    g.addTransform (juce::AffineTransform::scale (scale));
    Mix::paintBackground (g, { 0, 0, baseW, baseH });
    Mix::paintHeader (g, { 18, 14, baseW - 36, 24 }, "Throwz");

    const auto name = juce::String ("LEVEL");
    const auto value = level.valueText();
    const auto fName = Mix::Fonts::label (13.0f), fVal = Mix::Fonts::text (15.0f, 700);
    const auto wName = juce::GlyphArrangement::getStringWidth (fName, name);
    const auto wVal = juce::GlyphArrangement::getStringWidth (fVal, value);
    const float x0 = (float) baseW * 0.5f - (wName + 8.0f + wVal) * 0.5f;
    const float y = (float) level.getBottom() + 2.0f;
    g.setColour (Mix::muted);
    g.setFont (fName);
    g.drawText (name, juce::Rectangle<float> (x0, y, wName + 2.0f, 20.0f), juce::Justification::centredLeft);
    g.setColour (Mix::white);
    g.setFont (fVal);
    g.drawText (value, juce::Rectangle<float> (x0 + wName + 8.0f, y, wVal + 4.0f, 20.0f), juce::Justification::centredLeft);

    Mix::paintLogo (g, juce::Rectangle<float> ((float) baseW - 128.0f, (float) baseH - 44.0f, 110.0f, 34.0f));
}

void ThrowzEditor::paintOverChildren (juce::Graphics& g) { Mix::paintGrain (g, getLocalBounds()); }

void ThrowzEditor::timerCallback()
{
    const int idx = processor.getPresetIndex();
    presetBar.setPreset (factoryPresets()[(size_t) juce::jlimit (0, ThrowzProcessor::getNumPresets() - 1, idx)].name,
                         idx, ThrowzProcessor::getNumPresets(), processor.isModifiedFromPreset());
    modeMenu.repaint();
    triggerMenu.repaint();
    const float scale = (float) getWidth() / (float) baseW;
    repaint (juce::Rectangle<int> (100, level.getBottom(), 220, 26).toFloat().transformedBy (juce::AffineTransform::scale (scale)).getSmallestIntegerContainer());
}
