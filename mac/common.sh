# Commun a Installer.command et Desinstaller.command : trouver et supprimer les plugins de la suite (toutes versions).
# Un plugin est de la suite si son nom (sans "TM ") en fait partie ET si son identifiant est com.fablesaudio.* ou
# com.momentum.* (ancien PARALLEL 0.5). Les autres plugins ne sont jamais touches.
SUITE="Parallel|Fragmentz|Ekoz|Reflekt|Throwz|Chorus|Phaser|Flanger|Pumper|Modulation|Doubler|Stereo Width|StereoWidth|Distortion|Bitcrusher|Lo-Fi|LoFi|HalfTime|Half Time|Reverse|Pitch Shift|PitchShift|Granular|Splinter|Mutation"
DIRS=("$HOME/Library/Audio/Plug-Ins/VST3" "$HOME/Library/Audio/Plug-Ins/Components" "/Library/Audio/Plug-Ins/VST3" "/Library/Audio/Plug-Ins/Components")

find_old() {
    for dir in "${DIRS[@]}"; do
        [ -d "$dir" ] || continue
        find "$dir" -maxdepth 3 \( -name "*.vst3" -o -name "*.component" \) -print -prune 2>/dev/null | while IFS= read -r p; do
            base="$(basename "$p")"; base="${base%.*}"; base="${base#TM }"
            echo "$base" | grep -Eqx "$SUITE" || continue
            id="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' "$p/Contents/Info.plist" 2>/dev/null)"
            case "$id" in com.fablesaudio.*|com.momentum.*) echo "$p" ;; esac
        done
    done
}

remove_old() {
    local failed=0
    while IFS= read -r p; do
        [ -n "$p" ] || continue
        case "$p" in
            /Library/*) sudo rm -rf "$p" ;;   # dossier systeme : mot de passe du Mac demande
            *) rm -rf "$p" ;;
        esac
        if [ -e "$p" ]; then echo "  IMPOSSIBLE : $p"; failed=1; else echo "  supprime : $p"; fi
    done
    return $failed
}
