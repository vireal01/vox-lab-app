#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
deps="$PWD/.native"
mkdir -p "$deps"
fetch() {
    local name=$1 url=$2 revision=$3 source
    source="${VOX_NATIVE_CACHE:-}/$name"
    if [[ ! -d "$deps/$name/.git" ]]; then
        if [[ -d "$source/.git" ]]; then url="$source"; fi
        git clone --no-checkout "$url" "$deps/$name"
    fi
    git -C "$deps/$name" checkout --detach "$revision"
    test -z "$(git -C "$deps/$name" status --porcelain)"
}
fetch TinyTTSTools https://github.com/pschatzmann/TinyTTSTools.git 99a190ddf5cdbb3e4b050b7f6a5e1a8c24f25cd1
fetch esp-picotts https://github.com/DiUS/esp-picotts.git 4ff043750e937587194a5cfc7c8b1bfe494183ae
fetch DaisySP https://github.com/daisyAudio/DaisySP.git 2c72eaf9eac5fc0dca1919d65d606da907832618
fetch DaisySP-LGPL https://github.com/daisyAudio/DaisySP-LGPL.git c89d380c62620d6fee9105c5035e081c9b7ea843

tools="$deps/tools-$(git hash-object scripts/formant-f1-gain.patch)-$(git hash-object scripts/formant-joins.patch)-$(git hash-object scripts/diphone-adpcm-cache.patch)-$(git hash-object scripts/formant-desktop-seed.patch)"
if [[ ! -d "$tools" ]]; then
    staged=$(mktemp -d "$deps/tools.XXXXXX")
    trap 'rm -rf "$staged"' EXIT
    cp -R "$deps/TinyTTSTools/src/." "$staged/"
    for patch in scripts/{formant-f1-gain,formant-joins,diphone-adpcm-cache,formant-desktop-seed}.patch; do
        patch -s -d "$staged" -p1 < "$patch"
    done
    mv "$staged" "$tools"
    trap - EXIT
fi
printf '%s\n' "$(basename "$tools")" > "$deps/tools-path"
assets="$deps/assets"
mkdir -p "$assets/pico" "$assets/licenses"
cp "$deps/esp-picotts/pico/lang"/en-US*.bin "$assets/pico/"
cp "$deps/TinyTTSTools/LICENSE" "$assets/licenses/TinyTTSTools.txt"
cp "$deps/DaisySP/LICENSE" "$assets/licenses/DaisySP.txt"
cp "$deps/DaisySP-LGPL/LICENSE" "$assets/licenses/DaisySP-LGPL.txt"
cp "$deps/esp-picotts/pico/lib/NOTICE" "$assets/licenses/Pico-NOTICE.txt"

mkdir -p "$deps/daisy-overrides/Effects"
cp "$deps/DaisySP/Source/Effects/pitchshifter.h" "$deps/daisy-overrides/Effects/"
patch -s -d "$deps/daisy-overrides" -p1 < scripts/daisy-pitch-seed.patch
