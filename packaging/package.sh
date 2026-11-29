#!/bin/sh
# Packs a release: packaging/package.sh <build dir> <out.tar.gz>
# The tarball holds the game, its data and the launcher, flat, with a
# .sha256 beside it. The Release workflow then signs it (sign.sh), and the
# .sig is what the updater checks.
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
chmod +x "$STAGE/run.sh" "$STAGE/trainer"
"$STAGE/trainer" --version > "$STAGE/VERSION"
tar -czf "$OUT" -C "$STAGE" .
(cd "$(dirname "$OUT")" && sha256sum "$(basename "$OUT")" > "$(basename "$OUT").sha256")
echo "packed $OUT ($(cat "$STAGE/VERSION"))"
