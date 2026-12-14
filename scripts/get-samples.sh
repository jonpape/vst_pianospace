#!/usr/bin/env bash
# Downloads the Salamander Grand Piano V3 samples (about 800 MB) into the
# folder Pianospace looks in by default:
#
#   ~/Music/Pianospace/SalamanderGrandPiano
#
# Pass a different folder as the first argument to install somewhere else,
# then point Pianospace at it with "Samples folder...".
#
# Samples: Alexander Holm, CC-BY 3.0. SFZ remap: sfzinstruments.

set -euo pipefail

DEST="${1:-$HOME/Music/Pianospace/SalamanderGrandPiano}"
REPO="https://github.com/sfzinstruments/SalamanderGrandPiano"

if [ -f "$DEST/Samples/C4v8.flac" ]; then
    echo "Samples are already installed in: $DEST"
    exit 0
fi

if [ -e "$DEST" ] && [ -n "$(ls -A "$DEST" 2>/dev/null)" ]; then
    echo "$DEST already exists and isn't a complete sample folder."
    echo "Move or delete it, or pass a different folder:  $0 /path/to/folder"
    exit 1
fi

mkdir -p "$(dirname "$DEST")"

if command -v git >/dev/null 2>&1; then
    echo "Downloading samples with git (about 800 MB)..."
    git clone --depth 1 "$REPO.git" "$DEST"
    rm -rf "$DEST/.git"
else
    echo "git not found, downloading the zip instead (about 800 MB)..."
    TMP="$(mktemp -d)"
    trap 'rm -rf "$TMP"' EXIT
    curl -fL --progress-bar -o "$TMP/salamander.zip" "$REPO/archive/refs/heads/master.zip"
    unzip -q "$TMP/salamander.zip" -d "$TMP"
    mv "$TMP/SalamanderGrandPiano-master" "$DEST"
fi

if [ -f "$DEST/Samples/C4v8.flac" ]; then
    echo
    echo "Done. Samples installed in: $DEST"
    echo "Open Pianospace and it will load them automatically."
else
    echo "Download finished but the samples weren't where expected. Check $DEST"
    exit 1
fi
