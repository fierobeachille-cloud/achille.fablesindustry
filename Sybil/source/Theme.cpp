#include "Theme.h"
#include <windows.h>

namespace Mix
{
juce::String capitals (const juce::String& text)
{
    std::wstring wide (text.toWideCharPointer());
    if (! wide.empty())
        CharUpperBuffW (wide.data(), (DWORD) wide.size());
    return juce::String (wide.c_str());
}

Resources::Resources()
{
    auto load = [] (const char* data, int size) { return juce::Typeface::createSystemTypefaceFor (data, (size_t) size); };
    title = load (BinaryData::BigShouldersDisplayBlack_ttf, BinaryData::BigShouldersDisplayBlack_ttfSize);
    titleBold = load (BinaryData::BigShouldersDisplayBold_ttf, BinaryData::BigShouldersDisplayBold_ttfSize);
    regular = load (BinaryData::FigtreeRegular_ttf, BinaryData::FigtreeRegular_ttfSize);
    semi = load (BinaryData::FigtreeSemiBold_ttf, BinaryData::FigtreeSemiBold_ttfSize);
    extra = load (BinaryData::FigtreeExtraBold_ttf, BinaryData::FigtreeExtraBold_ttfSize);

    grain = juce::Image (juce::Image::ARGB, 256, 256, true, juce::SoftwareImageType());
    juce::Random random (0x5eed);
    juce::Image::BitmapData data (grain, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < 256; ++y)
        for (int x = 0; x < 256; ++x)
        {
            const auto v = (juce::uint8) random.nextInt (256);
            data.setPixelColour (x, y, juce::Colour (v, v, v, (juce::uint8) 14));
        }
}

namespace Fonts
{
using Shared = juce::SharedResourcePointer<Resources>;

juce::Font title (float size)
{
    Shared r;
    return juce::Font (juce::FontOptions (r->title).withHeight (size));
}

juce::Font label (float size)
{
    Shared r;
    return juce::Font (juce::FontOptions (r->titleBold).withHeight (size).withKerningFactor (0.08f));
}

juce::Font text (float size, int weight)
{
    Shared r;
    return juce::Font (juce::FontOptions (weight >= 700 ? r->extra : weight >= 500 ? r->semi : r->regular).withHeight (size));
}
}

void paintBackground (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.fillAll (ground);
    const auto x = (float) area.getCentreX(), y = (float) area.getY(), h = (float) area.getHeight();
    g.setGradientFill ({ violet3.withAlpha (0.55f), x, y + h * 1.15f, ground.withAlpha (0.0f), x, y + h * 0.35f, true });
    g.fillRect (area);
}

void paintGrain (juce::Graphics& g, juce::Rectangle<int> area)
{
    juce::SharedResourcePointer<Resources> r;
    g.setTiledImageFill (r->grain, 0, 0, 1.0f);
    g.fillRect (area);
}

Look::Look()
{
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::textColourId, ink);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, violet);
    setColour (juce::PopupMenu::highlightedTextColourId, white);
    setColour (juce::TooltipWindow::backgroundColourId, panel);
    setColour (juce::TooltipWindow::textColourId, ink);
    setColour (juce::TooltipWindow::outlineColourId, line);
    setColour (juce::Label::textColourId, white);
    setColour (juce::Label::textWhenEditingColourId, white);
    setColour (juce::Label::outlineWhenEditingColourId, violet2);
    setColour (juce::TextEditor::highlightColourId, violet);
    setColour (juce::TextEditor::highlightedTextColourId, white);
    setColour (juce::CaretComponent::caretColourId, lime);
}

void Look::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider&)
{
    const auto cy = (float) y + (float) h * 0.5f;
    g.setColour (white.withAlpha (0.25f));
    g.fillRoundedRectangle ((float) x, cy - 1.5f, (float) w, 3.0f, 1.5f);
    g.setColour (lilac);
    g.fillRoundedRectangle ((float) x, cy - 1.5f, juce::jmax (0.0f, pos - (float) x), 3.0f, 1.5f);
    g.setColour (white);
    g.fillEllipse (pos - 5.0f, cy - 5.0f, 10.0f, 10.0f);
}

void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const auto radius = juce::jmin (r.getHeight() * 0.5f, 10.0f);
    if (b.getToggleState())
    {
        g.setColour (over ? violet2.brighter (0.12f) : violet2);
        g.fillRoundedRectangle (r, radius);
        return;
    }
    g.setColour (over ? raised.brighter (0.1f) : raised);
    g.fillRoundedRectangle (r, radius);
    g.setColour (down ? violet2 : line.brighter (0.2f));
    g.drawRoundedRectangle (r, radius, 1.2f);
}

void Look::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setColour (! b.isEnabled() ? off : b.getToggleState() ? white : ink);
    g.setFont (Fonts::label (juce::jmin (15.0f, (float) b.getHeight() * 0.56f)));
    g.drawFittedText (capitals (b.getButtonText()), b.getLocalBounds().reduced (4, 0), juce::Justification::centred, 1, 0.75f);
}

IconButton::IconButton (Icon i, const juce::String& tooltip) : juce::Button (tooltip), icon (i) { setTooltip (tooltip); }

void IconButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    if (over)
    {
        g.setColour (white.withAlpha (0.14f));
        g.fillEllipse (juce::Rectangle<float> (28.0f, 28.0f).withCentre (c));
    }
    const juce::PathStrokeType stroke (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    juce::Path p;
    g.setColour (down ? lilac : white);
    switch (icon)
    {
        case Icon::sound:
            p.addPolygon ({}, 0, 0.0f);
            p.startNewSubPath (-8.0f, -2.5f);
            p.lineTo (-5.0f, -2.5f);
            p.lineTo (-1.0f, -6.5f);
            p.lineTo (-1.0f, 6.5f);
            p.lineTo (-5.0f, 2.5f);
            p.lineTo (-8.0f, 2.5f);
            p.closeSubPath();
            p.applyTransform (juce::AffineTransform::translation (c));
            g.fillPath (p);
            p.clear();
            if (getToggleState())
            {
                p.addCentredArc (0.0f, 0.0f, 4.0f, 4.0f, 0.0f, 0.7f, 2.44f, true);
                p.addCentredArc (0.0f, 0.0f, 8.0f, 8.0f, 0.0f, 0.7f, 2.44f, true);
            }
            else
            {
                p.startNewSubPath (3.0f, -3.0f);
                p.lineTo (9.0f, 3.0f);
                p.startNewSubPath (9.0f, -3.0f);
                p.lineTo (3.0f, 3.0f);
            }
            break;
        case Icon::expand:
            for (const auto sx : { -1.0f, 1.0f })
                for (const auto sy : { -1.0f, 1.0f })
                {
                    const auto a = getToggleState() ? 3.0f : 7.0f, b = getToggleState() ? 7.0f : 3.0f;
                    p.startNewSubPath (sx * b, sy * a);
                    p.lineTo (sx * a, sy * a);
                    p.lineTo (sx * a, sy * b);
                }
            break;
    }
    p.applyTransform (juce::AffineTransform::translation (c));
    g.strokePath (p, stroke);
}
}
