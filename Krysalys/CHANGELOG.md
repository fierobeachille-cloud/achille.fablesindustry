# Changelog de Chrysalis

Versions de la maquette (branche `nuit`). Chaque version a sa copie dans `dist/versions/Chrysalis-<version>.vst3`.
État actuel et reste à faire : `docs/ETAT.md`.

## 0.11.0 (améliorations reprises des autres plugins, presets radicaux)
Analyse complète et mesures : `docs/ANALYSE-v0.11.md`. L'interface ne change pas ; les nouveaux réglages sont dans l'Advanced.
- **Delay**, trois couleurs de plus, reprises d'Ekoz : **Reel** (écho à bande à trois têtes), **BBD** (puce analogique, plus
  sombre quand le temps s'allonge), **Diffuse** (les échos s'étalent en nuage).
- **Reverb**, second moteur repris de Reflekt : modes **Plate 78**, **Hall 86**, **Cloud** ; réglages Engine, Era, Low decay,
  High decay. Les six anciens modes gardent leur son.
- **Pitch Shift** : moteur **Spectral** au choix (Signalsmith Stretch, MIT), plus propre sur les accords. Il ajoute environ
  120 ms de latence, annoncée à l'hôte. Par défaut : Tape, son inchangé et aucune latence de plus.
- **Stereo Width** : **Level Match** (éteint par défaut) garde le niveau d'entrée quand on élargit.
- **15 presets FLIP radicaux** : Void Datura, Rotten Camellia, Razor Nettle, Demon Belladonna, Stutter Foxglove, Ghost
  Hemlock, Acid Oleander, Melting Poppy, Pirate Snapdragon, Infinite Lily, Robot Nightshade, Mutant Hellebore, Voltage
  Dracaena, Drowned Narcissus, Carnivore Sundew.
- Corrigé : clic du Delay Vintage quand on change le temps ; clic du Reverse quand on change Length ; longs échos coupés à
  l'export (queue annoncée fixe de 10 s) ; réglages à crans recalés à l'ouverture d'un projet. Les 3 tests en échec depuis
  la v0.10.4 passent : le **Delay (P5) est validé** côté mesures.
- Mac : AU ajouté, script `build-mac.sh`, deux erreurs que seul Clang signale corrigées. Jamais compilé sur un Mac.
- À savoir : Delay passe de 2 à 5 modes et Reverb de 6 à 9. Un projet rouvert garde son mode ; une automation dessinée sur
  le bouton de mode de ces deux effets peut viser un autre mode.

## 0.10.6 (boutons, logo, Mutation en vedette)
- **Sélecteur « tube »** (flèche haut / nom / flèche bas) à la place du bouton de mode à points et des longues rangées
  de points (LOOP, SPEED, RATE, divisions...), sur les bandes et dans l'Advanced. Flèche haut = précédent, bas ou clic =
  suivant, clic droit = précédent, molette.
- **Logo CRYSALYS** (PNG) en haut à gauche à la place du texte : contours nets à toutes les tailles, léger halo
  (`assets/logo/crysalys-logo-ui.png` + `-glow.png`, refaits par `tools/logo/make_logo.py`).
- **Mutation en effet vedette** : plus de bande dans la colonne des effets ni d'entrée dans EFFECTS ; un panneau toujours
  affiché sous la fleur (en bas en fenêtre compacte, à gauche du Dry / Wet en Advanced) : bouton MUTATION (un clic =
  allumé / éteint), Evolve, Mutate, double hélice animée (un barreau = un pas : bleu = transformé, rompu = silence,
  blanc = le pas qui joue, flash quand il mute) et orbe GENE. Le dé ne touche plus à Mutation. Son inchangé.

## 0.10.5 (correctif)
- Dans une nouvelle instance, un preset affiche maintenant ses effets (ex. Crushed Dahlia : Bitcrusher et Granular
  restaient cachés).

## 0.10.4 (v13 P5, EN COURS, version de test non validée)
- **Delay** selon la spec d'Anis : couleurs Clean et Vintage ; un seul bouton MONO / STEREO / PING PONG ; bouton DUCK ;
  temps toujours au tempo (1/32 à 1/1, T, D) ; Amount ; Stereo Spread ; Output. Anciens projets convertis.
- Pas encore validé : 3 tests en échec (petit clic en Vintage quand on change le temps). Dernière version validée : 0.10.3.

## 0.10.3 (v13 P4)
- **Flanger** selon la spec d'Anis : modes Smooth, Vortex (l'ancien Jet), Metallic ; Amount ; réglages avancés Rate,
  Depth, Delay 0,25 à 6 ms, Feedback ±70 %, Stereo en %, Mix, Output. Anciens projets : Classic et Subtle deviennent
  Smooth, Jet devient Vortex, Extreme devient Metallic.

## 0.10.2 (v13 P3)
- **Phaser** selon la spec d'Anis : modes Vintage (4 étages), Liquid (8), Resonant (12 étages, nouveau) ; Amount ;
  réglages avancés Rate, Depth, Center, Stages, Feedback ±70 %, Stereo, Mix, Output. Anciens projets et presets : Soft et
  Glass deviennent Liquid, Deep devient Resonant. Les presets de la vidéo d'Anis gardent leur son.

## 0.10.1 (v13 P2)
- **Chorus** refait selon la spec d'Anis : trois modes Classic (2 voix), Wide (4 voix), Ensemble (6 voix) ; Amount
  (0 % = son sec, 100 % = réglages avancés) ; réglages avancés réduits à Rate, Depth, Delay, Width, Mix, Low Cut,
  Output. Les anciens projets et presets se chargent : Lush devient Ensemble, Hyper Fast devient Wide.

## 0.10.0 (v13 P1)
- Mécanisme « Amount » commun (spec d'Anis) prêt pour Chorus, Phaser, Flanger, Delay, Distortion : 0 % = son sec exact,
  100 % = réglages avancés, Output par effet. Aucun son changé dans cette version.

## 0.9.29 (v14 Mutation)
- Nouvel effet **Mutation** (concept B « Génétique ») : la mesure précédente rejouée en pas transformés (reverse,
  octave basse, tape stop, stutter, gate, silence) ; le motif mute de 1 ou 2 pas toutes les N mesures (Evolve), le
  reste est hérité ; même motif à chaque lecture. Presets Instar Columbine, Cocoon Lupine.

## 0.9.28 (v15 FLIP suite)
- 2 presets FLIP avec Splinter : Mosaic Hyacinth (mélodie réordonnée) et Shattered Wisteria (tape stops et reverses).
  12 presets FLIP en tout.

## 0.9.27 (v15 FLIP)
- Catégorie **FLIP** : des presets qui transforment vraiment la mélodie, en tête du navigateur (filtre par défaut,
  pastille, description d'une ligne), bouton FLIP près du nom du preset, flèches qui parcourent FLIP d'abord, carte du
  manuel. 10 presets : Dark Halftime, Frozen Petal, Portal Bloom, Shimmer Lotus, Crushed Dahlia, Sunken Orchid,
  Backwards Iris, Tape Peony, Glitch Thistle, Cathedral Magnolia. Format des presets utilisateur 2 (description).

## 0.9.26 (v14 Splinter)
- Nouvel effet **Splinter** (séquenceur de tranches) : pas réordonnés, répétés ou en silence, RANDOMIZE, CHAOS (tape
  stop, reverse, stutter, demi-vitesse, octave haute, gate). Presets Shuffled Clematis, Broken Protea.

## 0.9.25 (v14 A)
- Advanced sur toute la largeur de la fenêtre (la moitié gauche ne reste plus vide dans FL).

## 0.9.24 (Suite 8)
- Options > « Save Fables image (PNG)... » : la fleur du moment en haute définition (x3) pour la promo, dessin inchangé.

## 0.9.23 (Suite 7)
- Version CLAP (`dist/.../CLAP/Chrysalis.clap`), même son et mêmes presets que le VST3 ; test de chargement maison.

## 0.9.22 (Suite 6)
- Waveforms : ligne Différence (ce que les effets ajoutent) et vue « Sortie seule », deux petits boutons dans la bande.

## 0.9.21 (Suite 5)
- Waveforms : altération par effet (chorus dédoublé, phaser irisé, EQ chaud / froid, distorsion carrée, crush en paliers).

## 0.9.20 (Suite 4)
- Fenêtre redimensionnable 75 à 200 % (coin ou Options > Window size), taille mémorisée.
- Les tests n'écrivent plus dans les préférences de l'utilisateur.

## 0.9.19 (Suite 3)
- Waveforms LED entrée / sortie en option (Options > LED waveforms), couleur des effets actifs, bypass = entrée.

## 0.9.18 (Suite 2)
- Page About : tout le code tiers crédité ; textes de licence dans le paquet ; décodeurs audio inutiles retirés
  (plugin 10,8 -> 8,6 Mo).

## 0.9.17 (Suite 1)
- CPU : Distortion deux fois moins chère, presets lourds autour de 1,6 à 2 % d'un cœur, son identique (test golden).

## 0.9.16 (Q10 : top de la critique)
- Navigateur de presets : la chaîne d'effets s'affiche à côté du nom et se cherche (« flanger » trouve Jet Lavender).
- 4 presets Bass : Growl Aster (808 qui grogne), Reese Verbena (reese), Bounce Zinnia (sub pompé), Dusty Begonia
  (basse lo-fi). Total : 46 presets étiquetés, dont 30 Melody et 16 Bass.
- Clic droit sur Bypass : menu Options (Output match en tête) pour comparer à niveau égal.

## 0.9.15 (Q8 : options)
- Menu Options (navigateur > Options, clic droit sur le nom du preset) : Output match, Safety limiter (0 dBFS, sans
  latence), Mono check, Eco mode (Distortion sans ADAA), Still Fables. Éteintes par défaut, jamais dans les presets.

## 0.9.14 (Q7 : revue du son)
- Niveaux corrigés : Flanger (mix compensé), Distortion Fold, Granular Glitch, Modulation Wobble (plus mono).
- Correctif B12 : changement de forme du LFO de Modulation en fondu (plus de saut de hauteur).

## 0.9.13 (Q6 : ergonomie)
- Ctrl + glisser = réglage fin sur tous les knobs ; molette sur le nom du preset = preset suivant / précédent.

## 0.9.12 (Q5 : design et lisibilité)
- Contrastes relevés (textes d'information lisibles, textDim 4,9:1).

## 0.9.11 (Q4 : interface)
- Plusieurs instances : la fleur partage un budget d'images (30 / 15 / 10 i/s). Aspect inchangé.

## 0.9.10 (Q3 : CPU audio)
- Optimisations par module (calculs de contrôle moins fréquents, sinus rapides, tables).

## 0.9.9 (Q2 : stabilité)
- Rack jusqu'à 32 modules sans allocation (correctif du débordement à 16) ; B10 : tempo compensé de la latence des
  modules précédents ; B11 : un NaN en entrée n'est plus collant ; tests de stress.

## 0.9.0 à 0.9.8 (catalogue)
- 9 nouveaux modules : Pumper, Flanger, Modulation, Doubler, Bitcrusher, Lo-Fi, Reverse, Pitch Shift, Granular
  (17 modules au total), chacun avec tests, 2 presets, fiche signature, benchmark et couleur.

## 0.8.9 à 0.8.18 (brief v12)
- Navigateur de presets dans le plugin (recherche, filtres, favoris) ; correctifs B8 et B9.
- Tone EQ plus prononcé (± 24 dB, mode Extreme) ; Reverb Size vraiment grand ; Delay Digital pleine bande.
- Bouton unique de mode ; Dry / Wet et Output plus petits ; Advanced en colonnes ; planche de comparaison de knobs.
