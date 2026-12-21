# Sybil

Dé-esseur pour voix seule : il écoute la piste, repère les S et les attaques (T, K, P) un par un, et les baisse avec un gain fixe. Ce n'est pas un compresseur multibande. Étude et mesures : `docs/VEILLE.md`.

Nom de travail : d'après un audit, Antares a déjà un dé-esseur nommé Sybil. À changer avant toute diffusion.

## Compiler (Windows, Visual Studio 2022)

Depuis la racine du dépôt :

```
git clone --filter=blob:none https://github.com/juce-framework/JUCE Krysalys/JUCE
git -C Krysalys/JUCE checkout 454fe891acc8204f99f4ef1e3a28c84b1a4da145
cmake -S Sybil -B Sybil/build
cmake --build Sybil/build --config Release --parallel 8 --target Sybil_VST3 Sybil_Standalone
```

Tests : ajouter `-DSYBIL_CATCH_DIR=<sources de Catch2 v3>` au premier `cmake`, puis compiler et lancer `SybilTests`.

Zip pour un testeur : `Sybil/installer/Construire le zip.ps1`, qui écrit dans `Sybil/dist`.

Mac : jamais compilé. Sybil n'est pas dans le workflow « Build Mac ».
