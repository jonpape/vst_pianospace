#!/usr/bin/env bash
# Downloads the sample sets Pianospace plays into the folders it looks in
# by default:
#
#   ~/Music/Pianospace/SalamanderGrandPiano   grand piano, about 800 MB
#   ~/Music/Pianospace/jRhodes3d              Rhodes, about 90 MB
#
# Usage:
#   ./get-samples.sh                 both instruments
#   ./get-samples.sh grand           grand piano only
#   ./get-samples.sh rhodes          Rhodes only
#   ./get-samples.sh all /some/dir   install under /some/dir instead
#                                    (then use "Samples folder..." in the plug-in)
#
# Credits:
#   Salamander Grand Piano V3 - Alexander Holm, CC BY 3.0 (SFZ remap: sfzinstruments)
#   jRhodes3d                 - Jeff Learman, CC BY 4.0

set -euo pipefail

WHICH="${1:-all}"
BASE="${2:-$HOME/Music/Pianospace}"

case "$WHICH" in
    all|grand|rhodes) ;;
    *) echo "Usage: $0 [all|grand|rhodes] [install-folder]"; exit 1 ;;
esac

# fetch <name> <github-repo> <dest> <file that proves it's complete> <size>
fetch() {
    local name="$1" repo="$2" dest="$3" probe="$4" size="$5"

    if [ -f "$dest/$probe" ]; then
        echo "$name: already installed in $dest"
        return 0
    fi

    if [ -e "$dest" ] && [ -n "$(ls -A "$dest" 2>/dev/null)" ]; then
        echo "$name: $dest already exists but isn't complete."
        echo "  Move or delete it, then run this again."
        return 1
    fi

    mkdir -p "$(dirname "$dest")"
    echo "$name: downloading (about $size)..."

    if command -v git >/dev/null 2>&1; then
        git clone --depth 1 "https://github.com/$repo.git" "$dest"
        rm -rf "$dest/.git"
    else
        local tmp
        tmp="$(mktemp -d)"
        local branch
        for branch in master main; do
            if curl -fL --progress-bar -o "$tmp/samples.zip" "https://github.com/$repo/archive/refs/heads/$branch.zip"; then
                break
            fi
        done
        unzip -q "$tmp/samples.zip" -d "$tmp/unzipped"
        mv "$tmp/unzipped/"* "$dest"
        rm -rf "$tmp"
    fi

    if [ -f "$dest/$probe" ]; then
        echo "$name: installed in $dest"
    else
        echo "$name: download finished but files weren't where expected. Check $dest"
        return 1
    fi
}

status=0

if [ "$WHICH" = "all" ] || [ "$WHICH" = "grand" ]; then
    fetch "Grand piano" "sfzinstruments/SalamanderGrandPiano" \
          "$BASE/SalamanderGrandPiano" "Samples/C4v8.flac" "800 MB" || status=1
fi

if [ "$WHICH" = "all" ] || [ "$WHICH" = "rhodes" ]; then
    fetch "Rhodes" "sfzinstruments/jlearman.jRhodes3d" \
          "$BASE/jRhodes3d" "jRhodes3d-st/_jRhodes3d-st-no-xfade-flac.sfz" "90 MB" || status=1
fi

if [ $status -eq 0 ]; then
    echo
    echo "Done. Open Pianospace and pick an instrument; the samples load automatically."
fi

exit $status
