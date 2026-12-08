# Socle commun prêt : mode d'emploi

Le socle des plugins seuls (`shared/`) compile, et l'exemple `examples/SingleExample` (le Chorus de Chrysalis) fait office de modèle testé.
Ne modifiez pas `shared/`, `CMakeLists.txt` ni `build.ps1` à la racine : pour un besoin commun, écrivez à la session Fragmentz/Ekoz/Reflekt.

## Un plugin = un dossier `plugins/<Nom>/`

Le CMakeLists racine ajoute tout seul chaque `plugins/*/CMakeLists.txt` (relancer la configuration après en avoir ajouté un).

`plugins/<Nom>/CMakeLists.txt` :

```cmake
fables_add_single(<Nom> CODE <4 lettres uniques, 1 majuscule au moins> DISPLAY_NAME "<Nom affiché>")
```

- Tous les `.cpp`/`.h` du dossier sont compilés, sauf `tests/`.
- Le dossier `tests/`, s'il existe, produit `<Nom>Tests.exe` (Catch2). Il compile avec le code du plugin, moins `PluginEntry.cpp`.
- Codes déjà pris : `Fbx0` (exemple), `Frgz` (Fragmentz), `Ekoz`, `Rflk`.

`plugins/<Nom>/PluginEntry.cpp` :

```cpp
#include "single/SingleProcessor.h"
#include "dsp/modules/HyperChorus.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    SingleSpec spec;
    spec.name = "Chorus";                                       // nom affiché en haut à gauche
    spec.createModule = [] { return std::make_unique<HyperChorus>(); };
    spec.sideControls = { "rate", "width" };                    // suffixes des 2 petits boutons autour du grand
    spec.bigKnobLabel = "Depth";                                // facultatif : nom du grand bouton
    spec.createVisual = [] (SingleProcessor& p) -> std::unique_ptr<juce::Component> { return std::make_unique<MonDessin> (p); }; // facultatif
    spec.editorWidth = 380; spec.editorHeight = 560;            // taille de base (75 à 200 %)
    return new SingleProcessor (std::move (spec));
}
```

## Ce que fait `SingleProcessor`

- Le module est toujours allumé : le bypass est celui de l'hôte.
- Presets = modes du module. Le nom en grand, les flèches et le menu sont branchés. Un point lime s'affiche si un réglage diffère du mode.
- **Grand bouton = Amount, 0 % = sortie sèche exacte (au bit près), dans tous les cas** :
  - module au modèle Amount (`declareAmountModel` : Chorus, Phaser, Flanger, Delay) : c'est la macro du module ;
  - sinon, le socle ajoute un paramètre `amount` (0–100 %, défaut 100 %). Il tient la macro du module à 50 % (= réglages avancés tels quels) et fond sec / module avec la loi de Chrysalis `wet × amount^0,85`. Le sec est retardé de la latence du module ;
  - l'id est `p.getAmountParamId()` et le nom `p.getAmountLabel()`.
- Garde-fou : une valeur non finie remet le module à zéro et coupe le bloc.
- `takeInputPeak()` / `takeOutputPeak()` : crêtes pour les dessins, sans verrou.
- État : XML de l'APVTS.

## Éléments d'interface (`shared/single/Widgets.h`, `Theme.h`, namespace `Mix`)

- Couleurs : `ground panel raised line violet violet2 violet3 lilac lime white ink muted off`. Le lime est réservé à ce qui bouge à l'instant. `bandColour(i)`.
- Polices : `Fonts::title(size)` (Big Shoulders Black), `Fonts::label(size)` (Big Shoulders Bold espacé), `Fonts::text(size, weight)` (Figtree).
- `paintBackground`, `paintHeader`, `paintGrain`, `paintLogo`.
- `Knob (state, paramId, label, big)`, `PresetBar`, `Look`.
- Dessin central : composant libre. Il lit le processeur par ses accesseurs ou par des atomiques, et se rafraîchit avec un `juce::Timer` de 30 Hz au plus.

## Tests (modèle : `examples/SingleExample/tests/ExampleTests.cpp`)

- `#include "SingleTestUtils.h"` : `SingleTest::setParam`, `noise`, `process`, `allFinite`, `maxAbsDiff(a, b, offsetB)`.
- Posez Amount **avant** `prepareToPlay`, sinon la rampe de lissage de 30 ms fausse le test « 0 % = sec ».
- Minimum par plugin : Amount 0 % = sec exact (décalé de `getLatencySamples()`), valeurs finies sur tous les modes à 100 %, restauration de l'état, ouverture de l'éditeur.

## Construire

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1 -Target <Nom>
```

Ce script compile VST3 + Standalone + tests, lance les tests, puis pluginval niveau 10. `-NoValidate` saute pluginval.
Compilez une cible à la fois : plusieurs sessions partagent `build/`.
