# Son signature : une fiche par effet

Règle (voir `CLAUDE.md`, « Couleur unique ») : aucun effet « de manuel » n'est livré sans au moins un trait signature
validé à l'oreille dans FL. Chaque fiche dit d'où viennent les idées (dépôt ou papier + licence), ce qui est repris
en idée ou en code, et ce qui est original. Statuts : **à faire**, **en test**, **validé**.

---

## Hyper Chorus

- **Caractère visé** : dense, large, façon « super saw » (référence de caractère : Hyper Chorus de FL Studio, jamais copié).
- **Existant (code original)** : 4 ou 8 lignes à retard, chacune avec son feedback ; lecture interpolée Hermite ;
  LFO sinus par voix avec décalage de phase (Spread) et vitesses légèrement différentes ; auto-pan (Movement) ;
  Low cut / High cut en filtres TPT sur le signal traité ; Mix à puissance constante.
- **Trait signature candidat** : saturation douce *dans* la boucle de feedback (déjà présente), à pousser ;
  phases façon LCR ; coloration BBD (filtres d'entrée et de sortie, léger bruit d'horloge).
- **Inspirations** : joonastuo/Chorus (MIT, structure LCR : idée) ; Raffel et Smith, modèles BBD (DAFx 2010 : théorie).
- **Repris en code** : rien.
- **Statut** : à faire (trait signature à choisir et à valider à l'oreille).
- **v13 P2 (v0.10.1, spec d'Anis §1)** : affiché « Chorus ». Trois modes : Classic (2 voix, doux), Wide (4 voix,
  gauche / droite décalées), Ensemble (6 voix, dense). Advanced réduit à Rate, Depth, Delay, Width, Mix, Low Cut,
  Output. Feedback, auto-pan et High cut retirés de l'écoute (paramètres cachés, sans effet) ; la saturation dans le
  feedback reste dans le code derrière un drapeau, pour un futur trait signature. Width 0 % = wet au centre (mono sûr).

## Vintage Phaser

- **Caractère visé** : chaud, façon phasers analogiques.
- **Existant (code original)** : 4 / 6 / 8 étages passe-tout du 1er ordre (forme TPT), balayage exponentiel autour de
  Center, feedback ± saturé en douceur, pointe de saturation à l'entrée, sortie stéréo décalée ; Mix linéaire avec
  compensation du niveau moyen.
- **Trait signature candidat** : non-linéarité plus marquée dans le feedback ; LFO avec « skew » (montée et descente
  à des vitesses différentes) ; mode rapide x10.
- **Inspirations** : ChowPhaser (BSD-3-Clause : idées, code réutilisable si besoin avec en-tête et registre).
- **Repris en code** : rien.
- **Statut** : à faire.
- **v13 P3 (v0.10.2, spec d'Anis §2)** : affiché « Phaser ». Modes Vintage (4 étages), Liquid (8), Resonant (12, nouveau).
  Advanced = Rate, Depth, Center 80 Hz à 8 kHz, Stages 4 / 6 / 8 / 12, Feedback ±70 %, Stereo, Mix, Output. Amount dose
  Depth et Feedback (polarité gardée). La saturation douce dans le feedback et à l'entrée reste (caractère).

## Tone EQ (EQ / couleur)

- **Caractère visé** : faire les presets « Dark » ou « Airy » en un geste.
- **Existant (code original)** : low shelf, cloche, high shelf, tilt, filtre passe-bas / passe-haut sur un knob ;
  filtres d'état variable TPT, coefficients interpolés échantillon par échantillon (pas d'effet d'escalier).
- **Trait signature candidat** : modes crantés comme des « époques » (Dark = bande limitée et léger
  sous-échantillonnage, Air = pleine bande et brillance), avec palette de Fables associée.
- **Inspirations** : Zavalishin, « The Art of VA Filter Design » (théorie) ; Valhalla VintageVerb, modes d'époque (idée).
- **Repris en code** : rien.
- **Statut** : à faire.

## Distorsion / saturation

- **Caractère visé** : multi-styles (soft clip, overdrive, wavefolder, crush), texture légère (grain, bruit, wow/flutter).
- **Existant (code original, version provisoire)** : waveshaping Soft / Hard / Tube / Fold, oversampling 4x,
  Tone, filtre anti-continu.
- **Trait signature candidat** : ADAA maison + oversampling 2x seulement sur l'étage non linéaire ; dosage impair /
  pair ; wavefolder ; mode « analogique » en WDF (diodes).
- **Inspirations** : notes de Chowdhury sur l'ADAA (théorie) ; crispy (MIT : idée impair/pair) ; DaisySP (MIT :
  wavefolder) ; chowdsp_wdf (BSD-3-Clause).
- **Repris en code** : rien.
- **Statut** : à faire (refonte prévue à l'étape 4).

## Dynamique (macros Crush, Glue, Punch)

- **Statut** : à faire (étape 5).

## Delay (catalogue, module 7)

- **Caractère visé** : des échos calés sur le tempo qui vieillissent en douceur (chaque répétition plus sombre et plus
  ronde), sans jamais s'emballer.
- **Existant (code original)** : ligne Hermite partagée avec le HalfTime ; filtres TPT et saturation à gain unité
  dans la boucle ; wow et flutter ; Duck ; Ping-Pong intégré ; Fade ou Glide au changement de temps ; T et D.
- **Ajouté en v0.11 (repris d'Ekoz, notre code)** : Reel (trois têtes, la troisième nourrit la boucle, usure et dérive
  marquées), BBD (coupure qui suit le temps, 9 kHz à 250 ms, 2,2 kHz au plus bas), Diffuse (quatre passe-tout dans la boucle).
- **Trait signature candidat** : le mode Dub (répétitions qui saturent, s'assombrissent et s'effacent sous le son).
- **Inspirations** : anotherdelay (MIT : idée de l'ondulation tape), ChowMatrix (BSD : idée de la saturation par
  répétition). **Repris en code** : rien.
- **Statut** : en test (à valider à l'oreille dans FL).

## Reverb (catalogue, module 8)

- **Caractère visé** : une queue dense et douce, du petit studio à la nappe infinie, qui reste musicale à fond.
- **Existant (code original)** : réseau de 8 lignes rebouclées (FDN) avec matrice de Householder, diffuseur en
  4 étapes (Hadamard, inversions de polarité), modulation lente par ligne, amortissement une pôle, pré-délai en fondu,
  Freeze à gain 1 exact.
- **Ajouté en v0.11 (repris de Reflekt, notre code)** : plaque de Dattorro (JAES 1997, réécrite depuis l'article), salle et
  nuage à déclin en trois bandes, époques 1978 et 1986 (bande passante et grain des premiers convertisseurs).
- **Trait signature candidat** : le **Shimmer à puissance constante** : la queue tourne vers sa propre transposition à
  l'octave (rotation cos / sin) avec un contrôle de gain qui empêche le chemin transposé d'apporter plus d'énergie que
  la boucle ; elle grimpe sans jamais siffler ni raccourcir. Et le mode **Vintage** (bande étroite, modulation marquée).
- **Inspirations** : Signalsmith, « Let's Write A Reverb » (article : théorie seulement, l'exemple de code n'a pas de
  licence) ; Jot (1991), réseaux à retards rebouclés ; CloudSeed (MIT : idée de la modulation dense) ; idée des modes
  « d'époque » (concept public, aucun nom repris). **Repris en code** : rien.
- **Statut** : en test (à valider à l'oreille dans FL).

## Stereo Width (catalogue, module 9)

- **Caractère visé** : élargir ou resserrer sans jamais abîmer le mono ; des basses toujours au centre.
- **Existant (code original)** : mid / side (le mid n'est jamais touché : somme mono identique à l'entrée), étagère
  de largeur des aigus, Spread (side synthétique tiré du mid), Bass mono 24 dB / octave, Balance.
- **Trait signature candidat** : la macro **Width** d'un seul geste (mono à gauche, x 2 à droite) avec une garantie
  mesurée : la somme mono ne bouge pas d'un bit, même tout à fond.
- **Inspirations** : principe de Lauridsen (pseudo-stéréo par retard, publication ancienne : théorie), filtres de
  Linkwitz-Riley (théorie). **Repris en code** : rien.
- **Statut** : en test (à valider à l'oreille dans FL).

## Pumper (catalogue, module 6)

- **Caractère visé** : le « pompage » sidechain du kick, sans kick ni compresseur, calé sur le tempo.
- **Existant (code original)** : courbe de gain par division (Exponential à tension, Sine, Square), horloge de l'hôte
  ou interne, lissage anti-clic de 1,5 ms, 5 modes nommés (Classic, Smooth, Punch, Glue, Choppy).
- **Trait signature candidat** : la macro **Pump** qui double la profondeur d'un seul geste, et les courbes Punch / Glue
  qui reprennent les mots DYNAMICS du moodboard.
- **Inspirations** : principe des outils de type sidechain par courbe de volume (concept public, aucun nom ni courbe
  repris). **Repris en code** : rien.
- **Statut** : en test (à valider à l'oreille dans FL).

## Flanger (catalogue, module 3)

- **Caractère visé** : le « jet » d'avion des flangers à bande, du balayage doux au son métallique.
- **Existant (code original)** : ligne courte par canal, LFO sinus / triangle décalé entre les canaux, résonance
  ±95 % avec passe-bas et saturation douce dans la boucle, 5 modes (Classic, Subtle, Metallic, Jet, Extreme).
- **Trait signature candidat** : la macro **Jet** qui pousse ensemble profondeur et résonance, et la résonance
  négative du mode Extreme (peigne creux, rare dans les flangers simples).
- **Inspirations** : principe du flanger à bande (théorie publique), filtre en peigne à réinjection (théorie).
  **Repris en code** : rien.
- **Statut** : en test (à valider à l'oreille dans FL).
- **v13 P4 (v0.10.3, spec d'Anis §3)** : modes Smooth, Vortex (ex-Jet, nom définitif), Metallic ; Subtle et Extreme
  retirés (Extreme -> Metallic, Subtle -> Smooth). Advanced = Rate 0,05-5 Hz, Depth, Delay 0,25-6 ms, Feedback ±70 %,
  Stereo en %, Mix, Output. LFO sinus fixe, passe-bas de boucle fixe à 14 kHz (Damping et Shape ne sont plus des
  réglages). **À 100 % wet sans feedback, le peigne disparaît** : on n'entend plus qu'un vibrato (le retard modulé
  seul), car le peigne naît du mélange avec le son sec. Testé (réponse plate à 1,5 dB près).

## Modulation (catalogue, module 4)

- **Caractère visé** : le mouvement des amplis et des pédales (tremolo, vibrato) et le panoramique qui tourne.
- **Existant (code original)** : un LFO commun à 5 formes (dont Random enchaîné en douceur), calé sur le tempo ou
  libre, trois traitements (Tremolo, Vibrato, Auto Pan) avec fondu entre eux, 6 modes.
- **Trait signature candidat** : le mode **Drift** (panoramique au hasard, enchaîné en douceur) et l'Auto Pan qui ne
  change jamais la somme mono.
- **Inspirations** : principes publics du tremolo, du vibrato par ligne à retard modulée et du panoramique.
  **Repris en code** : rien.
- **Statut** : en test (à valider à l'oreille dans FL).

## Doubler (catalogue, module 5)

- **Caractère visé** : la sensation d'une piste doublée à la main (deux ou quatre prises), sans le « tourbillon » d'un
  chorus.
- **Existant (code original)** : prises à retards inégaux, dérive lente et irrégulière (deux sinus mêlés, vitesses
  sans rapport simple) calée en cents, image à puissance constante, 5 modes.
- **Trait signature candidat** : le réglage du désaccord **en cents** (et non en profondeur de LFO) et la macro
  **Thick** qui écarte et désaccorde ensemble.
- **Inspirations** : principe du double tracking artificiel (ADT, concept public). **Repris en code** : rien.
- **Statut** : en test (à valider à l'oreille dans FL).

## Bitcrusher (catalogue, module 11)

- **Caractère visé** : la texture des échantillonneurs et consoles d'avant, du grain discret au numérique cassé.
- **Existant (code original)** : bits continus (6,5 bits possible), maintien à cadence réglable avec Jitter, Drive
  avant la quantification, Tone, 5 modes (Sampler, 8-Bit, Console, Lo-Res, Broken).
- **Trait signature candidat** : le **Jitter** (cadence irrégulière, rare dans les bitcrushers simples) et la macro
  **Crush** qui baisse bits et cadence ensemble.
- **Inspirations** : principes publics de la quantification et du sample & hold. **Repris en code** : rien.
- **Statut** : en test (à valider à l'oreille dans FL).

## Lo-Fi / Worn (catalogue, module 13)

- **Caractère visé** : les défauts des vieux supports (vinyle, cassette, radio, bande cassée), combinables.
- **Existant (code original)** : wow sinus + dérive au hasard, flutter, bande passante qui se resserre, saturation de
  bande légère, souffle et craquements qui suivent la musique, trous de niveau au hasard, 5 modes.
- **Trait signature candidat** : la macro **Wear** (tout s'use ensemble, du presque neuf au cassé) et le bruit qui
  « vit avec la musique » (il s'éteint avec elle).
- **Inspirations** : principes publics des défauts de bande et de vinyle (wow, flutter, souffle, craquements).
  **Repris en code** : rien.
- **Statut** : en test (à valider à l'oreille dans FL).

## Reverse (catalogue, module 17)

- **Caractère visé** : le son « aspiré » de la bande retournée, en rythme avec le morceau.
- **Existant (code original)** : segments calés sur la grille de l'hôte (comme le HalfTime : mêmes divisions, même
  bouton T), relus en miroir, enveloppe Fade / Swell, passage tel quel au démarrage, 5 modes.
- **Trait signature candidat** : la macro **Swell** (de la coupe nette à la montée lente) et les segments en triolets.
- **Inspirations** : principe public de la lecture inversée par tampon. **Repris en code** : rien.
- **Statut** : en test (à valider à l'oreille dans FL).

## Pitch Shift (catalogue, module 14)

- **Caractère visé** : octaves et harmonies immédiates, avec le léger grain des transpositeurs à bande.
- **Existant (code original)** : deux têtes tournantes sur le tampon de capture, fondus en sinus², Spread gauche /
  droite en cents, Tone, 5 modes (octaves, quinte, quarte, sub).
- **Trait signature candidat** : la macro **Spread** (transposé élargi par un désaccord gauche / droite) et le mode
  **Sub** (deux octaves dessous, assombri).
- **Inspirations** : principe public des transpositeurs à têtes tournantes. **Repris en code** : Signalsmith Stretch et Linear
  (MIT), non modifiés, pour le moteur Spectral (v0.11) ; le moteur Tape reste original.
- **Statut** : en test (à valider à l'oreille dans FL).

## Granular (catalogue, module 15)

- **Caractère visé** : transformer une mélodie en nuage, texture ou éclats, avec un résultat musical tout de suite.
- **Existant (code original)** : grains de Hann sur le tampon de capture, départ sans jamais lire le futur, hauteur,
  octaves et sens au hasard par grain, Freeze, 5 modes.
- **Trait signature candidat** : la macro **Chaos** à deux sens (en dessous du milieu, les grains s'assagissent ; au-dessus,
  ils s'éparpillent) et le mode **Shimmer** (octaves au hasard).
- **Inspirations** : principe public de la synthèse granulaire (Roads, « Microsound »). **Repris en code** : rien.
- **Statut** : en test (à valider à l'oreille dans FL).

## Splinter (v14, id `scatter`, module Creative)
- **Trait signature** : le motif est une fonction pure de la graine et du numéro du pas. Le même réglage redonne
  exactement le même découpage à chaque lecture, à chaque rendu, quelle que soit la taille des blocs ; RANDOMIZE en tire
  un autre. Les pas non touchés restent le son direct (latence 0, Amount 0 % = sec), et une tranche « déplacée » est
  toujours la plus récente possible (la mesure en cours si elle est déjà passée), donc le découpage suit la musique au
  lieu de rejouer une vieille boucle.
- **CHAOS** : six transformations par pas (tape stop, reverse, stutter rapide 2 à 4 sous-pas, demi-vitesse, octave
  haute, gate), tirées avec la même graine, seulement parmi les types cochés ; fondus en S de 2 à 8 ms partout.
- **Inspiration** : le concept des séquenceurs de pas qui réarrangent l'audio entrant (le brief cite le plugin de la
  suite dBlue). Rien de repris : ni code, ni structure, ni noms, ni presets. Moteur écrit de zéro (`SliceEngine`),
  partagé avec Mutation.
- **Original** : la décision sans état (hasard par hachage graine + pas), la règle « source la plus récente », le
  passage direct des pas non touchés, la jauge des pas sur la bande.
- **Nom** : « Scatter » existe déjà (SoundGhost Scatter, granulaire ; Scatterit) : libellé Splinter, id gardé.

## Mutation (v14, concept B « Génétique », module Creative)
- **Trait signature : l'hérédité.** Le motif de transformations (le génome) se répète à l'identique, donc il groove ; à
  chaque génération (Evolve : 1, 2, 4 ou 8 mesures, ou figé) 1 ou 2 pas mutent et tout le reste est hérité. Le son
  évolue lentement au lieu de changer du tout au tout.
- **Rejouable** : le génome d'une génération est recalculé depuis la graine (Gene) et le numéro de génération, tiré de
  la position dans le morceau. Un retour au début, un saut, un rendu hors-ligne redonnent le même motif (testé).
- **Transformations** : le même pas de la mesure précédente (le cocon), à l'envers, une octave plus bas, ralenti
  jusqu'à l'arrêt, répété (2 à 4 sous-pas), coupé en gate, ou en silence. Pas d'octave haute (le cocon descend).
- **Moteur** : `SliceEngine`, partagé avec Splinter (latence 0, son direct pour les pas intacts, fondus en S).
- **Pas fait** : le « flou en grains » du concept (le moteur n'a pas encore de transformation granulaire).
- **Inspiration** : aucune reprise ; concept original documenté dans `docs/MUTATION-concepts.md`.

