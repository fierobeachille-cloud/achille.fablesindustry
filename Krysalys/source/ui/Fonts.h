#pragma once

#include <juce_graphics/juce_graphics.h>

#include "BinaryData.h"

// Les 3 rôles typographiques du plugin. Changer de police = modifier ce seul fichier.
//   Title : noms de presets et de modules (gros, expressifs)
//   Label : petits textes, étiquettes en capitales
//   Value : valeurs, compteurs, index HUD (#001)
// Polices embarquées (SIL OFL 1.1), jamais de police système.
namespace Fonts
{
    enum class Role { title, label, value };

    // Combinaison 1 : Orbitron + Share Tech Mono. Combinaison 2 : Chakra Petch + Doto (matrice de points).
    // Combinaison 3 (défaut, brief v10 « Instrument ») : Archivo Expanded SemiBold + Martian Mono.
    inline int& combo()
    {
        static int value = 3;
        return value;
    }

    inline juce::Typeface::Ptr load (const char* data, int size)
    {
        return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    }

    inline juce::Typeface::Ptr typeface (Role role)
    {
        static const auto orbitron = load (BinaryData::Orbitron_ttf, BinaryData::Orbitron_ttfSize);
        static const auto shareTech = load (BinaryData::ShareTechMonoRegular_ttf, BinaryData::ShareTechMonoRegular_ttfSize);
        static const auto chakra = load (BinaryData::ChakraPetchSemiBold_ttf, BinaryData::ChakraPetchSemiBold_ttfSize);
        static const auto doto = load (BinaryData::Doto_ttf, BinaryData::Doto_ttfSize);
        static const auto archivo = load (BinaryData::ArchivoExpandedSemiBold_ttf, BinaryData::ArchivoExpandedSemiBold_ttfSize);
        static const auto martian = load (BinaryData::MartianMonoRegular_ttf, BinaryData::MartianMonoRegular_ttfSize);
        static const auto martianMedium = load (BinaryData::MartianMonoMedium_ttf, BinaryData::MartianMonoMedium_ttfSize);

        switch (combo())
        {
            case 1:  return role == Role::title ? orbitron : shareTech;
            case 2:  return role == Role::value ? doto : chakra;
            default: break;
        }

        switch (role)
        {
            case Role::title: return archivo;
            case Role::value: return martianMedium;
            case Role::label: break;
        }

        return martian;
    }

    // Taille entière (rendu net). Archivo Expanded est déjà large : moins d'espacement que pour Orbitron.
    // Martian Mono est large aussi : les étiquettes descendent à 9-10 px sans perdre en lisibilité.
    inline juce::FontOptions get (Role role, float size)
    {
        const bool instrument = combo() == 3;
        const auto tracking = role == Role::title ? (instrument ? 0.1f : 0.08f)
                                                  : (role == Role::label ? (instrument ? 0.05f : 0.06f) : 0.0f);
        return juce::FontOptions (typeface (role)).withHeight (std::round (size)).withKerningFactor (tracking);
    }

    // Police « écran digital » de Fables (textes et jauges tête haute de la fleur), quelle que soit la combinaison :
    // la fleur garde son look (brief v10 §5, demande d'Achille).
    inline juce::FontOptions digital (float size)
    {
        static const auto shareTech = load (BinaryData::ShareTechMonoRegular_ttf, BinaryData::ShareTechMonoRegular_ttfSize);
        return juce::FontOptions (shareTech).withHeight (std::round (size));
    }
}
