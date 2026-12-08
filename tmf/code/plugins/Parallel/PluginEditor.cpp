#include "PluginEditor.h"

namespace
{
    constexpr int headerHeight = 64, columnWidth = 138, masterX = 7 * columnWidth;
    constexpr float fillTop = 150.0f;  // plus haut point de la lumière (FX LEVEL 100 %)

    ParallelEditor::Drag dragFor (ParallelProcessor& p, const juce::String& id)
    {
        return { p.getState().getParameter (id), &p.getUndoManager() };
    }

    float raw (ParallelProcessor& p, const juce::String& id) { return p.getState().getRawParameterValue (id)->load(); }

    juce::String textOf (ParallelProcessor& p, const juce::String& id)
    {
        auto* param = p.getState().getParameter (id);
        return param != nullptr ? param->getCurrentValueAsText() : juce::String();
    }

    // Icône d'interrupteur (cercle ouvert + trait).
    void drawPower (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
    {
        const auto centre = r.getCentre();
        const auto radius = r.getWidth() * 0.42f;
        juce::Path arc;
        arc.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, 0.75f, juce::MathConstants<float>::twoPi - 0.75f, true);
        g.setColour (c);
        g.strokePath (arc, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.drawLine (centre.x, r.getY(), centre.x, centre.y, 2.0f);
    }

    void drawBar (juce::Graphics& g, juce::Rectangle<float> r, float value, bool enabled)
    {
        g.setColour (Mix::line);
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (enabled ? Mix::white : Mix::off);
        g.fillRoundedRectangle (r.withWidth (juce::jmax (r.getHeight(), r.getWidth() * juce::jlimit (0.0f, 1.0f, value))), r.getHeight() * 0.5f);
    }

    void drawSegments (juce::Graphics& g, juce::Rectangle<float> r, float level, int count)
    {
        const auto w = r.getWidth() / (float) count;
        const auto lit = juce::roundToInt (juce::jlimit (0.0f, 1.0f, level) * (float) count);
        for (int i = 0; i < count; ++i)
        {
            g.setColour (i < lit ? (i >= count - 2 ? Mix::lime : Mix::white) : Mix::line);
            g.fillRect (r.getX() + (float) i * w, r.getY(), w - 2.5f, r.getHeight());
        }
    }

    // Crête linéaire -> 0..1 sur -48..0 dBFS.
    float meterLevel (float peak) { return juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (peak, -60.0f) + 48.0f) / 48.0f); }
}

//======================================================================================================================
// Une colonne : un module du rack.
class ParallelEditor::Column : public juce::Component
{
public:
    Column (ParallelProcessor& p, int index) : processor (p), module ((Params::Module) index)
    {
        level = dragFor (p, Params::levelId (module));
        knob = dragFor (p, Params::knobId (module));
        if (module == Params::delay)
            send = dragFor (p, Params::delayToReverb);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& spec = Params::modules()[(size_t) module];
        const auto w = (float) getWidth(), h = (float) getHeight();
        const bool on = raw (processor, Params::onId (module)) > 0.5f;
        const auto solo = processor.getSolo();
        const bool muted = (solo >= 0 && solo != (int) module) || raw (processor, Params::bypassId) > 0.5f;
        const auto levelValue = level.get();

        // Lumière : hauteur = FX LEVEL.
        const auto top = h - levelValue * (h - fillTop);
        if (levelValue > 0.001f)
        {
            const auto alpha = (on ? 1.0f : 0.35f) * (muted ? 0.4f : 1.0f);
            juce::ColourGradient glow (Mix::violet2.withAlpha (0.0f), 0.0f, top - 70.0f, Mix::violet2.withAlpha (0.45f * alpha), 0.0f, top, false);
            g.setGradientFill (glow);
            g.fillRect (0.0f, top - 70.0f, w, 70.0f);
            juce::ColourGradient fill (juce::Colour (0xff9461ff).withAlpha (alpha), 0.0f, top, Mix::violet3.withAlpha (alpha), 0.0f, h, false);
            g.setGradientFill (fill);
            g.fillRect (0.0f, top, w, h - top);
            g.setColour (Mix::lilac.withAlpha (alpha));
            g.fillRect (0.0f, top, w, 3.0f);
        }

        // Nom vertical : plein quand le module joue, en creux sinon.
        {
            juce::GlyphArrangement glyphs;
            const auto name = juce::String (spec.name).toUpperCase();
            auto font = Mix::Fonts::title (96.0f);
            const auto textWidth = juce::GlyphArrangement::getStringWidth (font, name);
            if (textWidth > 470.0f)
                font = Mix::Fonts::title (96.0f * 470.0f / textWidth);
            glyphs.addLineOfText (font, name, 0.0f, 0.0f);
            juce::Path path;
            glyphs.createPath (path);
            const auto b = path.getBounds();
            path.applyTransform (juce::AffineTransform::translation (-b.getX(), -b.getBottom())
                                     .rotated (-juce::MathConstants<float>::halfPi)
                                     .translated (w * 0.5f + b.getHeight() * 0.5f, h - 100.0f));
            const bool lit = on && levelValue > 0.001f;
            if (lit)
            {
                g.setColour (Mix::white.withAlpha (muted ? 0.4f : 1.0f));
                g.fillPath (path);
            }
            else
            {
                g.setColour (Mix::off);
                g.strokePath (path, juce::PathStrokeType (1.3f));
            }
        }

        // En-tête : mode, interrupteur, niveau.
        const auto ink = on ? Mix::ink : Mix::muted;
        g.setColour (ink);
        g.setFont (Mix::Fonts::text (15.0f, 600));
        g.drawText (spec.modes[(int) raw (processor, Params::modeId (module))], modeArea(), juce::Justification::centredLeft);
        drawPower (g, powerArea().reduced (3.0f), solo == (int) module ? Mix::lilac : on ? Mix::lime : Mix::off);
        g.setColour (Mix::muted);
        g.setFont (Mix::Fonts::text (14.0f));
        g.drawText (Params::levelText (raw (processor, Params::levelId (module))), juce::Rectangle<float> (14.0f, 96.0f, w - 28.0f, 20.0f),
                    juce::Justification::centredLeft);

        if (module == Params::delay)
        {
            g.setColour (on ? Mix::white : Mix::muted);
            g.setFont (Mix::Fonts::text (14.0f, 600));
            g.drawText (textOf (processor, Params::delayDivision), divisionArea(), juce::Justification::centredLeft);
            g.drawText ("Rev " + textOf (processor, Params::delayToReverb), sendArea(), juce::Justification::centredLeft);
        }

        // Pied : petit réglage.
        g.setColour (ink);
        g.setFont (Mix::Fonts::label (13.0f));
        g.drawText (juce::String (spec.knobName).toUpperCase(), juce::Rectangle<float> (14.0f, h - 60.0f, w - 28.0f, 20.0f), juce::Justification::centredLeft);
        g.setFont (Mix::Fonts::text (14.0f, 500));
        g.drawText (knobText(), juce::Rectangle<float> (14.0f, h - 60.0f, w - 28.0f, 20.0f), juce::Justification::centredRight);
        drawBar (g, juce::Rectangle<float> (14.0f, h - 32.0f, w - 28.0f, 6.0f), knob.get(), on);

        g.setColour (Mix::line);
        g.fillRect (w - 1.0f, 0.0f, 1.0f, h);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto pos = e.position;
        target = nullptr;

        if (powerArea().expanded (4.0f).contains (pos))
        {
            if (e.mods.isPopupMenu() || e.mods.isAltDown())
                processor.setSolo (processor.getSolo() == (int) module ? -1 : (int) module);
            else
                dragFor (processor, Params::onId (module)).set (raw (processor, Params::onId (module)) > 0.5f ? 0.0f : 1.0f);
        }
        else if (modeArea().contains (pos))
        {
            auto* p = processor.getState().getParameter (Params::modeId (module));
            const auto count = Params::modules()[(size_t) module].modes.size();
            const auto next = ((int) raw (processor, Params::modeId (module)) + (e.mods.isPopupMenu() ? count - 1 : 1)) % count;
            dragFor (processor, Params::modeId (module)).set (p->convertTo0to1 ((float) next));
        }
        else if (module == Params::delay && divisionArea().contains (pos))
        {
            auto* p = processor.getState().getParameter (Params::delayDivision);
            const auto count = Params::divisionNames().size();
            const auto next = ((int) raw (processor, Params::delayDivision) + 1) % count;
            dragFor (processor, Params::delayDivision).set (p->convertTo0to1 ((float) next));
        }
        else
        {
            horizontal = pos.y > (float) getHeight() - 70.0f;
            target = module == Params::delay && sendArea().contains (pos) ? &send : horizontal ? &knob : &level;
            horizontal = horizontal || target == &send;
            if (e.getNumberOfClicks() > 1)
            {
                target->reset();
                target = nullptr;
            }
            else
            {
                target->begin();
            }
        }
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (target == nullptr)
            return;
        const auto fine = e.mods.isShiftDown() ? 0.2f : 1.0f;
        target->moveBy (fine * (horizontal ? (float) e.getDistanceFromDragStartX() / ((float) getWidth() - 28.0f)
                                           : (float) -e.getDistanceFromDragStartY() / ((float) getHeight() - fillTop)));
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (target != nullptr)
            target->end();
        target = nullptr;
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        auto& t = e.position.y > (float) getHeight() - 70.0f ? knob : level;
        t.set (t.get() + wheel.deltaY * 0.05f);
        repaint();
    }

private:
    juce::Rectangle<float> modeArea() const { return { 14.0f, 74.0f, (float) getWidth() - 56.0f, 22.0f }; }
    juce::Rectangle<float> powerArea() const { return { (float) getWidth() - 38.0f, 72.0f, 24.0f, 24.0f }; }
    juce::Rectangle<float> divisionArea() const { return { 14.0f, 118.0f, 40.0f, 20.0f }; }
    juce::Rectangle<float> sendArea() const { return { 56.0f, 118.0f, (float) getWidth() - 70.0f, 20.0f }; }

    juce::String knobText() const
    {
        const auto mode = (int) raw (processor, Params::modeId (module));
        const auto value = raw (processor, Params::knobId (module));
        if (module == Params::reverb)
            return juce::String (Params::reverbDecaySeconds (mode, value), 1) + " s";
        if (module == Params::mod)
            return juce::String (Params::modSpeedHz (mode, value), 2) + " Hz";
        return textOf (processor, Params::knobId (module));
    }

    ParallelProcessor& processor;
    const Params::Module module;
    Drag level, knob, send;
    Drag* target = nullptr;
    bool horizontal = false;
};

//======================================================================================================================
// Colonne de droite : réglages globaux et mesures.
class ParallelEditor::Master : public juce::Component
{
public:
    explicit Master (ParallelProcessor& p) : processor (p)
    {
        for (int i = 0; i < 4; ++i)
            drags[(size_t) i] = dragFor (p, ids[i]);
    }

    void setMeters (float in, float fx, float out) { meters = { in, fx, out }; repaint (meterArea().toNearestInt()); }

    void paint (juce::Graphics& g) override
    {
        const auto w = (float) getWidth();
        for (int i = 0; i < 4; ++i)
        {
            const auto r = rowArea (i);
            g.setColour (Mix::muted);
            g.setFont (Mix::Fonts::label (15.0f));
            g.drawText (juce::String (ids[i]).toUpperCase(), r.withHeight (18.0f), juce::Justification::centredLeft);
            g.setColour (Mix::white);
            g.setFont (Mix::Fonts::title (40.0f));
            g.drawText (textOf (processor, ids[i]), r.withTrimmedTop (18.0f).withHeight (40.0f), juce::Justification::centredLeft);
            drawBar (g, juce::Rectangle<float> (r.getX(), r.getY() + 62.0f, r.getWidth(), 5.0f), drags[(size_t) i].get(), true);
        }

        const bool fast = raw (processor, Params::duckSpeed) > 0.5f;
        for (int i = 0; i < 2; ++i)
        {
            const auto r = speedArea (i);
            if (fast == (i == 1))
            {
                g.setColour (Mix::raised);
                g.fillRoundedRectangle (r, 4.0f);
            }
            g.setColour (fast == (i == 1) ? Mix::white : Mix::muted);
            g.setFont (Mix::Fonts::label (15.0f));
            g.drawText (i == 0 ? "SLOW" : "FAST", r, juce::Justification::centred);
        }

        const char* names[] { "IN", "FX", "OUT" };
        const auto m = meterArea();
        for (int i = 0; i < 3; ++i)
        {
            const auto y = m.getY() + (float) i * 20.0f;
            g.setColour (Mix::muted);
            g.setFont (Mix::Fonts::label (13.0f));
            g.drawText (names[i], juce::Rectangle<float> (m.getX(), y, 36.0f, 12.0f), juce::Justification::centredLeft);
            drawSegments (g, juce::Rectangle<float> (m.getX() + 34.0f, y + 2.0f, m.getWidth() - 34.0f, 8.0f), meters[(size_t) i], 18);
        }

        Mix::paintLogo (g, juce::Rectangle<float> (w - 70.0f, (float) getHeight() - 52.0f, 52.0f, 36.0f), 0.9f);
        g.setColour (Mix::line);
        g.fillRect (0.0f, 0.0f, 1.0f, (float) getHeight());
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        target = nullptr;
        for (int i = 0; i < 2; ++i)
            if (speedArea (i).contains (e.position))
            {
                dragFor (processor, Params::duckSpeed).set ((float) i);
                repaint();
                return;
            }
        for (int i = 0; i < 4; ++i)
            if (rowArea (i).contains (e.position))
            {
                target = &drags[(size_t) i];
                if (e.getNumberOfClicks() > 1) { target->reset(); target = nullptr; repaint(); }
                else target->begin();
                return;
            }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (target == nullptr) return;
        const auto fine = e.mods.isShiftDown() ? 0.2f : 1.0f;
        target->moveBy (fine * ((float) e.getDistanceFromDragStartX() - (float) e.getDistanceFromDragStartY()) / rowArea (0).getWidth());
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override { if (target != nullptr) target->end(); target = nullptr; }

private:
    juce::Rectangle<float> rowArea (int i) const { return { 26.0f, 82.0f + (float) i * 84.0f, (float) getWidth() - 52.0f, 70.0f }; }
    juce::Rectangle<float> speedArea (int i) const { return { 18.0f + (float) i * 56.0f, 420.0f, 52.0f, 26.0f }; }
    juce::Rectangle<float> meterArea() const { return { 26.0f, 544.0f, (float) getWidth() - 52.0f, 60.0f }; }

    ParallelProcessor& processor;
    const char* ids[4] { Params::duck, Params::width, Params::comp, Params::output };
    std::array<Drag, 4> drags;
    Drag* target = nullptr;
    std::array<float, 3> meters {};
};

//======================================================================================================================
// Contenu à 1188 x 700 : barre du haut, colonnes, MASTER.
class ParallelEditor::Root : public juce::Component
{
public:
    Root (ParallelEditor& e, ParallelProcessor& p) : editor (e), processor (p), master (p)
    {
        setOpaque (true);
        for (int i = 0; i < Params::numModules; ++i)
            addAndMakeVisible (columns.add (new Column (p, i)));
        addAndMakeVisible (master);
    }

    void resized() override
    {
        for (int i = 0; i < columns.size(); ++i)
            columns[i]->setBounds (i * columnWidth, 0, columnWidth, baseHeight);
        master.setBounds (masterX, 0, baseWidth - masterX, baseHeight);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Mix::ground);
        Mix::paintGrain (g, getLocalBounds());
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        // Barre du haut, par-dessus les colonnes (fond plein).
        g.setColour (Mix::ground);
        g.fillRect (0, 0, baseWidth, headerHeight);

        // Logo : carré violet « // » + PARALLEL.
        const juce::Rectangle<float> mark (28.0f, 18.0f, 30.0f, 30.0f);
        g.setColour (Mix::violet2);
        g.fillRoundedRectangle (mark, 5.0f);
        g.setColour (Mix::white);
        for (int i = 0; i < 2; ++i)
        {
            const auto x = mark.getX() + 9.0f + (float) i * 8.0f;
            g.drawLine (x + 5.0f, mark.getY() + 8.0f, x, mark.getBottom() - 8.0f, 3.5f);
        }
        g.setFont (Mix::Fonts::title (34.0f));
        g.drawText ("PARALLEL", juce::Rectangle<float> (68.0f, 14.0f, 200.0f, 38.0f), juce::Justification::centredLeft);

        // Preset.
        g.setFont (Mix::Fonts::text (22.0f, 400));
        g.setColour (Mix::ink);
        g.drawText ("<", previousArea(), juce::Justification::centred);
        g.drawText (">", nextArea(), juce::Justification::centred);
        auto name = processor.getPresetName().toUpperCase();
        if (processor.isPresetModified())
            name << " *";
        g.setColour (Mix::white);
        g.setFont (Mix::Fonts::title (32.0f));
        g.drawFittedText (name, presetArea().toNearestInt(), juce::Justification::centred, 1);

        // A / B, BYPASS, annuler / rétablir.
        const auto slot = processor.getABSlot();
        for (int i = 0; i < 2; ++i)
        {
            const auto r = abArea (i);
            if (slot == i)
            {
                g.setColour (Mix::white);
                g.fillRoundedRectangle (r, 4.0f);
            }
            g.setColour (slot == i ? Mix::ground : Mix::muted);
            g.setFont (Mix::Fonts::label (17.0f));
            g.drawText (i == 0 ? "A" : "B", r, juce::Justification::centred);
        }
        const bool bypassed = raw (processor, Params::bypassId) > 0.5f;
        g.setColour (bypassed ? Mix::lime : Mix::muted);
        g.setFont (Mix::Fonts::label (17.0f));
        g.drawText ("BYPASS", bypassArea(), juce::Justification::centred);
        g.setColour (Mix::muted);
        g.setFont (Mix::Fonts::text (20.0f, 600));
        g.drawText (juce::String::fromUTF8 ("\xe2\x86\xb6"), undoArea(), juce::Justification::centred);
        g.drawText (juce::String::fromUTF8 ("\xe2\x86\xb7"), redoArea(), juce::Justification::centred);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto pos = e.position;
        if (previousArea().contains (pos)) editor.stepPreset (-1);
        else if (nextArea().contains (pos)) editor.stepPreset (1);
        else if (presetArea().contains (pos)) editor.showPresetMenu();
        else if (abArea (0).contains (pos) || abArea (1).contains (pos)) { if (abArea (1 - processor.getABSlot()).contains (pos)) processor.switchAB(); }
        else if (bypassArea().contains (pos))
        {
            if (e.mods.isAltDown()) processor.requestTailCut();
            dragFor (processor, Params::bypassId).set (raw (processor, Params::bypassId) > 0.5f ? 0.0f : 1.0f);
        }
        else if (undoArea().contains (pos)) processor.getUndoManager().undo();
        else if (redoArea().contains (pos)) processor.getUndoManager().redo();
        repaint();
    }

    void refresh (float in, float fx, float out)
    {
        for (auto* c : columns)
            c->repaint();
        master.setMeters (in, fx, out);
        repaint (0, 0, baseWidth, headerHeight);
    }

private:
    static juce::Rectangle<float> previousArea() { return { 440.0f, 16.0f, 34.0f, 34.0f }; }
    static juce::Rectangle<float> nextArea() { return { 722.0f, 16.0f, 34.0f, 34.0f }; }
    static juce::Rectangle<float> presetArea() { return { 478.0f, 12.0f, 240.0f, 42.0f }; }
    static juce::Rectangle<float> abArea (int i) { return { 934.0f + (float) i * 30.0f, 16.0f, 30.0f, 32.0f }; }
    static juce::Rectangle<float> bypassArea() { return { 1000.0f, 16.0f, 76.0f, 32.0f }; }
    static juce::Rectangle<float> undoArea() { return { 1084.0f, 16.0f, 32.0f, 32.0f }; }
    static juce::Rectangle<float> redoArea() { return { 1120.0f, 16.0f, 32.0f, 32.0f }; }

    ParallelEditor& editor;
    ParallelProcessor& processor;
    juce::OwnedArray<Column> columns;
    Master master;
};

//======================================================================================================================
ParallelEditor::ParallelEditor (ParallelProcessor& p) : AudioProcessorEditor (p), processor (p)
{
    setLookAndFeel (&look);
    root = std::make_unique<Root> (*this, p);
    root->setBounds (0, 0, baseWidth, baseHeight);
    addAndMakeVisible (*root);
    setResizable (true, true);
    setResizeLimits (baseWidth * 3 / 4, baseHeight * 3 / 4, baseWidth * 3 / 2, baseHeight * 3 / 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) baseWidth / baseHeight);
    setSize (baseWidth, baseHeight);
    startTimerHz (30);
}

ParallelEditor::~ParallelEditor()
{
    processor.setSolo (-1);
    stopTimer();
    root = nullptr;
    setLookAndFeel (nullptr);
}

void ParallelEditor::resized()
{
    root->setTransform (juce::AffineTransform::scale ((float) getWidth() / baseWidth, (float) getHeight() / baseHeight));
}

void ParallelEditor::timerCallback()
{
    auto& m = processor.getRack().meters;
    auto fall = [] (float& shown, float peak) { shown = juce::jmax (meterLevel (peak), shown - 0.04f); return shown; };
    root->refresh (fall (shown[0], m.inPeak.exchange (0.0f)), fall (shown[1], m.wetPeak.exchange (0.0f)),
                   fall (shown[2], m.outPeak.exchange (0.0f)));
}

void ParallelEditor::stepPreset (int delta)
{
    const auto count = processor.getNumPrograms();
    processor.setCurrentProgram ((juce::jmax (0, processor.getPresetIndex()) + delta + count) % count);
}

void ParallelEditor::showPresetMenu()
{
    juce::PopupMenu menu;
    for (int i = 0; i < processor.getNumPrograms(); ++i)
        menu.addItem (i + 1, processor.getProgramName (i), true, i == processor.getPresetIndex());

    const auto user = ParallelProcessor::getUserPresets();
    if (! user.isEmpty())
    {
        menu.addSeparator();
        for (int i = 0; i < user.size(); ++i)
            menu.addItem (1000 + i, user[i].getFileNameWithoutExtension());
    }
    menu.addSeparator();
    menu.addItem (999, juce::String::fromUTF8 ("Sauver sous\xe2\x80\xa6"));

    juce::Component::SafePointer<ParallelEditor> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (root.get()), [safe, user] (int result)
    {
        if (safe == nullptr || result == 0)
            return;
        auto& p = safe->processor;
        if (result == 999)
        {
            auto* window = new juce::AlertWindow ("Sauver le preset", {}, juce::MessageBoxIconType::NoIcon, safe.getComponent());
            window->addTextEditor ("name", p.getPresetName());
            window->addButton ("Sauver", 1, juce::KeyPress (juce::KeyPress::returnKey));
            window->addButton ("Annuler", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            window->enterModalState (true, juce::ModalCallbackFunction::create ([safe, window] (int r)
            {
                if (safe != nullptr && r == 1)
                    safe->processor.saveUserPreset (window->getTextEditorContents ("name").trim());
            }), true);
        }
        else if (result >= 1000)
            p.loadUserPreset (user[result - 1000]);
        else
            p.setCurrentProgram (result - 1);
    });
}
