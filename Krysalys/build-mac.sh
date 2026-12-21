#!/usr/bin/env bash
# Compile Chrysalis sur macOS : VST3, AU (Logic, GarageBand), CLAP et Standalone, en binaire universel (Apple Silicon et
# Intel), puis lance les tests, contrôle les architectures, signe en ad hoc et fabrique le zip.
# Écrit sous Windows : JAMAIS VALIDÉ SUR UN MAC À CE JOUR (le code a seulement été relu par Clang sous Windows).
# Usage : ./build-mac.sh                -> compile, teste, signe (ad hoc), zippe dans dist/
#         ./build-mac.sh --install      -> idem, puis copie dans ~/Library/Audio/Plug-Ins et lance auval
#         ./build-mac.sh --arch arm64   -> une seule architecture (plus rapide)
#         ./build-mac.sh --no-tests     -> sans les tests
# Prérequis : Xcode (ouvert une fois), CMake 3.25 ou plus (brew install cmake), git, réseau (JUCE et Catch2).
set -euo pipefail
cd "$(dirname "$0")"

[[ "$(uname)" == "Darwin" ]] || { echo "Ce script se lance sur un Mac (sous Windows : build.ps1)." >&2; exit 1; }
command -v cmake > /dev/null || { echo "CMake absent : brew install cmake" >&2; exit 1; }

juce=454fe891acc8204f99f4ef1e3a28c84b1a4da145   # JUCE 9.0.4, la version utilisée sous Windows
install=0; tests=ON; archs="arm64;x86_64"

while [[ $# -gt 0 ]]; do
    case "$1" in
        --install) install=1 ;;
        --no-tests) tests=OFF ;;
        --arch) shift; archs="${1:?--arch attend arm64 ou x86_64}" ;;
        *) echo "Option inconnue : $1" >&2; exit 2 ;;
    esac
    shift
done

if [[ ! -f JUCE/CMakeLists.txt ]]; then
    git clone --filter=blob:none https://github.com/juce-framework/JUCE JUCE
    git -C JUCE checkout "$juce"
fi

build=build-mac
artefacts="$build/Chrysalis_artefacts/Release"
version="$(head -1 VERSION | tr -d '[:space:]')"
jobs="$(sysctl -n hw.ncpu)"
targets=(Chrysalis_VST3 Chrysalis_AU Chrysalis_CLAP Chrysalis_Standalone)
[[ $tests == ON ]] && targets+=(Tests)

cmake -B "$build" -DCMAKE_BUILD_TYPE=Release "-DCMAKE_OSX_ARCHITECTURES=$archs" \
      -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 "-DCHRYSALIS_BUILD_TESTS=$tests"
cmake --build "$build" --config Release --parallel "$jobs" --target "${targets[@]}"

if [[ $tests == ON ]]; then
    # Les tests ne dépendent pas les uns des autres : quatre parts en parallèle.
    pids=()
    for i in 0 1 2 3; do "$build/Tests" --shard-count 4 --shard-index "$i" > "$build/tests-$i.txt" 2>&1 & pids+=($!); done
    failed=0
    for p in "${pids[@]}"; do wait "$p" || failed=1; done
    tail -n 3 "$build"/tests-?.txt
    [[ $failed == 0 ]] || { echo "Tests en échec : voir $build/tests-*.txt" >&2; exit 1; }
fi

out="dist/Chrysalis-$version-mac"
mkdir -p "$out/Licences"

for bundle in VST3/Chrysalis.vst3 AU/Chrysalis.component CLAP/Chrysalis.clap Standalone/Chrysalis.app; do
    binary="$artefacts/$bundle/Contents/MacOS/Chrysalis"
    [[ -f "$binary" ]] || { echo "Absent : $binary" >&2; exit 1; }
    for a in ${archs//;/ }; do lipo "$binary" -verify_arch "$a" || { echo "$a absent de $binary" >&2; exit 1; }; done
    # Rien hors du système, sinon le plugin ne marcherait que sur ce Mac.
    if otool -L "$binary" | tail -n +2 | grep -E "/usr/local|/opt/|/Users/"; then echo "Dépendance hors système : $binary" >&2; exit 1; fi
    ditto "$artefacts/$bundle" "$out/$(basename "$bundle")"
    codesign --force --deep -s - "$out/$(basename "$bundle")"   # ad hoc : Gatekeeper demandera quand même confirmation
done

cp THIRD_PARTY_LICENSES.md assets/fonts/OFL-*.txt "$out/Licences/"
printf 'Chrysalis %s pour Mac, compile le %s\n' "$version" "$(date '+%Y-%m-%d')" > "$out/VERSION.txt"
ditto -c -k --keepParent "$out" "$out.zip"
echo "Zip : $PWD/$out.zip"

if [[ $install == 1 ]]; then
    # Pour l'utilisateur courant. Une version déjà installée part à la Corbeille (récupérable).
    for pair in Chrysalis.vst3:VST3 Chrysalis.component:Components Chrysalis.clap:CLAP; do
        name="${pair%%:*}"; folder="$HOME/Library/Audio/Plug-Ins/${pair##*:}"
        mkdir -p "$folder"
        [[ -e "$folder/$name" ]] && mv "$folder/$name" "$HOME/.Trash/$(date +%Y%m%d-%H%M%S)-$name"
        ditto "$out/$name" "$folder/$name"
        echo "Installé : $folder/$name"
    done
    killall -9 AudioComponentRegistrar 2> /dev/null || true
    auval -v aufx Chry Mmtm
fi
