#include "EkozEditor.h"

using namespace ekz;

//==============================================================================
void EchoView::timerCallback()
{
    const float p = processor.takeWetPeak();
    glow = std::max (std::sqrt (juce::jlimit (0.0f, 1.0f, p)), glow * 0.86f);
    phase += 1.0 / 30.0;
    repaint();
}

void EchoView::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff101013));
    g.fillRoundedRectangle (r, 10.0f);

    auto& st = processor.getState();
    const double T = processor.getDelaySeconds();
    const auto engine = (Engine) juce::roundToInt (st.getRawParameterValue ("engine")->load());
    const float age = st.getRawParameterValue ("age")->load() * 0.01f;
    const double window = juce::jlimit (0.8, 6.5, T * 9.0);
    const auto echoes = processor.predictEchoes (window);

    const auto plot = r.reduced (14.0f, 30.0f);
    const float mid = plot.getCentreY();
    auto xFor = [&] (double t) { return plot.getX() + (float) (t / window) * plot.getWidth(); };

    // Bande (ou ligne de la puce) : trait central, graduations à chaque T.
    g.setColour (Mix::line);
    g.drawHorizontalLine (juce::roundToInt (mid), plot.getX(), plot.getRight());
    for (double t = T; t < window; t += T)
        g.fillRect (xFor (t) - 0.5f, mid - 3.0f, 1.0f, 6.0f);

    // Tête de lecture : le temps qui passe (lime : ce qui bouge maintenant).
    const double play = std::fmod (phase, window);

    for (const auto& e : echoes)
    {
        const float db = juce::Decibels::gainToDecibels (e.level, -60.0f);
        const float h = juce::jlimit (0.0f, 1.0f, (db + 54.0f) / 54.0f) * plot.getHeight() * 0.5f;
        if (h < 1.0f)
            continue;
        const float x = xFor (e.time);
        // L'usure étale les répétitions (bande, puce, nuage).
        const float smear = 5.0f + (engine == Engine::diffuse ? 10.0f : age * 6.0f) * (float) (e.time / window + 0.2);
        const bool near = std::abs (e.time - play) < window * 0.012;
        juce::ColourGradient grad ((near ? Mix::lime : Mix::violet2).withAlpha (0.95f), x, mid - h,
                                   (near ? Mix::lime : Mix::violet2).withAlpha (0.95f), x, mid + h, false);
        grad.addColour (0.5, Mix::violet3.withAlpha (0.6f));
        g.setGradientFill (grad);
        g.fillRoundedRectangle (x - smear * 0.5f, mid - h, smear, h * 2.0f, smear * 0.5f);
    }

    // Le son qui entre (à gauche), en lime.
    const float gh = glow * plot.getHeight() * 0.5f;
    if (gh > 1.0f)
    {
        g.setColour (Mix::lime);
        g.fillRoundedRectangle (plot.getX() - 2.0f, mid - gh, 4.0f, gh * 2.0f, 2.0f);
    }
    g.setColour (Mix::lime.withAlpha (0.8f));
    g.fillEllipse (xFor (play) - 3.0f, mid - 3.0f, 6.0f, 6.0f);

    // Légendes : temps et moteur.
    g.setFont (Mix::Fonts::text (12.5f, 600));
    g.setColour (Mix::ink);
    juce::String timeText;
    if (st.getRawParameterValue ("sync")->load() > 0.5f)
        timeText << divisions()[(size_t) juce::jlimit (0, (int) divisions().size() - 1, juce::roundToInt (st.getRawParameterValue ("division")->load()))].name << "   ";
    timeText << juce::roundToInt (T * 1000.0) << " ms";
    g.drawText (timeText, r.reduced (12.0f, 8.0f).removeFromTop (16.0f), juce::Justification::centredLeft);
    g.setColour (Mix::muted);
    static const char* names[] { "TAPE", "BBD", "DIGITAL", "DIFFUSE" };
    g.setFont (Mix::Fonts::label (13.0f));
    g.drawText (names[(int) engine], r.reduced (12.0f, 8.0f).removeFromTop (16.0f), juce::Justification::centredRight);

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

ChoiceRow::~ChoiceRow() = default;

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
EkozEditor::EkozEditor (EkozProcessor& p)
    : AudioProcessorEditor (p), processor (p), echoes (p),
      engineRow (p.getState(), "engine"), stereoRow (p.getState(), "stereo"),
      repeats (p.getState(), "repeats", "Repeats"), tone (p.getState(), "tone", "Tone"), duck (p.getState(), "duck", "Duck"),
      level (p.getState(), "output", "Echo level"), amount (p.getState(), "amount", "Amount", true),
      division (p.getState(), "division", "Time"), timeMs (p.getState(), "time", "Time"), age (p.getState(), "age", "Age")
{
    setLookAndFeel (&look);
    addAndMakeVisible (content);
    content.setSize (baseW, baseH);

    presetBar.onStep = [this] (int d)
    {
        const int n = EkozProcessor::getNumPresets();
        processor.loadPreset ((juce::jmax (0, processor.getPresetIndex()) + d + n) % n);
    };
    presetBar.onNameClicked = [this]
    {
        juce::PopupMenu menu;
        for (int i = 0; i < EkozProcessor::getNumPresets(); ++i)
            menu.addItem (i + 1, factoryPresets()[(size_t) i].name, true, i == processor.getPresetIndex());
        juce::Component::SafePointer<EkozEditor> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBar),
                            [safe] (int r) { if (safe != nullptr && r > 0) safe->processor.loadPreset (r - 1); });
    };

    headsBox.addItemList ({ "Heads 1", "Heads 2", "Heads 3", "Heads 1+2", "Heads 2+3", "Heads 1+3", "Heads 1+2+3" }, 1);
    headsBox.setColour (juce::ComboBox::backgroundColourId, Mix::raised);
    headsBox.setColour (juce::ComboBox::outlineColourId, Mix::line);
    headsBox.setColour (juce::ComboBox::textColourId, Mix::ink);
    headsBox.setColour (juce::ComboBox::arrowColourId, Mix::muted);
    headsBox.setTooltip ("Tape heads: echoes at T, 2T and 3T");
    headsAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.getState(), "heads", headsBox);

    syncButton.setClickingTogglesState (true);
    syncAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.getState(), "sync", syncButton);

    for (auto* c : std::initializer_list<juce::Component*> { &presetBar, &echoes, &engineRow, &stereoRow, &headsBox, &repeats, &tone, &duck,
                                                            &level, &amount, &division, &timeMs, &age, &syncButton })
        content.addAndMakeVisible (c);

    presetBar.setBounds (14, 48, baseW - 28, 76);
    echoes.setBounds (20, 134, baseW - 40, 184);
    engineRow.setBounds (20, 328, baseW - 40, 26);
    stereoRow.setBounds (20, 362, 250, 26);
    headsBox.setBounds (280, 362, baseW - 300, 26);
    const int kw = (baseW - 40) / 4;
    repeats.setBounds (20, 400, kw, 96);
    tone.setBounds (20 + kw, 400, kw, 96);
    duck.setBounds (20 + kw * 2, 400, kw, 96);
    level.setBounds (20 + kw * 3, 400, kw, 96);
    division.setBounds (16, 530, 92, 96);
    timeMs.setBounds (16, 530, 92, 96);
    syncButton.setBounds (28, 630, 68, 22);
    amount.setBounds ((baseW - 132) / 2, 506, 132, 132);
    age.setBounds (baseW - 108, 530, 92, 96);

    setResizable (true, true);
    setResizeLimits ((int) (baseW * 0.75f), (int) (baseH * 0.75f), baseW * 2, baseH * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
    timerCallback();
    startTimerHz (20);
}

EkozEditor::~EkozEditor() { setLookAndFeel (nullptr); }

void EkozEditor::resized()
{
    const auto scale = (float) getWidth() / (float) baseW;
    content.setTransform (juce::AffineTransform::scale (scale));
    content.setBounds (0, 0, baseW, baseH);
}

void EkozEditor::paint (juce::Graphics& g)
{
    const auto scale = (float) getWidth() / (float) baseW;
    g.addTransform (juce::AffineTransform::scale (scale));
    Mix::paintBackground (g, { 0, 0, baseW, baseH });
    Mix::paintHeader (g, { 18, 14, baseW - 36, 24 }, "Ekoz");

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

void EkozEditor::paintOverChildren (juce::Graphics& g) { Mix::paintGrain (g, getLocalBounds()); }

void EkozEditor::timerCallback()
{
    const int idx = processor.getPresetIndex();
    presetBar.setPreset (factoryPresets()[(size_t) juce::jlimit (0, EkozProcessor::getNumPresets() - 1, idx)].name,
                         idx, EkozProcessor::getNumPresets(), processor.isModifiedFromPreset());
    engineRow.refresh();
    stereoRow.refresh();
    auto& st = processor.getState();
    const bool sync = st.getRawParameterValue ("sync")->load() > 0.5f;
    division.setVisible (sync);
    timeMs.setVisible (! sync);
    headsBox.setEnabled (juce::roundToInt (st.getRawParameterValue ("engine")->load()) == 0);
    const float scale = (float) getWidth() / (float) baseW;
    repaint (juce::Rectangle<int> (100, amount.getBottom(), 220, 26).toFloat().transformedBy (juce::AffineTransform::scale (scale)).getSmallestIntegerContainer());
}
