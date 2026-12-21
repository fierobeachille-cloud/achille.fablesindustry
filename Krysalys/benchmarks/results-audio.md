# Mesures CPU audio (Benchmarks.exe "[budget]")

48 kHz, blocs de 256, signal en dents de scie, 20 s mesurées, en % d'un cœur (machine de dev, PC chargé par d'autres
applications : ±0,3 point d'une mesure à l'autre). Budget v6 : moins de 2 % par instance.

## 2026-10-13 — brief v8, §1.2

| Cas | Avant (v0.5.1) | Après | Ce qui a changé |
|---|---|---|---|
| Rien d'allumé | 0,30 % | 0,01 à 0,02 % | Retards de latence par copies mémoire (`FixedDelay`) au lieu d'un calcul par échantillon : un module éteint ne coûte presque rien. |
| Hyper Chorus (8 voix, fb 50 %) | 2,86 % | 0,65 à 0,95 % | Réglages, LFO, auto-pan et racines carrées calculés tous les 16 échantillons, retards et gains interpolés ; boucle voix par voix. |
| Vintage Phaser (8 étages) | 0,87 % | 0,43 à 0,56 % | (effet de la nouvelle mesure à vide, code inchangé) |
| Tone EQ | 0,68 % | 0,32 à 0,40 % | (idem) |
| Distortion | 2,88 % (4x FIR) | 1,31 à 1,72 % (2x FIR + ADAA) | Suréchantillonnage 2x au lieu de 4x, anti-aliasing par primitive (ADAA du 1er ordre). |
| Halftime (Tape) | 0,58 % | 0,24 à 0,26 % | (idem) |
| Preset Dark Orchidae | 5,81 % | 3,01 à 3,04 % | |
| Preset Midnight Bloom | 4,01 % | 3,02 à 3,10 % | |
| Preset Neon Dahlia | 3,87 % | 1,80 à 2,32 % | |

Reste au-dessus du budget : les presets à 3 effets qui contiennent la distorsion (≈ 3 %). Pistes (file Q3) : SIMD sur les
filtres de suréchantillonnage, logarithme rapide dans l'ADAA, chorus vectorisé sur 4 voix.
