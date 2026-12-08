#pragma once

// Copie réduite de Krysalys/source/ui/fables/FablesTheme.h (couleurs seulement) pour compiler les modules DSP
// de Chrysalis dans les plugins seuls. Code Fables (à nous).
#include <juce_graphics/juce_graphics.h>

namespace Fables
{
    inline const juce::Colour ground      { 0xff08090c };
    inline const juce::Colour panel       { 0xff121419 };
    inline const juce::Colour panelRaised { 0xff1a1d23 };
    inline const juce::Colour well        { 0xff050608 };
    inline const juce::Colour ink         { 0xffe6e8ef };
    inline const juce::Colour inkMuted    { 0xff8f95a3 };
    inline const juce::Colour inkOff      { 0xff5d6372 };
    inline const juce::Colour ledOff      { 0xff1f2229 };
    inline const juce::Colour chorus     { 0xff7de1d0 };  // Bloom Mint
    inline const juce::Colour distortion { 0xffff9a5a };  // braise
    inline const juce::Colour eq         { 0xffe8c98a };  // Warm Gold
    inline const juce::Colour phaser     { 0xffc5a4ff };  // Iris
    inline const juce::Colour halftime   { 0xfff2a7cb };  // Petal
    inline const juce::Colour delay      { 0xff8fb6ff };  // ciel (catalogue Space)
    inline const juce::Colour reverb     { 0xffa6e3ff };  // glacier (catalogue Space)
    inline const juce::Colour stereo     { 0xffa3a8ff };  // pervenche (catalogue Space)
    inline const juce::Colour pumper     { 0xffb5ec7c };  // pousse verte (catalogue Modulation)
    inline const juce::Colour flanger    { 0xff7fd8ff };  // jet d'eau (catalogue Modulation)
    inline const juce::Colour modulation { 0xffeeaaff };  // orchidée (catalogue Modulation)
    inline const juce::Colour doubler    { 0xff9ff0c0 };  // menthe claire (catalogue Modulation)
    inline const juce::Colour bitcrusher { 0xffffd36e };  // ambre (catalogue Color)
    inline const juce::Colour lofi       { 0xffd9b38c };  // papier jauni (catalogue Color)
    inline const juce::Colour reverse    { 0xffff8a8a };  // corail (catalogue Creative)
    inline const juce::Colour pitch      { 0xffe6f27a };  // citron vert (catalogue Creative)
    inline const juce::Colour granular   { 0xffc9a6ff };  // lilas (catalogue Creative)
    inline const juce::Colour scatter    { 0xffff5fa2 };  // rose électrique (v14, Creative)
    inline const juce::Colour mutation   { 0xff4f7dff };  // bleu morpho (v14, Creative)
    inline const juce::Colour flip       { 0xffffb04a };  // catégorie FLIP (v15) : la touche orange de la palette
    inline const juce::Colour bypass     { 0xffff5a4f };  // bypass global engagé, rien d'autre
    inline const juce::Colour neutral    { 0xffdfe3ea };  // knobs globaux (Dry / Wet, Output) : à aucun effet (v11 §1)
    inline const juce::Colour fringeRed  { 0xffff3355 };
    inline const juce::Colour fringeBlue { 0xff3b6bff };
}
