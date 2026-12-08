#!/bin/bash
# Installe les plugins Fables x The Mix (VST3 + AU) et leve le blocage macOS (non signes Apple, phase de test).
cd "$(dirname "$0")"
xattr -dr com.apple.quarantine . 2>/dev/null
mkdir -p ~/Library/Audio/Plug-Ins/VST3 ~/Library/Audio/Plug-Ins/Components
for p in *.vst3; do cp -R "$p" ~/Library/Audio/Plug-Ins/VST3/; echo "VST3 : $p"; done
for p in *.component; do cp -R "$p" ~/Library/Audio/Plug-Ins/Components/; echo "AU : $p"; done
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3 ~/Library/Audio/Plug-Ins/Components 2>/dev/null
killall -9 AudioComponentRegistrar 2>/dev/null
echo "Termine. Relance ton DAW (Logic : rescanne les plugins)."
read -n 1 -p "Appuie sur une touche pour fermer."
