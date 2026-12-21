# Analyse de Chrysalis (Krysalys) v0.11.0

21 décembre 2026. Mesures faites sur ce PC, à 48 kHz, blocs de 256, avec les tests du projet. Rien n'a été écouté ni essayé
dans FL Studio : ce qui relève de l'oreille est marqué « à écouter ». Commandes en bas de page.

## 1. Défauts trouvés et corrigés

| Défaut | Mesure avant | Après |
|---|---|---|
| Delay Vintage : clic quand on change le temps | x7 (limite : x4) | sous la limite : le temps glisse, à vitesse limitée |
| Reverse : clic quand on change Length, ou de preset | jusqu'à x52 | sous la limite, 12 changements testés |
| Delay : longs échos coupés à l'export | queue annoncée fixe, 10 s | calculée (10 à 60 s) |
| Stereo Width : élargir monte le volume | plus de 2 dB à 200 % sur une source large | Level Match au choix, écart sous 0,5 dB |
| Pitch Shift : un seul moteur, grain audible sur les accords | - | moteur Spectral au choix, hauteur juste à 2 % près |
| Reverb : une seule durée pour tout le spectre | - | nouveau moteur : grave et aigu réglables à part |
| Compilation Mac : deux erreurs refusées par Clang | compilation impossible | corrigées, code relu par Clang |
| 3 tests en échec depuis la v0.10.4 | 3 | 0 (deux tests étaient faux, un vrai clic) |

## 2. Ce qui vient des autres plugins

| Plugin | Repris dans Krysalys | Non repris, et pourquoi |
|---|---|---|
| Ekoz | trois têtes, BBD, Diffuse, dans le Delay | son écran et ses têtes libres : interface à part |
| Reflekt | plaque, salle, nuage, époques, déclin par bande, dans la Reverb | ses nouveaux algorithmes de shimmer : Krysalys a déjà le sien |
| Suite : Pitch Shift | moteur Spectral | - |
| Suite : Stereo Width | Level Match | - |
| Suite : état des projets | réglages à crans recalés à l'ouverture | - |
| PARALLEL, Sybil, Throwz | - | compression parallèle, dé-esseur, voix : hors sujet ici |

## 3. Défauts qui restent, du plus gênant au moins gênant

1. **Niveaux inégaux entre presets.** Sur la mélodie de test, de -3.8 à +8.0 dB selon le preset (tableau ci-dessous). À volume
   inégal, le plus fort paraît meilleur. Cause : seuls Chorus, Phaser, Flanger, Delay, Splinter et Mutation ont un réglage de sortie.
   La solution prévue est le brief v16 (une correction fixe par preset), à lancer après la Distortion.
2. **Reverb : Room et Vintage trop faibles.** À Mix 100 %, Room sort à -12 dB et Vintage à -14 dB, contre -2 à -7 dB pour
   les quatre autres. Changer de mode change donc le volume. Non corrigé : cela changerait le son de projets existants.
3. **Distortion hors spec d'Anis** : encore 6 modes au lieu de 4, sans Knee ni filtre au choix (v14 P6).
4. **CPU au-dessus du budget de 2 %** sur six presets FLIP : Dark Halftime 2,6 %, Portal Bloom 2,3 %, Cathedral Magnolia 2,2 %,
   Rotten Camellia 2,2 %, Frozen Petal 2,1 %, Shimmer Lotus 2,1 %. Tous contiennent la Reverb ou le Lo-Fi.
5. **Latence fixe de 31 échantillons** (0,6 ms), même Distortion éteinte. Elle est annoncée à l'hôte.
6. **Mac jamais compilé.** Le code passe Clang sous Windows, ce qui ne remplace pas un vrai essai.
7. **À confirmer dans FL** : B1 (changement de preset), B7 (fleur figée), B9 (barre d'espace).
8. **Lo-Fi** : option « bruit permanent » pas faite.
9. **Automation du mode** : le Delay passe de 2 à 5 modes et la Reverb de 6 à 9. Un projet rouvert garde son mode, mais une
   automation dessinée sur ce bouton peut viser un autre mode.

### Presets à plus de 3 dB de l'entrée (mélodie de test)

| Preset | Mélodie (dB) | Sinus (dB) | Scie (dB) | Crête |
|---|---|---|---|---|
| Burning Poppy | 8.0 | -1.4 | 0.5 | 0.46 |
| Voltage Dracaena | 4.9 | -4.0 | -2.7 | 0.41 |
| Demon Belladonna | 3.9 | -2.6 | -1.4 | 0.26 |
| Acid Oleander | 3.9 | -2.0 | -0.8 | 0.40 |
| Portal Bloom | -3.8 | -3.8 | -3.4 | 0.23 |
| Mutant Hellebore | 3.8 | 1.0 | -0.1 | 0.48 |
| Mirror Wisteria | -3.7 | -2.4 | -3.9 | 0.21 |
| Backward Peony | -3.7 | -2.9 | -2.8 | 0.30 |
| Bounce Zinnia | -3.6 | -2.2 | -2.8 | 0.19 |
| Frozen Petal | -3.6 | -4.3 | -3.0 | 0.22 |
| Glitch Thistle | -3.5 | -3.6 | -3.3 | 0.35 |
| Stutter Foxglove | -3.4 | -3.7 | -2.6 | 0.22 |

## 4. Vérifications de cette version

- Suite de tests complète : aucun échec. pluginval niveau 10 : OK. Format CLAP : chargé et traité.
- Les 15 nouveaux presets : niveau à ± 4,5 dB sur sinus et scie, aucun clic en changeant de preset, silence après la queue,
  mélodie réellement transformée, CPU de 0,7 à 2,2 %. **Leur intérêt musical reste à écouter.**
- Le moteur Spectral n'est dans aucun preset d'usine : il ajoute environ 120 ms de latence, gênant en jeu direct.

## 5. Suite conseillée

1. Écouter les 15 presets et les 6 nouveaux modes, garder les bons (`docs/A-TESTER.md`).
2. Distortion selon la spec d'Anis, puis niveaux des presets (brief v16), Reverb Room et Vintage compris.
3. Premier essai sur un Mac avec `build-mac.sh`.

## Refaire les mesures

```
build\Release\Tests.exe
build\Release\Tests.exe "[.audit-levels]"
build\Release\Benchmarks.exe "[budget]"
```
