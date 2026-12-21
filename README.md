# Fables x The Mix : plugins pour Mac (à compiler)

Contenu : PARALLEL + la suite The Mix (dont Throwz) (code dans `tmf/code`, DSP partagé dans `Calyx/source/dsp`).
Formats produits : VST3, AU (Logic) et Standalone, binaire universel (Apple Silicon + Intel).
Pas d'AAX/Pro Tools : il faut le programme développeur Avid et la signature PACE.

## Méthode A : compiler sur ton Mac avec Claude Code (recommandé)

Prérequis : Xcode (App Store, puis l'ouvrir une fois), CMake (`brew install cmake`), git.

Ouvre Claude Code dans le dossier du repo cloné et colle ce prompt :

> Compile ce projet JUCE pour macOS. Étapes :
> 1. `git clone --filter=blob:none https://github.com/juce-framework/JUCE Krysalys/JUCE && git -C Krysalys/JUCE checkout 454fe891acc8204f99f4ef1e3a28c84b1a4da145`
> 2. Ajoute le format AU : `sed -i '' 's/FORMATS VST3 Standalone/FORMATS VST3 AU Standalone/' tmf/code/CMakeLists.txt tmf/code/plugins/Parallel/CMakeLists.txt`
> 3. `cmake -S tmf/code -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 -DSINGLES_BUILD_TESTS=OFF`
> 4. `cmake --build build --config Release --parallel`
> 5. Si une erreur de compilation apparaît, corrige-la sans changer le son ni l'interface, et relance.
> 6. Signe en ad hoc : `codesign --force --deep -s - <chaque .vst3/.component/.app>` trouvés dans `build/plugins/*_artefacts/Release`.
> 7. Copie les `.vst3` dans `~/Library/Audio/Plug-Ins/VST3`, les `.component` dans `~/Library/Audio/Plug-Ins/Components`, puis `xattr -dr com.apple.quarantine` sur chacun.
> 8. Lance `auval -a` pour vérifier que Logic voit les AU.
> 9. Zippe le tout (`ditto -c -k`) avec `mac/Installer.command`, `mac/Desinstaller.command`, `mac/common.sh` et `mac/LISEZ-MOI.txt` pour les autres testeurs.

## Méthode B : compiler sur GitHub (sans Mac)

1. Sur GitHub : onglet **Actions** > **Build Mac** > **Run workflow**.
2. Attends la coche verte (15-30 min), ouvre le run, télécharge l'artefact `Fables-x-The-Mix-Mac`.
3. Si le job reste bloqué (« capacity constraints »), édite `.github/workflows/mac.yml`, ligne `runs-on:`, essaie `macos-15`, `macos-14` ou `macos-15-intel`.
4. Attention : sur un repo privé, les minutes Mac coûtent des crédits. Sur un repo **public**, elles sont gratuites.

## Krysalys (Chrysalis)

Le rack d'effets a son propre dossier : `Krysalys/`. Zip Windows prêt à installer dans `Krysalys/windows`, script Mac `Krysalys/build-mac.sh`, mode d'emploi dans `Krysalys/README.md`.

## Installer (pour les testeurs)

1. Dézippe, clic droit sur `Installer.command` > **Ouvrir**. Il propose de supprimer les anciennes versions avant d'installer (mise à jour propre). `Desinstaller.command` enlève toute la suite.
2. Si macOS bloque : Terminal, `xattr -dr com.apple.quarantine ~/Downloads/Fables*`, puis relance.
3. Relance Logic/Ableton : les plugins s'appellent « TM … » et « PARALLEL ».
