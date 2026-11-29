#!/bin/sh
# Puts the latest release on this computer, ready to update itself, once
# it has checked the release is signed with our key:
#
#   curl -fsSL https://raw.githubusercontent.com/andymantell/cycle-trainer/main/packaging/install.sh | sh
#
# It installs into ~/cycle-trainer (or $CYCLE_TRAINER_HOME), then start the
# game with ~/cycle-trainer/run.sh. Running it again is safe.
set -eu
REPO=andymantell/cycle-trainer
ASSET=cycle-trainer-linux-x86_64.tar.gz
ROOT=${CYCLE_TRAINER_HOME:-$HOME/cycle-trainer}
API=${CYCLE_TRAINER_API:-https://api.github.com}
# The public keys releases are signed with: the same list as
# src/release_key.h (a test checks they match), one per line.
KEYS=${CYCLE_TRAINER_KEYS:-"
"}

for tool in curl tar sha256sum openssl base64; do
  command -v "$tool" >/dev/null || { echo "install: needs $tool" >&2; exit 1; }
done

echo "Asking GitHub for the latest release..."
json=$(curl -fsSL -H "Accept: application/vnd.github+json" "$API/repos/$REPO/releases/latest")
tag=$(printf '%s' "$json" | grep -o '"tag_name": *"[^"]*"' | head -n1 | sed 's/.*"\([^"]*\)"$/\1/')
url=$(printf '%s' "$json" | grep -o '"browser_download_url": *"[^"]*'"$ASSET"'"' | head -n1 | sed 's/.*"\([^"]*\)"$/\1/')
[ -n "$tag" ] && [ -n "$url" ] || { echo "install: no release with $ASSET yet" >&2; exit 1; }
case $tag in *[!A-Za-z0-9._-]* | .*) echo "install: odd release name $tag" >&2; exit 1 ;; esac

mkdir -p "$ROOT/versions"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
echo "Downloading $tag..."
curl -fSL --progress-bar -o "$tmp/$ASSET" "$url"
curl -fsSL -o "$tmp/$ASSET.sha256" "$url.sha256"
(cd "$tmp" && sha256sum -c "$ASSET.sha256" >/dev/null) || { echo "install: checksum mismatch" >&2; exit 1; }
# Signed with one of our keys, for this tarball and this tag (packaging/sign.sh).
curl -fsSL -o "$tmp/$ASSET.sig" "$url.sig" || { echo "install: $tag isn't signed, so it won't be installed" >&2; exit 1; }
printf '%s %s %s\n' "$ASSET" "$tag" "$(sha256sum "$tmp/$ASSET" | cut -d' ' -f1)" > "$tmp/signed"
base64 -d "$tmp/$ASSET.sig" > "$tmp/sig.bin" 2>/dev/null || { echo "install: $tag's signature is damaged" >&2; exit 1; }
signed=""
for key in $KEYS; do
  printf -- '-----BEGIN PUBLIC KEY-----\n%s\n-----END PUBLIC KEY-----\n' "$key" > "$tmp/key.pub"
  if openssl pkeyutl -verify -rawin -pubin -inkey "$tmp/key.pub" -in "$tmp/signed" -sigfile "$tmp/sig.bin" >/dev/null 2>&1; then
    signed=yes
    break
  fi
done
[ -n "$signed" ] || { echo "install: $tag isn't signed with the release key, so it won't be installed" >&2; exit 1; }

rm -rf "$ROOT/versions/.$tag.partial"
mkdir -p "$ROOT/versions/.$tag.partial"
tar -xzf "$tmp/$ASSET" -C "$ROOT/versions/.$tag.partial"
rm -rf "$ROOT/versions/$tag"
mv "$ROOT/versions/.$tag.partial" "$ROOT/versions/$tag"
ln -sfn "versions/$tag" "$ROOT/current.new" && mv -T "$ROOT/current.new" "$ROOT/current"
cp "$ROOT/versions/$tag/run.sh" "$ROOT/run.sh.new" && chmod +x "$ROOT/run.sh.new" && mv "$ROOT/run.sh.new" "$ROOT/run.sh"
rm -f "$ROOT/.fresh" "$ROOT/bad-version"

# The libraries it needs that this computer lacks, if any.
missing=$(ldd "$ROOT/current/trainer" 2>/dev/null | grep "not found" || true)
if [ -n "$missing" ]; then
  echo "The game needs libraries this computer doesn't have:" >&2
  echo "$missing" >&2
  echo "On Debian or Ubuntu: sudo apt install libcurl4 libgl1 libx11-6 libxrandr2 libxinerama1 libxcursor1 libxi6 libglib2.0-0 bluez" >&2
fi
echo "Installed $tag in $ROOT. Start it with: $ROOT/run.sh"
