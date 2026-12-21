#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "BinaryData.h"

// Charte The Mix (v2), reprise de « THE MIX x FABLES/code/shared/single » (Theme.h, Widgets.h) : fond #0D0D0D + grain,
// violets, lime seulement pour ce qui se passe à l'instant, blanc. Big Shoulders Display (titres, capitales) et Figtree
// (textes, valeurs). Le logo The Mix n'est pas repris.
namespace Mix
{
inline const juce::Colour ground  { 0xff0d0d0d };
inline const juce::Colour well    { 0xff101013 };
inline const juce::Colour panel   { 0xff161618 };
inline const juce::Colour raised  { 0xff1f1f23 };
inline const juce::Colour line    { 0xff2a2a30 };
inline const juce::Colour violet  { 0xff6b35d4 };
inline const juce::Colour violet2 { 0xff7b3fe4 };
inline const juce::Colour violet3 { 0xff3b0f8c };
inline const juce::Colour lilac   { 0xffb695ff };
inline const juce::Colour lime    { 0xffc8f135 };
inline const juce::Colour white   { 0xffffffff };
inline const juce::Colour ink     { 0xffe8e8e8 };
inline const juce::Colour muted   { 0xffa3a3a8 };
inline const juce::Colour off     { 0xff5a5a62 };

inline juce::String utf (const char* s) { return juce::String::fromUTF8 (s); }

// Capitales, accents compris (String::toUpperCase dépend de la locale de l'hôte).
juce::String capitals (const juce::String&);

// Polices et grain vivent tant qu'un SharedResourcePointer les tient, puis sont libérés avant l'arrêt de JUCE.
struct Resources
{
    Resources();
    juce::Typeface::Ptr title, titleBold, regular, semi, extra;
    juce::Image grain;
};

namespace Fonts
{
juce::Font title (float size);
juce::Font label (float size);
juce::Font text (float size, int weight = 400);
}

void paintBackground (juce::Graphics&, juce::Rectangle<int>);
void paintGrain (juce::Graphics&, juce::Rectangle<int>);

class Look : public juce::LookAndFeel_V4
{
public:
    Look();
    juce::Font getPopupMenuFont() override { return Fonts::text (15.0f, 500); }
    juce::Font getLabelFont (juce::Label& l) override { return l.getFont(); }
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;

private:
    juce::SharedResourcePointer<Resources> resources;
};

// Bouton à pictogramme vectoriel.
class IconButton : public juce::Button
{
public:
    enum class Icon { sound, expand };
    IconButton (Icon, const juce::String& tooltip);
    void paintButton (juce::Graphics&, bool, bool) override;

private:
    Icon icon;
};
}
