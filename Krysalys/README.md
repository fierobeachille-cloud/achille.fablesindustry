# Krysalys (Chrysalis 0.11.0)

Rack de 19 effets pour le sound design et le beatmaking, avec 78 presets. Le plugin s'affiche sous le nom « Chrysalis » dans le DAW. Défauts mesurés et suite : `docs/ANALYSE-v0.11.md`.

## Windows : prêt à installer

`windows/Chrysalis-0.11.0-win64.zip` : VST3, CLAP et Standalone. Dézippe, copie `Chrysalis.vst3` dans `C:\Program Files\Common Files\VST3`, puis relance la recherche de plugins du DAW. L'appli n'est pas signée : Windows peut afficher un avertissement.

## Mac : à compiler

Jamais compilé sur un Mac à ce jour. Il faut Xcode (ouvert une fois), CMake (`brew install cmake`) et git.

```
cd Krysalys
./build-mac.sh --install
```

Le script télécharge JUCE, compile VST3, AU, CLAP et Standalone (Apple Silicon et Intel), lance les tests, installe pour l'utilisateur courant et crée `dist/Chrysalis-0.11.0-mac.zip`. Une ancienne version installée part à la Corbeille.

Avec Claude Code, ouvert dans ce dossier, colle :

> Lance `./build-mac.sh --install`. Si une erreur de compilation apparaît, corrige-la sans changer le son ni l'interface, et relance jusqu'à ce que les tests et `auval` passent.

Sans Mac : onglet **Actions** du dépôt, **Build Mac Krysalys**, **Run workflow**. Sur un dépôt privé, les minutes Mac sont payantes.

## Recompiler sous Windows

```
git clone --filter=blob:none https://github.com/juce-framework/JUCE JUCE
git -C JUCE checkout 454fe891acc8204f99f4ef1e3a28c84b1a4da145
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
```
