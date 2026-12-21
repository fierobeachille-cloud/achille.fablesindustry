# Code tiers et licences

Registre obligatoire (voir `CLAUDE.md`, section « Licences et code tiers »). Toute ligne de code venue d'ailleurs a
une entrée ici, un en-tête dans le fichier concerné et une mention dans la page de crédits du plugin (à créer).
Règle : seulement MIT, BSD, ISC, Apache-2.0, BSL-1.0 (ajoutée le 05/12/2026, accord d'Achille), Unlicense, CC0. Rien de GPL / AGPL / LGPL dans le build.

## Livré dans le plugin

| Composant | Version / commit | Licence | Usage | Obligations |
|---|---|---|---|---|
| JUCE | 9.0.4 (`454fe89`) | Double : AGPLv3 **ou** licence commerciale JUCE 9 | Framework du plugin | Utilisé sous la **licence commerciale JUCE 9** (palier Starter gratuit jusqu'à 20 000 $ de revenus annuels, puis Indie ou Pro). Une place par personne qui développe. Pas d'écran de démarrage exigé. Revérifier les conditions avant la vente. |
| VST3 SDK (inclus dans JUCE) | fourni avec JUCE 9.0.4 | MIT, © 2025 Steinberg Media Technologies GmbH | Format VST3 | Mention du copyright et de la licence MIT dans les crédits. |
| zlib (dans JUCE) | fourni avec JUCE 9.0.4 | zlib, © 1995-2026 Jean-loup Gailly et Mark Adler | Compression (état, presets) | Aucune obligation dans le binaire ; cité dans About. Texte : `Licences/zlib.txt`. |
| libpng (dans JUCE) | fourni avec JUCE 9.0.4 | libpng v2, © 1995-2026 The PNG Reference Library Authors | Images PNG | Cité dans About. Texte : `Licences/libpng.txt`. |
| libjpeg (dans JUCE) | fourni avec JUCE 9.0.4 | IJG | Images JPEG | **Obligatoire** dans la documentation : « This software is based in part on the work of the Independent JPEG Group » (About). |
| HarfBuzz (dans JUCE) | fourni avec JUCE 9.0.4 | Old MIT, © 2010-2022 Google, Inc. et auteurs HarfBuzz | Mise en forme du texte | Mention de copyright (About + `Licences/HarfBuzz.txt`). |
| SheenBidi (dans JUCE) | fourni avec JUCE 9.0.4 | Apache-2.0, Muhammad Tayyab Akram | Texte bidirectionnel | Copie de la licence (`Licences/SheenBidi.txt`), cité dans About. |
| LunaSVG, PlutoVG (dans JUCE) | fourni avec JUCE 9.0.4 | MIT, © 2020-2025 Samuel Ugochukwu | Rendu SVG | Mention MIT (About + `Licences/LunaSVG.txt`, `PlutoVG.txt`). |
| clap-juce-extensions | `c1a5ad0` (sous-module) | MIT, © 2019-2020 Paul Walker | Format CLAP (Suite 7), seulement dans Chrysalis.clap | Mention MIT (About + `Licences/clap-juce-extensions.txt`). |
| Signalsmith Stretch 1.3.1 | copie dans `source/dsp/third_party/signalsmith-stretch` | MIT, © 2022 Geraint Luff / Signalsmith Audio Ltd. | Pitch Shift, moteur Spectral. Code non modifié (une ligne d'en-tête ajoutée). | Mention MIT (About + `Licences/signalsmith-stretch.txt`). |
| Signalsmith Linear | copie dans `source/dsp/third_party/signalsmith-linear` | MIT, © 2025 Signalsmith Audio Ltd. | FFT et STFT de Signalsmith Stretch. Code non modifié (une ligne d'en-tête ajoutée). | Mention MIT (About + `Licences/signalsmith-linear.txt`). |
| CLAP SDK, clap-helpers | `29ffcc2` (1.2.7), `a61bcdf` (sous-modules de clap-juce-extensions) | MIT, © 2021 Alexandre Bique | Format CLAP, seulement dans Chrysalis.clap | Mention MIT (About + `Licences/CLAP.txt`, `clap-helpers.txt`). |
| Décodeurs FLAC, Ogg Vorbis, Opus, MP3, WebP (dans JUCE) | - | BSD-3 / JUCE | - | **Retirés du binaire** (Suite 2, `JUCE_USE_FLAC=0`... dans `CMakeLists.txt`) : le plugin ne lit aucun fichier audio. |
| melatonin_inspector | `9c483f8` | MIT, © 2021 Sudara Williams | Inspecteur d'interface (développement) | Lié au plugin, jamais appelé : cité dans About (`Licences/melatonin_inspector.txt`). Le retirer du build de vente (question posée). |

## Outils de développement (jamais livrés dans le plugin)

| Outil | Version / commit | Licence | Usage |
|---|---|---|---|
| Pamplejuce (structure du projet) | `ca3cae0` | MIT, © 2022 Sudara Williams | Organisation CMake (SharedCode, tests, benchmarks) et points d'entrée Catch2 repris et adaptés. Mention conservée dans `CMakeLists.txt`, `tests/Catch2Main.cpp`, `benchmarks/Catch2Main.cpp`. |
| Catch2 | v3.8.1 (téléchargé par CMake) | BSL-1.0 | Tests et benchmarks. |
| pluginval | 1.0.4 (`tools/pluginval/`, non suivi par git) | GPL-3.0 | Validation du plugin, lancé comme programme externe, jamais lié. |

## Écarté

| Dépôt | Raison |
|---|---|
| `sudara/cmake-includes` (scripts CMake de Pamplejuce) | Pas de licence affichée : rien n'est utilisé. Les fonctions CMake équivalentes sont écrites dans `CMakeLists.txt`. |

## Polices embarquées (SIL Open Font License 1.1)

Source : dépôt officiel Google Fonts, https://github.com/google/fonts (dossiers `ofl/`), téléchargées et vérifiées
le 2026-10-12. Fichiers et licences dans `assets/fonts/` ; embarquées dans le binaire via `juce_add_binary_data`.
Reprises dans la page « About » du plugin (manuel « ? », dernière page).

| Police | Fichier | Auteur / copyright | Rôle |
|---|---|---|---|
| Orbitron | `Orbitron.ttf` (variable) | The Orbitron Project Authors (The League of Moveable Type), nom réservé « Orbitron » | Title (combinaison 1) |
| Share Tech Mono | `ShareTechMono-Regular.ttf` | Carrois Type Design, Ralph du Carrois, nom réservé « Share » | Label, Value (combinaison 1) |
| Chakra Petch | `ChakraPetch-SemiBold.ttf` | The Chakra Petch Project Authors | Title, Label (combinaison 2) |
| Doto | `Doto.ttf` (variable) | The Doto Project Authors (Óliver Lalan) | Value (combinaison 2) |
| Archivo Expanded | `ArchivoExpanded-SemiBold.ttf` (instance statique : wdth 125, wght 600) | The Archivo Project Authors (Omnibus-Type) | Title (combinaison 3 « Instrument », défaut v10) |
| Martian Mono | `MartianMono-Regular.ttf`, `MartianMono-Medium.ttf` (instances statiques : wdth 100, wght 400 et 500) | The Martian Mono Project Authors (Evil Martians) | Label, Value (combinaison 3, défaut v10) |

Copyrights :
- Copyright 2018 The Chakra Petch Project Authors (https://github.com/m4rc1e/Chakra-Petch.git)
- Copyright 2024 The Doto Project Authors (https://github.com/oliverlalan/Doto)
- Copyright 2018 The Orbitron Project Authors (https://github.com/theleagueof/orbitron), with Reserved Font Name: "Orbitron"
- Copyright (c) 2012, Carrois Type Design, Ralph du Carrois (post@carrois.com www.carrois.com), with Reserved Font Name 'Share'
- Copyright 2020 The Archivo Project Authors (https://github.com/Omnibus-Type/Archivo)
- Copyright 2021 The Martian Mono Project Authors (https://github.com/evilmartians/mono)

Archivo et Martian Mono (brief v10, 13/10/2026) : instances statiques tirées des polices variables de google/fonts
(branche main) avec fontTools `varLib.instancer` ; aucun « Reserved Font Name » déclaré, l'instanciation est donc
permise sous le même nom (SIL OFL 1.1, §3).

Les noms réservés (« Orbitron », « Share ») interdisent de distribuer une version MODIFIÉE de la police sous ce
nom ; on embarque les fichiers tels quels.

Texte complet de la licence (identique pour les 6 polices) :

```
This Font Software is licensed under the SIL Open Font License, Version 1.1.
This license is copied below, and is also available with a FAQ at:
http://scripts.sil.org/OFL


-----------------------------------------------------------
SIL OPEN FONT LICENSE Version 1.1 - 26 February 2007
-----------------------------------------------------------

PREAMBLE
The goals of the Open Font License (OFL) are to stimulate worldwide
development of collaborative font projects, to support the font creation
efforts of academic and linguistic communities, and to provide a free and
open framework in which fonts may be shared and improved in partnership
with others.

The OFL allows the licensed fonts to be used, studied, modified and
redistributed freely as long as they are not sold by themselves. The
fonts, including any derivative works, can be bundled, embedded, 
redistributed and/or sold with any software provided that any reserved
names are not used by derivative works. The fonts and derivatives,
however, cannot be released under any other type of license. The
requirement for fonts to remain under this license does not apply
to any document created using the fonts or their derivatives.

DEFINITIONS
"Font Software" refers to the set of files released by the Copyright
Holder(s) under this license and clearly marked as such. This may
include source files, build scripts and documentation.

"Reserved Font Name" refers to any names specified as such after the
copyright statement(s).

"Original Version" refers to the collection of Font Software components as
distributed by the Copyright Holder(s).

"Modified Version" refers to any derivative made by adding to, deleting,
or substituting -- in part or in whole -- any of the components of the
Original Version, by changing formats or by porting the Font Software to a
new environment.

"Author" refers to any designer, engineer, programmer, technical
writer or other person who contributed to the Font Software.

PERMISSION & CONDITIONS
Permission is hereby granted, free of charge, to any person obtaining
a copy of the Font Software, to use, study, copy, merge, embed, modify,
redistribute, and sell modified and unmodified copies of the Font
Software, subject to the following conditions:

1) Neither the Font Software nor any of its individual components,
in Original or Modified Versions, may be sold by itself.

2) Original or Modified Versions of the Font Software may be bundled,
redistributed and/or sold with any software, provided that each copy
contains the above copyright notice and this license. These can be
included either as stand-alone text files, human-readable headers or
in the appropriate machine-readable metadata fields within text or
binary files as long as those fields can be easily viewed by the user.

3) No Modified Version of the Font Software may use the Reserved Font
Name(s) unless explicit written permission is granted by the corresponding
Copyright Holder. This restriction only applies to the primary font name as
presented to the users.

4) The name(s) of the Copyright Holder(s) or the Author(s) of the Font
Software shall not be used to promote, endorse or advertise any
Modified Version, except to acknowledge the contribution(s) of the
Copyright Holder(s) and the Author(s) or with their explicit written
permission.

5) The Font Software, modified or unmodified, in part or in whole,
must be distributed entirely under this license, and must not be
distributed under any other license. The requirement for fonts to
remain under this license does not apply to any document created
using the Font Software.

TERMINATION
This license becomes null and void if any of the above conditions are
not met.

DISCLAIMER
THE FONT SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO ANY WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT
OF COPYRIGHT, PATENT, TRADEMARK, OR OTHER RIGHT. IN NO EVENT SHALL THE
COPYRIGHT HOLDER BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY,
INCLUDING ANY GENERAL, SPECIAL, INDIRECT, INCIDENTAL, OR CONSEQUENTIAL
DAMAGES, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
FROM, OUT OF THE USE OR INABILITY TO USE THE FONT SOFTWARE OR FROM
OTHER DEALINGS IN THE FONT SOFTWARE.
```
