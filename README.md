# Fables x The Mix : plugins de test pour Mac

PARALLEL + la suite de plugins The Mix x Fables. Version de test : VST3 (Ableton, Reaper, Cubase...), AU (Logic) et versions autonomes (.app). Apple Silicon et Intel, macOS 11 ou plus. Pas de Pro Tools (AAX) pour l'instant.

## Installer (rien à compiler)

1. Onglet **Actions** du dépôt, dernière compilation verte, en bas : **Artifacts** > `Fables-x-The-Mix-Mac`. Télécharger, dézipper (deux fois si besoin).
2. Clic droit sur `Installer.command` > **Ouvrir** > **Ouvrir**. macOS demande confirmation la première fois : plugins non signés Apple (test).
3. Relancer le DAW. Logic : Réglages > Plug-ins > rescanner si besoin.

Toujours bloqué : Terminal, `xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins`, Entrée.

## Compiler soi-même (si les Actions échouent)

Prérequis : Xcode (App Store) et CMake (`brew install cmake`). Prompt à donner à Claude Code dans ce dossier :

> Compile ce projet pour Mac en suivant `.github/workflows/mac.yml` : clone JUCE au commit indiqué dans `Krysalys/JUCE`, ajoute le format AU, compile en Release (arm64 + x86_64), puis installe les .vst3 dans ~/Library/Audio/Plug-Ins/VST3 et les .component dans ~/Library/Audio/Plug-Ins/Components. Corrige les erreurs de compilation propres au Mac sans changer le son ni l'interface.
