#!/bin/sh
# Packs a release: packaging/package.sh <build dir> <out.tar.gz>
# The tarball holds the game, its data and the launcher, flat, and a
# .sha256 beside it is what the updater checks the download against.
set -eu
SRC=$(cd "$(dirname "$0")/.." && pwd)
BUILD=$1
OUT=$2
STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT
cp "$BUILD/trainer" "$STAGE/"
strip "$STAGE/trainer"
cp -r "$SRC/assets" "$SRC/shaders" "$SRC/courses" "$SRC/workouts" "$STAGE/"
cp "$SRC/packaging/run.sh" "$STAGE/"
# Every release's notes, for What's new (tools/changelog.sh makes it).
if [ -f "$SRC/changelog.json" ]; then cp "$SRC/changelog.json" "$STAGE/"; fi
chmod +x "$STAGE/run.sh" "$STAGE/trainer"
"$STAGE/trainer" --version > "$STAGE/VERSION"
tar -czf "$OUT" -C "$STAGE" .
(cd "$(dirname "$OUT")" && sha256sum "$(basename "$OUT")" > "$(basename "$OUT").sha256")
echo "packed $OUT ($(cat "$STAGE/VERSION"))"
