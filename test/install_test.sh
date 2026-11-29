#!/bin/sh
# packaging/install.sh against a pretend GitHub (file:// URLs): it installs
# a release signed with a listed key, and refuses an unsigned one, one
# signed with another key, and one signed for another tag. Also checks its
# key list is the same as src/release_key.h's.
#   install_test.sh <install.sh> <sign.sh> <release_key.h> <scratch dir>
set -u
INSTALL=$1
SIGN=$2
KEYH=$3
DIR=$4
ASSET=cycle-trainer-linux-x86_64.tar.gz
fails=0
check() { if ! eval "$1"; then echo "FAIL: $1"; fails=$((fails + 1)); fi; }

# The same keys in both places.
inC=$(sed -n '/kReleaseKeys/,/};/p' "$KEYH" | grep -o '"[^"]*"' | tr -d '"' | sort)
inSh=$(sed -n '/^KEYS=/,/^"}/p' "$INSTALL" | grep -v '^KEYS=\|^"}' | tr -d ' ' | grep . | sort)
check '[ "$inC" = "$inSh" ]'

rm -rf "$DIR"
mkdir -p "$DIR/stage/shaders" "$DIR/dl" "$DIR/api/repos/andymantell/cycle-trainer/releases"
printf '#!/bin/sh\necho v9.0.0\n' > "$DIR/stage/trainer"
printf '#!/bin/sh\n' > "$DIR/stage/run.sh"
chmod +x "$DIR/stage/trainer"
tar -czf "$DIR/dl/$ASSET" -C "$DIR/stage" .
(cd "$DIR/dl" && sha256sum "$ASSET" > "$ASSET.sha256")
url="file://$DIR/dl/$ASSET"
printf '{"tag_name": "v9.0.0", "assets": [{"browser_download_url": "%s"}]}' "$url" \
  > "$DIR/api/repos/andymantell/cycle-trainer/releases/latest"
openssl genpkey -algorithm ed25519 -out "$DIR/good.pem" 2>/dev/null
openssl genpkey -algorithm ed25519 -out "$DIR/other.pem" 2>/dev/null
pub=$(openssl pkey -in "$DIR/good.pem" -pubout | grep -v -- -----)

try() {
  rm -rf "$DIR/home"
  CYCLE_TRAINER_HOME="$DIR/home" CYCLE_TRAINER_API="file://$DIR/api" CYCLE_TRAINER_KEYS="other $pub" \
    sh "$INSTALL" > "$DIR/out" 2>&1
}

try  # no .sig
check '[ $? -ne 0 ] && [ ! -e "$DIR/home/current" ] && grep -q "isn.t signed" "$DIR/out"'
sh "$SIGN" "$DIR/dl/$ASSET" v9.0.0 "$DIR/other.pem" > /dev/null
try
check '[ $? -ne 0 ] && [ ! -e "$DIR/home/current" ]'
sh "$SIGN" "$DIR/dl/$ASSET" v8.0.0 "$DIR/good.pem" > /dev/null
try
check '[ $? -ne 0 ] && [ ! -e "$DIR/home/current" ]'
sh "$SIGN" "$DIR/dl/$ASSET" v9.0.0 "$DIR/good.pem" > /dev/null
try
check '[ $? -eq 0 ] && [ "$(readlink "$DIR/home/current")" = versions/v9.0.0 ]'
[ "$fails" -eq 0 ] || cat "$DIR/out"

[ "$fails" -eq 0 ] && echo "install: all passed"
exit "$fails"
