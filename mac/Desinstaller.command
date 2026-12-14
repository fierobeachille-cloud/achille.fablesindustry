#!/bin/bash
# Desinstalle tous les plugins Fables x The Mix (VST3 + AU, toutes versions). Les autres plugins ne sont pas touches.
cd "$(dirname "$0")"
source ./common.sh
echo ""
echo "FABLES x THE MIX - ferme ton DAW (Logic, Ableton...) avant de continuer."
echo ""
OLD="$(find_old)"
if [ -z "$OLD" ]; then
    echo "Aucun plugin de la suite trouve : rien a desinstaller."
else
    echo "Plugins de la suite trouves :"
    echo "$OLD" | sed 's/^/  /'
    echo ""
    read -r -p "Tout desinstaller ? [o/N] " a
    case "$a" in
        o*|O*|y*|Y*) echo "$OLD" | remove_old && echo "Suite desinstallee." || echo "Certains plugins n'ont pas pu etre supprimes : ferme le DAW et relance." ;;
        *) echo "Annule, rien n'a ete supprime." ;;
    esac
    killall -9 AudioComponentRegistrar 2>/dev/null
fi
read -n 1 -p "Appuie sur une touche pour fermer."
