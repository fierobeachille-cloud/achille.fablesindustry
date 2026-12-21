# Veille dé-esseurs et choix techniques de Sybil

État au 20 décembre 2026. Les affirmations sur les plugins commerciaux viennent de leurs éditeurs. Aucun n'a été installé ni écouté ici.

## 1. Trois générations de dé-esseurs

| Génération | Principe | Défaut |
|---|---|---|
| Compresseur à bande (Pro-DS, Lisp, la plupart) | Un filtre isole les aigus, un seuil déclenche une baisse qui suit le niveau | Le seuil dépend du niveau de la piste. Seul le haut du S est écrasé, et les voyelles brillantes peuvent être touchées |
| Spectral (soothe2, M-De-Esser 2, Nebula) | Baisse des fréquences qui dépassent, en continu | Très fin, mais agit sur tout le signal, pas seulement sur les S |
| **Par événement** (IcePick, smart:deess, pure:deess) | Reconnaît chaque S, T ou clic avec son début et sa fin, puis le baisse en entier | Demande une écoute préalable ou une avance sur le signal |

La troisième génération refait à la machine le « clip gain » manuel des ingénieurs du son.

## 2. Les plugins du nouveau type

- **[IcePick](https://arcticlabsaudio.com/)** (Arctic Labs Audio, 99 $, essai 14 jours). Le plus proche de la demande. Il capture la voix, puis trouve chaque S, consonne dure et respiration comme un événement séparé. On peut régler chaque événement ou le remplacer par un meilleur S de la même prise. Dans les DAW compatibles ARA, il lit tout le clip sans capture.
- **[smart:deess](https://www.sonible.com/products/smartdeess/)** (sonible, 129 €). Un réseau de neurones reconnaît S, Z, Sh, Ch, T, P sans seuil. Il apprend une « empreinte » de la voix, traite le S entier et peut en changer la couleur.
- **[pure:deess](https://www.sonible.com/products/puredeess/)** (sonible, 39 €). Même moteur en version simple : un grand bouton, une couleur, une écoute de quelques secondes.
- **[Just-DS](https://deesser.voltamix.studio/en)** (Volta, gratuit). Trois détecteurs séparés : S, clics et T, respirations. Retard de 150 ms avec l'avance.
- **[M-De-Esser 2](https://techivation.com/m-de-esser/)** (Techivation, 129 $). Reste une compression spectrale, mais son assistant écoute 4 s pour se régler.

Ajoutés d'après le récap MOMENTUM du 20 décembre (non revérifiés ici) :

- **splitS** (apulSoft). Très proche de Sybil : détection par niveau, brillance et présence d'une hauteur, puis gain plein spectre. Environ 30 ms de retard, 130 ms en mode S-Range.
- **VoiceAssist** (NoiseWorks). Régions modifiables sur la forme d'onde, baisse en volume ou spectrale par région.

**[Lisp](https://www.kvraudio.com/product/lisp-by-sleepy-time-dsp)** (Sleepy-Time DSP, gratuit, 2013) est un dé-esseur classique à code fermé : rien à reprendre, il n'a pas été téléchargé.

## 3. Code récupéré (`references-dsp/deesser/`)

| Projet | Licence | Intérêt |
|---|---|---|
| [talc](https://github.com/epsilon-records/talc) | MIT | Moteur type Pro-DS propre : rapport aigus / signal total, bande à phase linéaire |
| [Axell Velvet](https://github.com/zmardanian/axell-velvet) | AGPL | Détection par réseau de neurones, décisions mesurées et documentées. Étude seulement |
| [de-essr](https://github.com/glitch191/de-essr) | AGPL | Détection indépendante du niveau. Étude seulement |
| [Nebula](https://github.com/subhankardas15071992-cloud/Nebula-De-Esser) | AGPL | Projection spectrale. Étude seulement |
| [ML Sibilance Correction](https://github.com/mwallis45/Machine-Learning-Real-Time-Sibilance-Correction-JUCE) | MIT | Mémoire de master et petits modèles JUCE |
| [Dolby sibilance sample](https://github.com/dolbyio-samples/media-sample-python-sibilance-handling), [de-ess](https://github.com/theaudiobible/de-ess), [DSP_SibilanceDetection](https://github.com/serigo91-dsp/DSP_SibilanceDetection) | CC0 / sans licence / sans licence | Exemples simples |

Aucune ligne de ces projets n'est dans Sybil : le moteur est du code maison, donc sans contrainte si le plugin sort un jour. Les dépôts GitHub « fabfilter-pro-ds » sont des cracks suspects : à éviter.

Repris de nos plugins : JUCE et Catch2 (Chrysalis), thème et polices (Irys), dessin des boutons (The Mix), pluginval.

Brevets repérés dans la recherche, à vérifier par un juriste avant toute vente : [US 11322170 / 12051435](https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/12051435) (dé-esseur indépendant du niveau absolu) et [US 10867620](https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/10867620) (détection et atténuation de la sibilance).

## 4. Comment Sybil fonctionne

1. **Écoute.** Le son passe intact. Sybil mesure le niveau de la voix, la brillance des voyelles et la force des S. Fin automatique après 10 s de voix et 10 S, ou 30 s de voix.
2. **Repérage.** Toutes les 2 ms, il compare les aigus (2,5 à 16 kHz) au corps de la voix (100 à 1500 Hz). La frontière entre voyelle et S est celle apprise pour cette voix.
   Des aigus périodiques sont ceux d'une note : la trame est laissée. Seuls les aigus sont testés, donc un Z reste un S. Exception : un S sifflant, presque une note mais sans corps grave.
3. **Classement.** 30 ms ou plus : S, Ch, Z, F. Moins : transitoire (T, K, clic).
4. **Mesure à l'avance.** Grâce à 120 ms de retard, l'événement est mesuré avant de sortir.
   Chaque événement a une confiance (périodicité et hauteur de ses aigus). En cas de doute, il n'est pas touché.
5. **Baisse.** S'il est trop fort par rapport à la voix, il reçoit un seul filtre fixe du début à la fin, avec des fondus de 5 ms. S'il est correct, il n'est pas touché.
6. **Ailleurs.** La sortie est l'entrée au bit près.

## 5. Mesures (v0.2, dose 50 %)

La v0.1 n'avait été essayée que sur quatre voix. Sur de nouvelles a cappellas, elle prenait les voyelles brillantes et aiguës pour des S. La v0.2 corrige ce défaut.

Chant étiqueté phonème par phonème (opéra de Pékin, hommes et femmes) :

| | Réglage, 11 prises, v0.1 | v0.2 | Contrôle, 7 prises, v0.1 | v0.2 |
|---|---|---|---|---|
| Sifflantes repérées | 291 / 318 | 291 / 318 | 172 / 197 | 173 / 197 |
| Événements baissés | 1343 | 117 | 169 | 81 |
| dont hors de toute consonne | 1298 | 19 | 98 | 6 |
| Voyelles modifiées (durée) | 10,25 % | 0,05 % | 0,88 % | 0,11 % |

- Autres voix, jugées par le réseau de Velvet (il se trompe parfois lui-même) : énergie des S couverte à 93,7 % sur le lot de réglage (93,0 % en v0.1), 91,2 % sur le lot de contrôle (93,8 % en v0.1).
- Deux voix du lot de contrôle (voc15, voc29) ont servi à ajuster la règle des S sifflants. Il n'est donc pas totalement vierge.
- Gain d'entrée de ±12 dB, cinq voix : même résultat à -50 dB près au pire.
- pluginval niveau 10 réussi, 9 tests sur 9 réussis, de 44,1 à 192 kHz.

Sources : [Jingju a cappella](https://zenodo.org/records/1323561) ([partie 3](https://zenodo.org/records/1286350)), [vocadito](https://zenodo.org/records/5557945), [Minutos de realidad, Carlos Shega](https://archive.org/details/MinutosDeRealidadAcapella) (rap espagnol), [Female Acapella Vocals](https://archive.org/details/femaleacapellavocals), [Anny Sky](https://archive.org/details/jamendo-122630) (pop russe) et trois autres titres d'archive.org.

### v0.3 : attaques (K, P, T)

Retour d'écoute : le tout début de certains mots (« cadeau ») passait au travers, ou n'était baissé que quelques millisecondes après. Cause : l'énergie de ces attaques est souvent sous 2,5 kHz, hors de la bande qui sert à repérer les S.

- Détecteur ajouté : enveloppe de 2 ms au-dessus de 700 Hz, saut de 18 dB après un creux, sans note dedans. L'événement part du début du saut. Le niveau est celui du pic, et la baisse est plein spectre.
- Un début de voyelle saute aussi, mais le grave y domine tout de suite : il est laissé.
- Sur 21 voix modernes, parmi 280 sauts bruités trouvés automatiquement : 146 couverts (128 en v0.2), 14 pris trop tard (23), 46 baissés (24). Parmi les cas manqués regardés un à un, la plupart sont des débuts de voyelle. Ce total n'est donc pas un taux d'erreur.
- Sifflantes repérées et voyelles modifiées : inchangées à une sifflante près. Baisses hors consonne : 27 sur 128 (19 sur 117 en v0.2) et 9 sur 86 (6 sur 81).

Repris de l'audit du 20 décembre : analyse correcte quand les canaux sont en opposition de phase, affichage de la baisse obtenue et non demandée, profil signalé quand trop peu de S ont été entendus. Nom : d'après cet audit, Antares a déjà un dé-esseur nommé Sybil. À changer avant toute diffusion.

## 6. Limites

- 120 ms de retard, compensé par le DAW : outil de mixage, pas d'enregistrement.
- Prévu pour une voix seule. Sur un mix, les charlestons seraient pris pour des S.
- Pas de réglage événement par événement, contrairement à IcePick.
- Les P (pops graves) et les respirations ne sont pas traités.
- Environ une sifflante étiquetée sur dix n'est pas repérée.
- Idées du récap gardées pour plus tard : régions modifiables à la main, cible distincte par famille de consonnes, mode direct à faible retard, petit réseau de neurones.
- Les réglages par défaut viennent de mesures, pas d'une écoute : ils restent à valider à l'oreille.
