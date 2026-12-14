#!/bin/bash
# Installe ou met a jour les plugins Fables x The Mix (VST3 + AU). Propose d'abord de supprimer les anciennes versions.
# Leve le blocage macOS (plugins non signes Apple, phase de test).
cd "$(dirname "$0")"
source ./common.sh
echo ""
echo "FABLES x THE MIX - ferme ton DAW (Logic, Ableton...) avant de continuer."
echo ""
OLD="$(find_old)"
if [ -n "$OLD" ]; then
    echo "Versions deja installees :"
    echo "$OLD" | sed 's/^/  /'
    echo ""
    read -r -p "Les supprimer avant d'installer la nouvelle version (conseille) ? [O/n] " a
    case "$a" in
        n*|N*) echo "Anciennes versions gardees." ;;
        *) echo "$OLD" | remove_old || { echo "Ferme le DAW puis relance Installer.command."; read -n 1 -p "Appuie sur une touche pour fermer."; exit 1; } ;;
    esac
    echo ""
fi
xattr -dr com.apple.quarantine . 2>/dev/null
mkdir -p ~/Library/Audio/Plug-Ins/VST3 ~/Library/Audio/Plug-Ins/Components
for p in *.vst3; do [ -e "$p" ] && cp -R "$p" ~/Library/Audio/Plug-Ins/VST3/ && echo "  VST3 : $p"; done
for p in *.component; do [ -e "$p" ] && cp -R "$p" ~/Library/Audio/Plug-Ins/Components/ && echo "  AU : $p"; done
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3 ~/Library/Audio/Plug-Ins/Components 2>/dev/null
killall -9 AudioComponentRegistrar 2>/dev/null
echo ""
echo "Termine. Relance ton DAW (Logic : rescanne les plugins)."
read -n 1 -p "Appuie sur une touche pour fermer."
