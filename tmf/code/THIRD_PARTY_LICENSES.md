# Code tiers et licences — plugins seuls The Mix x Fables

Règle (la même que Chrysalis) : seulement MIT, BSD, ISC, Apache-2.0, BSL-1.0, Unlicense, CC0. Rien de GPL, AGPL, LGPL ni MPL dans le build.

## Dans les plugins livrés

| Élément | Licence | Usage | Notes |
|---|---|---|---|
| JUCE 9.0.4 (pris en lecture dans `../../Krysalys/JUCE`) | AGPLv3 **ou** licence commerciale JUCE 9 | Framework | Utilisé sous la licence commerciale JUCE 9, comme Chrysalis. Les composants inclus dans JUCE (VST3 SDK, zlib, libpng, libjpeg, HarfBuzz, SheenBidi, LunaSVG/PlutoVG) et leurs mentions obligatoires sont listés dans `Krysalys/THIRD_PARTY_LICENSES.md` : reprendre les mêmes crédits dans l'About. Décodeurs audio retirés (`JUCE_USE_FLAC=0`...). |
| DSP de Chrysalis (`shared/chrysalis/`) | Code maison (Fables Audio) | Modules d'effets des 16 plugins | Copie privée, Chrysalis n'est pas modifié. |
| Big Shoulders Display (instances 700 et 900) | SIL OFL 1.1 | Titres | Texte : `shared/assets/fonts/OFL-BigShouldersDisplay.txt`. Instances statiques tirées de la police variable (permis par l'OFL, nom réservé non utilisé). |
| Figtree (400, 600, 800) | SIL OFL 1.1 | Textes, valeurs | Texte : `shared/assets/fonts/OFL-Figtree.txt`. |
| Logo The Mix (`shared/assets/themix-logo-blanc.png`) | Fourni par The Mix pour la collaboration | Pied de fenêtre | N'est pas sous licence libre. |

## Méthodes publiées (formules réécrites, aucun code copié)

| Source | Utilisé dans |
|---|---|
| M. Vicanek, « Matched Second Order Digital Filters » (2016) | Fragmentz : cloche, coupe-bas, coupe-haut, passe-bande |
| M. Vicanek, « Matched Two-Pole Digital Shelving Filters » (2024, rév. 2025) | Fragmentz : tilt |
| R. Bristow-Johnson, Audio EQ Cookbook (W3C) | Fragmentz : plateaux avec Q, coupe-bande |
| J. Dattorro, « Effect Design, Part 1 » (JAES 1997) | Reflekt : plaque |
| Réseau à retour par matrice de Householder (Jot, Stautner et Puckette) | Reflekt : Hall, Room, Cloud |
| ADAA d'ordre 1 (Parker, Zavalishin, Le Bivic, DAFx 2016) | Fragmentz : saturation Drive |

## Outils (jamais livrés)

| Élément | Licence | Usage |
|---|---|---|
| Catch2 v3.8.1 | BSL-1.0 | Tests seulement |
| pluginval 1.0.4 | GPL-3.0 | Validation, lancé comme programme externe, jamais lié |

## Les 16 plugins seuls (Chorus à Mutation, dossiers `plugins/<Nom>/` et `plugins/_common/`)

| Élément | Licence | Usage | Notes |
|---|---|---|---|
| Signalsmith Stretch 1.3.1 (Geraint Luff / Signalsmith Audio, 2022) | MIT | Pitch Shift : moteur « Spectral » (transposition, formants gardés) | `plugins/PitchShift/third_party/signalsmith-stretch/`, texte de licence à côté. Copie locale prise dans le paquet Rust `signalsmith-stretch` 0.1.3 déjà présent sur la machine (rien téléchargé). Code non modifié, seule une ligne d’en-tête ajoutée. |
| Signalsmith Linear (Signalsmith Audio, 2025) : `stft.h`, `fft.h`, `linear.h` | MIT | FFT et STFT utilisées par Signalsmith Stretch | `plugins/PitchShift/third_party/signalsmith-linear/`, texte de licence à côté. Code non modifié, seule une ligne d’en-tête ajoutée. |
| Bobine 3D (`plugins/LoFi/ReelImageData.h`) | Rendu fait pour ce projet (three.js, MIT ; reliefs ambientCG, CC0) | Dessin central du Lo-Fi | Voir `THE MIX x FABLES/assets/SOURCES.txt`. PNG réduit à 360 px et embarqué. |
| Dessins centraux (`plugins/_common/MixVisuals.h`) | Code maison | Portage en JUCE des maquettes `plugins/styles.js` | Aucun code tiers. |
