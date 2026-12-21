#include "PluginEditor.h"

using Mix::utf;

void SybilLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const bool big = (bool) s.getProperties()["big"], bipolar = (bool) s.getProperties()["bipolar"];
    const auto area = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
    const auto c = area.getCentre();
    const float radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f, disc = radius * (big ? 0.72f : 0.66f);
    const int ticks = big ? 41 : 25;
    for (int i = 0; i < ticks; ++i)
    {
        const float t = (float) i / (float) (ticks - 1), a = start + t * (end - start);
        const bool on = bipolar ? std::abs (pos - 0.5f) > 0.01f && t >= juce::jmin (0.5f, pos) - 0.001f && t <= juce::jmax (0.5f, pos) + 0.001f
                                : pos > 0.001f && t <= pos + 0.001f;
        const bool head = on && std::abs (t - pos) < 0.5f / (float) (ticks - 1);
        g.setColour (head ? Mix::lime : on ? Mix::violet2.brighter (0.25f) : Mix::line.brighter (0.25f));
        g.drawLine ({ c.getPointOnCircumference (radius * (big ? 0.84f : 0.80f), a),
                      c.getPointOnCircumference (radius * (big && i % 5 == 0 ? 1.0f : 0.95f), a) }, big ? 2.2f : 1.6f);
    }
    const auto r = juce::Rectangle<float> (disc * 2.0f, disc * 2.0f).withCentre (c);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillEllipse (r.translated (0.0f, disc * 0.08f).expanded (disc * 0.04f));
    g.setGradientFill ({ juce::Colour (0xff3a3a40), c.translated (-disc * 0.35f, -disc * 0.45f),
                         juce::Colour (0xff121214), c.translated (disc * 0.5f, disc * 0.6f), true });
    g.fillEllipse (r);
    g.setColour (Mix::white.withAlpha (0.10f));
    g.drawEllipse (r.reduced (0.5f), 1.0f);
    const float a = start + pos * (end - start);
    g.setColour (Mix::white);
    g.drawLine ({ c.getPointOnCircumference (disc * (big ? 0.62f : 0.38f), a), c.getPointOnCircumference (disc * 0.88f, a) }, big ? 3.0f : 2.2f);
}

//==============================================================================
Knob::Knob (juce::AudioProcessorValueTreeState& state, const juce::String& id, const juce::String& text, const juce::String& help, bool isBig)
    : label (Mix::capitals (text)), big (isBig), param (*state.getParameter (id))
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setMouseDragSensitivity (big ? 260 : 200);
    slider.setTooltip (help);
    slider.setTitle (text);
    const auto range = state.getParameterRange (id);
    slider.getProperties().set ("big", big);
    slider.getProperties().set ("bipolar", range.start < 0.0f);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, id, slider);
    slider.setDoubleClickReturnValue (true, range.convertFrom0to1 (param.getDefaultValue()));
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);
}

void Knob::resized()
{
    auto r = getLocalBounds();
    r.removeFromBottom (big ? 26 : 32);
    slider.setBounds (r);
}

void Knob::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().removeFromBottom (big ? 26 : 32);
    if (big)
    {
        g.setFont (Mix::Fonts::label (17.0f));
        g.setColour (Mix::muted);
        g.drawText (label, r.removeFromLeft (r.getWidth() / 2 - 4), juce::Justification::centredRight);
        g.setColour (Mix::white);
        g.drawText (param.getCurrentValueAsText(), r.withTrimmedLeft (8), juce::Justification::centredLeft);
        return;
    }
    g.setColour (Mix::muted);
    g.setFont (Mix::Fonts::label (12.5f));
    g.drawFittedText (label, r.removeFromTop (15), juce::Justification::centred, 1, 0.75f);
    g.setColour (Mix::white);
    g.setFont (Mix::Fonts::text (13.5f, 600));
    g.drawText (param.getCurrentValueAsText(), r, juce::Justification::centred);
}

//==============================================================================
void EventView::update()
{
    auto& engine = processor.getEngine();
    const auto newPosition = processor.getOutputPosition();
    if (newPosition < position)   // moteur relancé : les anciennes positions n'ont plus de sens
    {
        peaks.clear();
        events.clear();
    }
    position = newPosition;
    for (sybil::Peak p; engine.peaks.pop (p);)
        peaks.push_back (p);
    for (sybil::LoggedEvent e; engine.log.pop (e);)
        events.push_back (e);
    const auto oldest = position - (int64_t) (seconds * processor.getRate());
    while (! peaks.empty() && peaks.front().pos < oldest)
        peaks.pop_front();
    while (! events.empty() && events.front().end < oldest)
        events.pop_front();
    repaint();
}

void EventView::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (Mix::well);
    g.fillRoundedRectangle (r, 10.0f);
    {
        const juce::Graphics::ScopedSaveState save (g);
        juce::Path clip;
        clip.addRoundedRectangle (r, 10.0f);
        g.reduceClipRegion (clip);

        const auto plot = r.reduced (0.0f, 20.0f);
        const double span = seconds * processor.getRate(), first = (double) position - span;
        auto xOf = [&] (int64_t p) { return (float) (((double) p - first) / span) * r.getWidth(); };
        const int columns = juce::jmax (1, (int) r.getWidth());
        std::vector<float> level ((size_t) columns, 0.0f), gain ((size_t) columns, 1.0f);

        for (const auto& p : peaks)
            if (const int x = (int) xOf (p.pos); x >= 0 && x < columns)
                level[(size_t) x] = juce::jmax (level[(size_t) x], p.value);
        for (const auto& e : events)
            if (e.cutDb > 0.0f)
            {
                const auto x0 = xOf (e.start), x1 = juce::jmax (x0 + 2.0f, xOf (e.end));
                g.setColour (Mix::violet.withAlpha (0.30f));
                g.fillRect (x0, 0.0f, x1 - x0, r.getHeight());
                for (int x = juce::jmax (0, (int) x0); x <= juce::jmin (columns - 1, (int) x1); ++x)
                    gain[(size_t) x] = juce::Decibels::decibelsToGain (-e.cutDb);
            }

        // Une colonne par pixel ; dans un événement : avant (lilas pâle) et après (lilas plein).
        for (int x = 0; x < columns; ++x)
        {
            auto bar = [&] (float v)
            {
                const float h = juce::jmax (1.0f, std::sqrt (juce::jmin (1.0f, v)) * plot.getHeight());
                g.fillRect ((float) x, plot.getCentreY() - h * 0.5f, 1.0f, h);
            };
            const bool cut = gain[(size_t) x] < 1.0f;
            g.setColour (cut ? Mix::lilac.withAlpha (0.35f) : Mix::off);
            bar (level[(size_t) x]);
            if (cut)
            {
                g.setColour (Mix::lilac);
                bar (level[(size_t) x] * gain[(size_t) x]);
            }
        }

        // Repères en bas (trait = S, point = transitoire), baisse en dB en haut. Lime = à l'instant.
        float lastLabel = -100.0f;
        g.setFont (Mix::Fonts::text (11.5f, 600));
        for (const auto& e : events)
        {
            const auto x0 = xOf (e.start), x1 = xOf (e.end), mid = 0.5f * (x0 + x1);
            if (x0 > r.getRight())
                continue;
            const bool live = (double) (position - e.end) < 0.15 * processor.getRate();
            g.setColour (live ? Mix::lime : e.cutDb > 0.0f ? Mix::lilac : Mix::off);
            if (e.kind == sybil::Kind::ess)
                g.fillRoundedRectangle (x0, r.getBottom() - 9.0f, juce::jmax (4.0f, x1 - x0), 4.0f, 2.0f);
            else
                g.fillEllipse (mid - 2.0f, r.getBottom() - 9.0f, 4.0f, 4.0f);
            if (e.cutDb >= 0.5f && mid - lastLabel > 24.0f)
            {
                g.drawText (utf ("−") + juce::String (juce::roundToInt (e.cutDb)),
                            juce::Rectangle<float> (30.0f, 14.0f).withCentre ({ mid, 11.0f }), juce::Justification::centred);
                lastLabel = mid;
            }
        }
    }
    g.setColour (Mix::line);
    g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);
}

//==============================================================================
void ListenButton::set (bool isListening, float newProgress, int newCount)
{
    if (listening == isListening && juce::exactlyEqual (progress, newProgress) && count == newCount)
        return;
    listening = isListening;
    progress = newProgress;
    count = newCount;
    setTitle (listening ? utf ("Terminer l'écoute") : utf ("Écouter"));
    repaint();
}

void ListenButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto r = getLocalBounds().toFloat().reduced (6.0f), disc = r.reduced (12.0f);
    g.setColour (listening ? Mix::raised : down ? Mix::violet : over ? Mix::violet2.brighter (0.12f) : Mix::violet2);
    g.fillEllipse (disc);
    g.setColour (Mix::line.brighter (0.2f));
    g.drawEllipse (r, 4.0f);
    if (listening)
    {
        juce::Path arc;
        arc.addCentredArc (r.getCentreX(), r.getCentreY(), r.getWidth() * 0.5f, r.getHeight() * 0.5f, 0.0f, 0.0f,
                           juce::MathConstants<float>::twoPi * progress, true);
        g.setColour (Mix::lime);
        g.strokePath (arc, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour (Mix::white);
    g.setFont (Mix::Fonts::title (disc.getHeight() * 0.26f));
    g.drawText (listening ? juce::String (juce::roundToInt (progress * 100.0f)) + " %" : utf ("ÉCOUTER"), disc, juce::Justification::centred);
    if (listening)
    {
        g.setColour (Mix::muted);
        g.setFont (Mix::Fonts::text (13.0f, 600));
        g.drawText (juce::String (count) + utf (count > 1 ? " S repérés" : " S repéré"),
                    disc.withTrimmedTop (disc.getHeight() * 0.64f).withHeight (18.0f), juce::Justification::centred);
    }
}

//==============================================================================
SybilEditor::SybilEditor (SybilProcessor& p)
    : AudioProcessorEditor (p), processor (p), view (p),
      amount (p.state, "amount", "Dose", utf ("Plus haut : les S et les transitoires durs descendent davantage. 0 % : son intact."), true),
      transients (p.state, "transients", "Transitoires", utf ("Dose pour les attaques (T, K, P) et les clics de bouche. 0 % : ils ne sont pas touchés.")),
      sensitivity (p.state, "sensitivity", utf ("Sensibilité"), utf ("Plus haut : repère aussi les S discrets et les cas douteux. Plus bas : seulement les S évidents.")),
      range (p.state, "range", "Baisse max", utf ("Baisse la plus forte permise sur un événement.")),
      focus (p.state, "focus", "Focus", utf ("0 % : tout le son du S baisse, comme un clip gain. 100 % : seules ses fréquences les plus fortes baissent.")),
      fade (p.state, "fade", "Fondu", utf ("Durée du fondu avant et après chaque événement."))
{
    setLookAndFeel (&look);
    addAndMakeVisible (content);
    content.setInterceptsMouseClicks (false, true);
    againButton.setTooltip (utf ("Nouvelle voix ou nouveau micro : relance l'écoute."));
    deltaButton.setButtonText (utf ("Le retiré"));
    deltaButton.setTooltip (utf ("Fait entendre seulement ce qui est enlevé."));
    deltaButton.setClickingTogglesState (true);
    deltaAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.state, "delta", deltaButton);
    advancedButton.setButtonText (utf ("Avancé"));
    advancedButton.onClick = [this] { setAdvanced (! advancedButton.getToggleState()); };
    againButton.onClick = [this]
    {
        if (processor.isListening()) processor.cancelListening();
        else processor.startListening();
    };
    listenButton.onClick = [this]
    {
        if (processor.isListening()) processor.finishListening();
        else processor.startListening();
    };

    for (auto* c : std::initializer_list<juce::Component*> { &view, &listenButton, &amount, &againButton, &deltaButton, &advancedButton,
                                                            &transients, &sensitivity, &range, &focus, &fade })
        content.addAndMakeVisible (c);
    view.setBounds (20, 50, baseW - 40, 136);
    listenButton.setBounds ((baseW - 190) / 2, 224, 190, 190);
    amount.setBounds ((baseW - 190) / 2, 222, 190, 204);
    againButton.setBounds (20, 438, 120, 32);
    deltaButton.setBounds (150, 438, 120, 32);
    advancedButton.setBounds (280, 438, 120, 32);
    constexpr int knobW = (baseW - 40) / 5;
    int x = 20;
    for (auto* k : { &transients, &sensitivity, &range, &focus, &fade })
    {
        k->setBounds (x, 488, knobW, 98);
        x += knobW;
    }
    profileVersion = p.getProfileVersion();
    setResizable (true, true);
    setAdvanced ((bool) p.state.state.getProperty ("advanced", false));
    refresh();
    startTimerHz (30);
}

SybilEditor::~SybilEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void SybilEditor::setAdvanced (bool on)
{
    const float scale = getWidth() > 0 ? (float) getWidth() / (float) baseW : 1.0f;
    advancedButton.setToggleState (on, juce::dontSendNotification);
    processor.state.state.setProperty ("advanced", on, nullptr);
    for (auto* k : { &transients, &sensitivity, &range, &focus, &fade })
        k->setVisible (on);
    getConstrainer()->setFixedAspectRatio (0.0);
    setResizeLimits (baseW * 3 / 4, baseH() * 3 / 4, baseW * 2, baseH() * 2);
    setSize (juce::roundToInt ((float) baseW * scale), juce::roundToInt ((float) baseH() * scale));
    getConstrainer()->setFixedAspectRatio ((double) baseW / baseH());
    resized();
}

void SybilEditor::resized()
{
    content.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));
    content.setBounds (0, 0, baseW, baseH());
}

void SybilEditor::refresh()
{
    const bool listening = processor.isListening();
    const auto profile = processor.getProfile();
    listenButton.set (listening, processor.getListenProgress(), processor.getListenEssCount());
    listenButton.setVisible (listening || ! profile.ready);
    amount.setVisible (profile.ready && ! listening);
    againButton.setEnabled (profile.ready || listening);
    againButton.setButtonText (listening ? utf ("Annuler") : utf ("Réécouter"));
    deltaButton.setEnabled (profile.ready && ! listening);

    juce::String text;
    if (listening)
        text = utf ("J'écoute, le son n'est pas modifié. Clic sur le rond pour finir plus tôt.");
    else if (processor.didListenFail())
        text = utf ("Pas assez de voix entendue. Relance l'écoute sur un passage chanté.");
    else if (! profile.ready)
        text = utf ("Clique, puis lance la lecture sur un passage avec des S.");
    else
        text = profile.heardEss ? utf ("Voix apprise. S centrés vers ") + juce::String (profile.essHz / 1000.0f, 1).replaceCharacter ('.', ',') + " kHz."
                                : utf ("Trop peu de S entendus : réglage moyen. Réécoute un passage avec des S.");
    if (text != status)
    {
        status = text;
        repaint();
    }
    if (const int v = processor.getProfileVersion(); v != profileVersion)
    {
        profileVersion = v;
        processor.updateHostDisplay (juce::AudioProcessor::ChangeDetails().withNonParameterStateChanged (true));
    }
}

void SybilEditor::timerCallback()
{
    view.update();
    refresh();
}

void SybilEditor::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));
    Mix::paintBackground (g, { 0, 0, baseW, baseH() });
    const juce::Rectangle<int> header (20, 14, baseW - 40, 24);
    g.setColour (Mix::white);
    g.setFont (Mix::Fonts::label (17.0f));
    g.drawText ("SYBIL", header, juce::Justification::centredLeft);
    g.setColour (Mix::muted);
    g.setFont (Mix::Fonts::label (12.5f));
    g.drawText ("FABLES AUDIO", header, juce::Justification::centredRight);
    g.setFont (Mix::Fonts::text (13.0f, 500));
    g.setColour (Mix::ink);
    g.drawFittedText (status, 20, 194, baseW - 40, 20, juce::Justification::centred, 1, 0.8f);
}

void SybilEditor::paintOverChildren (juce::Graphics& g) { Mix::paintGrain (g, getLocalBounds()); }
