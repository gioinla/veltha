#!/bin/bash
# Wraps the built plugins + apps into one double-clickable macOS installer (.pkg).
# Usage: bash packaging/make-pkg.sh 0.1.0   (run after building into ./build)
set -euo pipefail

VERSION="${1:-0.0.0}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
STAGE="$ROOT/build/pkgroot"
OUT="$ROOT/dist"

rm -rf "$STAGE" "$OUT"
mkdir -p "$STAGE/Library/Audio/Plug-Ins/Components" "$STAGE/Library/Audio/Plug-Ins/VST3" \
         "$STAGE/Applications" "$OUT"

for t in Veltha VelthaFX; do
    a="$ROOT/build/${t}_artefacts/Release"
    cp -R "$a"/AU/*.component        "$STAGE/Library/Audio/Plug-Ins/Components/"
    cp -R "$a"/VST3/*.vst3           "$STAGE/Library/Audio/Plug-Ins/VST3/"
    cp -R "$a"/Standalone/*.app      "$STAGE/Applications/"
done

pkgbuild --root "$STAGE" \
         --identifier com.veltha.installer \
         --version "$VERSION" \
         --install-location / \
         "$OUT/Veltha-$VERSION-mac.pkg"

cp "$ROOT/scripts/harvest-mac-sounds.sh" "$OUT/"
echo "Installer: $OUT/Veltha-$VERSION-mac.pkg"
