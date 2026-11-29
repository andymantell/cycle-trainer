#!/bin/sh
# Signs a packed release: packaging/sign.sh <out.tar.gz> <tag> <key.pem>
# Writes <out.tar.gz>.sig: the base64 Ed25519 signature of one line,
#
#   cycle-trainer-linux-x86_64.tar.gz <tag> <sha256 of the tarball>
#
# which is what the updater (update::signedText in src/updater.h) checks
# with the public keys in src/release_key.h. The tag is in it so that an
# old release can't be passed off as a newer one.
set -eu
OUT=$1
TAG=$2
KEY=$3
ASSET=cycle-trainer-linux-x86_64.tar.gz
sum=$(sha256sum "$OUT" | cut -d' ' -f1)
msg=$(mktemp)
trap 'rm -f "$msg" "$msg.sig" "$msg.pub"' EXIT
printf '%s %s %s\n' "$ASSET" "$TAG" "$sum" > "$msg"
openssl pkeyutl -sign -rawin -inkey "$KEY" -in "$msg" -out "$msg.sig"
base64 -w0 "$msg.sig" > "$OUT.sig"
echo >> "$OUT.sig"
# Check it as the game will: against the public half of the same key.
openssl pkey -in "$KEY" -pubout > "$msg.pub"
openssl pkeyutl -verify -rawin -pubin -inkey "$msg.pub" -in "$msg" -sigfile "$msg.sig" >/dev/null
echo "signed $OUT ($TAG)"
