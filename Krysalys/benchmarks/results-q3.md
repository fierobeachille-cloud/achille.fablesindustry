# Q3 : CPU audio, avant / après (17/10/2026)

`Benchmarks.exe "[budget]"`, 48 kHz, blocs de 256, médiane de 3 mesures, PC de développement (chargé ce soir : les
mêmes mesures donnaient environ 1,5 fois moins plus tôt dans la session ; comparer les colonnes entre elles).

| Cas | Avant (% d'un cœur) | Après |
|---|---|---|
| Rien d'allumé | 0.09 | 0.03 |
| Hyper Chorus (8 voix, fb 50 %) | 0.80 | 0.74 |
| Vintage Phaser (8 étages) | 0.54 | 0.50 |
| Tone EQ | 0.54 | 0.50 |
| Distortion (2x + ADAA) | 1.33 | 1.35 |
| Halftime (Tape) | 0.53 | 0.47 |
| Delay (Digital) | 0.53 | 0.56 |
| Reverb (Hall) | 1.40 | 1.52 |
| Reverb (Shimmer, modulation 100 %) | 1.69 | 1.52 |
| Reverb (Hall, Size 100 %) | 1.72 | 1.43 |
| Pumper (Classic) | 0.25 | 0.11 |
| Flanger (Classic) | 0.54 | 0.47 |
| Granular (Dust, 45 grains/s) | 0.36 | 0.29 |
| Pitch Shift (Octave Up) | 0.79 | 0.47 |
| Reverse (Classic) | 0.29 | 0.25 |
| Lo-Fi (Broken Tape) | 0.64 | 0.59 |
| Bitcrusher (8-Bit) | 0.23 | 0.17 |
| Doubler (Thick, 4 prises) | 0.88 | 0.71 |
| Modulation (Vibrato) | 0.60 | 0.39 |
| Preset Dark Orchidae | 3.12 | 2.96 |
| Preset Midnight Bloom | 2.94 | 2.93 |
| Preset Neon Dahlia | 2.53 | 2.50 |

Ce qui a changé :
- Contrôle des NaN (Q2) : test des bits d'exposant au lieu de `std::isfinite` (un appel par échantillon sous MSVC) :
  plugin au repos de 0,09 à 0,03 %.
- Pitch Shift : rapports de hauteur au taux de contrôle, fenêtres par le sinus rapide.
- Modulation, Granular, HalfTime : sinus rapide (erreur < 0,1 %) au lieu de `std::sin` / `std::cos` par échantillon.
- Pumper : courbe recalculée tous les 16 échantillons (recalcul immédiat à chaque temps).
- Modules éteints : déjà à coût quasi nul (copie, ou rien).

Pas changé (et pourquoi) :
- Distortion (1,35 %) : l'ADAA demande la primitive en double précision (un logarithme par échantillon à 2x) ; en
  simple précision, la division par l'écart entre deux échantillons ajouterait du bruit. Piste : table de la primitive
  ou SIMD (étape d'optimisation dédiée).
- Reverb (1,4 à 1,7 %) : réseau de 8 lignes déjà par paquets de 32 ; piste SIMD explicite.
- Les presets à 3 effets dépassent encore le budget de 2 % sur ce PC ce soir (Dark Orchidae ~3 %), surtout à cause de
  la Distortion.
