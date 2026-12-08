#include "SingleEditor.h"

namespace Mix
{
    void LevelTrace::timerCallback()
    {
        const auto p = source ? source() : 0.0f;
        history[(size_t) head] = juce::jlimit (0.0f, 1.0f, std::sqrt (p));  // racine : lisible à bas niveau
        head = (head + 1) % (int) history.size();
        repaint();
    }

    void LevelTrace::paint (juce::Graphics& g)
    {
        const auto r = getLocalBounds().toFloat();
        const auto n = (int) history.size();
        const auto step = r.getWidth() / (float) n;
        const auto mid = r.getCentreY();

        for (int i = 0; i < n; ++i)
        {
            const auto v = history[(size_t) ((head + i) % n)];
            const auto h = juce::jmax (1.5f, v * r.getHeight() * 0.9f);
            g.setColour (i == n - 1 ? lime : violet2.withAlpha (0.35f + 0.65f * (float) i / (float) n));
            g.fillRoundedRectangle (r.getX() + (float) i * step + step * 0.2f, mid - h * 0.5f, step * 0.6f, h, step * 0.3f);
        }
    }

    AdvancedPanel::AdvancedPanel (juce::AudioProcessorValueTreeState& state, const ModuleInfo& info)
    {
        for (const auto& c : info.controls)
        {
            if (c.custom || info.hiddenParamIds.contains (c.paramId))
                continue;

            if (c.kind == ControlSpec::Kind::knob)
                addAndMakeVisible (knobs.add (new Knob (state, c.paramId, c.label)));
            else if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (c.paramId)))
            {
                auto* box = boxes.add (new juce::ComboBox());
                box->addItemList (p->choices, 1);
                box->setColour (juce::ComboBox::backgroundColourId, raised);
                box->setColour (juce::ComboBox::outlineColourId, line);
                box->setColour (juce::ComboBox::textColourId, ink);
                box->setColour (juce::ComboBox::arrowColourId, muted);
                addAndMakeVisible (box);
                auto* l = boxLabels.add (new juce::Label ({}, c.label.toUpperCase()));
                l->setFont (Fonts::label (12.5f));
                l->setColour (juce::Label::textColourId, muted);
                l->setJustificationType (juce::Justification::centred);
                addAndMakeVisible (l);
                boxAttachments.add (new juce::AudioProcessorValueTreeState::ComboBoxAttachment (state, c.paramId, *box));
            }
        }
    }

    void AdvancedPanel::paint (juce::Graphics& g)
    {
        g.setColour (ground.withAlpha (0.97f));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 14.0f);
        g.setColour (violet.withAlpha (0.6f));
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 14.0f, 1.2f);
    }

    void AdvancedPanel::resized()
    {
        auto r = getLocalBounds().reduced (12);
        const int cols = 3;
        const int cellW = r.getWidth() / cols;
        const int rowsKnobs = (knobs.size() + cols - 1) / cols;
        const int rowsBoxes = (boxes.size() + 1) / 2;
        const int available = r.getHeight() - rowsBoxes * 46;
        const int cellH = juce::jlimit (60, 96, rowsKnobs > 0 ? available / rowsKnobs : 96);

        for (int i = 0; i < knobs.size(); ++i)
            knobs[i]->setBounds (r.getX() + (i % cols) * cellW, r.getY() + (i / cols) * cellH, cellW, cellH);

        auto y = r.getY() + rowsKnobs * cellH + 4;
        const int boxW = r.getWidth() / 2;
        for (int i = 0; i < boxes.size(); ++i)
        {
            const auto x = r.getX() + (i % 2) * boxW;
            const auto yy = y + (i / 2) * 46;
            boxLabels[i]->setBounds (x + 4, yy, boxW - 8, 16);
            boxes[i]->setBounds (x + 8, yy + 16, boxW - 16, 26);
        }
    }

}

SingleEditor::SingleEditor (SingleProcessor& p)
    : AudioProcessorEditor (p), processor (p), baseW (p.getSpec().editorWidth), baseH (p.getSpec().editorHeight)
{
    setLookAndFeel (&look);
    auto& state = p.getState();
    const auto& info = p.getInfo();

    addAndMakeVisible (content);
    content.setSize (baseW, baseH);
    content.addAndMakeVisible (presetBar);
    presetBar.onStep = [this] (int d)
    {
        const auto n = processor.getNumModes();
        if (n > 0)
            processor.selectMode ((juce::jmax (0, processor.getModeIndex()) + d + n) % n);
    };
    presetBar.onNameClicked = [this]
    {
        juce::PopupMenu menu;
        const auto& modes = processor.getInfo().modes;
        for (int i = 0; i < (int) modes.size(); ++i)
            menu.addItem (i + 1, modes[(size_t) i].name, true, i == processor.getModeIndex());
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBar),
                            [this] (int r) { if (r > 0) processor.selectMode (r - 1); });
    };

    visual = p.getSpec().createVisual ? p.getSpec().createVisual (p)
                                      : std::make_unique<Mix::LevelTrace> ([&p] { return p.takeOutputPeak(); });
    content.addAndMakeVisible (*visual);

    if (p.getAmountParamId().isNotEmpty())
        content.addAndMakeVisible (*(amount = std::make_unique<Mix::Knob> (state, p.getAmountParamId(), p.getAmountLabel(), true)));

    auto labelFor = [&info] (const juce::String& id)
    {
        for (const auto& c : info.controls)
            if (c.paramId == id)
                return c.label;
        return id;
    };

    const auto& side = p.getSpec().sideControls;
    if (side.size() > 0)
        content.addAndMakeVisible (*(sideLeft = std::make_unique<Mix::Knob> (state, p.paramId (side[0]), labelFor (p.paramId (side[0])))));
    if (side.size() > 1)
        content.addAndMakeVisible (*(sideRight = std::make_unique<Mix::Knob> (state, p.paramId (side[1]), labelFor (p.paramId (side[1])))));

    advanced = std::make_unique<Mix::AdvancedPanel> (state, info);
    content.addChildComponent (*advanced);
    advancedButton.setClickingTogglesState (true);
    advancedButton.onClick = [this] { advanced->setVisible (advancedButton.getToggleState()); };
    content.addAndMakeVisible (advancedButton);

    layoutContent();
    setResizable (true, true);
    setResizeLimits ((int) (baseW * 0.75f), (int) (baseH * 0.75f), baseW * 2, baseH * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
    startTimerHz (20);
}

SingleEditor::~SingleEditor()
{
    setLookAndFeel (nullptr);
}

void SingleEditor::layoutContent()
{
    const int w = baseW;
    presetBar.setBounds (14, 50, w - 28, 76);
    const int visualTop = 140, visualH = baseH - 140 - 236;
    visual->setBounds (20, visualTop, w - 40, visualH);
    const int knobTop = baseH - 214;
    const int bigSize = 132;
    if (amount)    amount->setBounds ((w - bigSize) / 2, knobTop, bigSize, bigSize);
    if (sideLeft)  sideLeft->setBounds (16, knobTop + 40, 92, 96);
    if (sideRight) sideRight->setBounds (w - 108, knobTop + 40, 92, 96);
    advanced->setBounds (12, 132, w - 24, baseH - 132 - 50);
    advancedButton.setBounds (16, baseH - 40, 96, 26);
}

void SingleEditor::resized()
{
    const auto scale = (float) getWidth() / (float) baseW;
    content.setTransform (juce::AffineTransform::scale (scale));
    content.setBounds (0, 0, baseW, baseH);
}

void SingleEditor::paint (juce::Graphics& g)
{
    const auto scale = (float) getWidth() / (float) baseW;
    g.addTransform (juce::AffineTransform::scale (scale));
    const auto area = juce::Rectangle<int> (0, 0, baseW, baseH);
    Mix::paintBackground (g, area);
    Mix::paintHeader (g, { 18, 14, baseW - 36, 24 }, processor.getSpec().name);

    // Valeur du grand bouton, sous lui : nom de la macro et valeur.
    if (amount != nullptr)
    {
        auto r = juce::Rectangle<int> (0, baseH - 78, baseW, 22);
        g.setColour (Mix::muted);
        g.setFont (Mix::Fonts::label (13.0f));
        const auto name = processor.getAmountLabel().toUpperCase();
        const auto value = amount->valueText();
        const auto wName = juce::GlyphArrangement::getStringWidth (Mix::Fonts::label (13.0f), name);
        const auto wVal = juce::GlyphArrangement::getStringWidth (Mix::Fonts::text (15.0f, 700), value);
        const auto x0 = (float) baseW * 0.5f - (wName + 8.0f + wVal) * 0.5f;
        g.drawText (name, juce::Rectangle<float> (x0, (float) r.getY(), wName + 2.0f, 22.0f), juce::Justification::centredLeft);
        g.setColour (Mix::white);
        g.setFont (Mix::Fonts::text (15.0f, 700));
        g.drawText (value, juce::Rectangle<float> (x0 + wName + 8.0f, (float) r.getY(), wVal + 4.0f, 22.0f), juce::Justification::centredLeft);
    }

    Mix::paintLogo (g, juce::Rectangle<float> ((float) baseW - 120.0f, (float) baseH - 42.0f, 102.0f, 26.0f));
}

void SingleEditor::paintOverChildren (juce::Graphics& g)
{
    Mix::paintGrain (g, getLocalBounds());
}

void SingleEditor::timerCallback()
{
    const auto& modes = processor.getInfo().modes;
    const auto index = processor.getModeIndex();
    const auto name = juce::isPositiveAndBelow (index, (int) modes.size()) ? modes[(size_t) index].name : processor.getSpec().name;
    presetBar.setPreset (name, index, (int) modes.size(), processor.isModifiedFromMode());
    repaint (0, getHeight() * (baseH - 80) / baseH, getWidth(), getHeight() * 26 / baseH);
}
