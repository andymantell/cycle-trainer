#!/bin/sh
# packaging/run.sh with stand-in builds: a fresh version that fails at once
# is rolled back from and marked bad; exit code 42 restarts; a failure of
# a version that isn't fresh is passed on.
#   launcher_test.sh <run.sh> <scratch dir>
set -u
RUN=$1
DIR=$2
fails=0
check() { if ! eval "$1"; then echo "FAIL: $1"; fails=$((fails + 1)); fi; }

rm -rf "$DIR"
mkdir -p "$DIR/versions/v1.0.0" "$DIR/versions/v1.1.0"
cp "$RUN" "$DIR/run.sh"
printf '#!/bin/sh\necho old >> "%s/log"\nexit 0\n' "$DIR" > "$DIR/versions/v1.0.0/trainer"
printf '#!/bin/sh\necho new >> "%s/log"\nexit 1\n' "$DIR" > "$DIR/versions/v1.1.0/trainer"
chmod +x "$DIR"/versions/*/trainer
ln -s versions/v1.1.0 "$DIR/current"
ln -s versions/v1.0.0 "$DIR/previous"
echo v1.1.0 > "$DIR/.fresh"

# The fresh v1.1.0 fails: back to v1.0.0, which runs.
sh "$DIR/run.sh"
check '[ $? -eq 0 ]'
check '[ "$(readlink "$DIR/current")" = versions/v1.0.0 ]'
check '[ "$(cat "$DIR/bad-version")" = v1.1.0 ]'
check '[ ! -e "$DIR/.fresh" ]'
check '[ "$(tr "\n" " " < "$DIR/log")" = "new old " ]'

# A version that isn't fresh failing is just a failure.
rm -f "$DIR/log"
ln -sfn versions/v1.1.0 "$DIR/current"
sh "$DIR/run.sh"
check '[ $? -eq 1 ]'
check '[ "$(readlink "$DIR/current")" = versions/v1.1.0 ]'

# 42 means start again (the second run exits 0).
printf '#!/bin/sh\nif [ -e "%s/again" ]; then exit 0; fi\ntouch "%s/again"\nexit 42\n' "$DIR" "$DIR" > "$DIR/versions/v1.1.0/trainer"
sh "$DIR/run.sh"
check '[ $? -eq 0 ]'
check '[ -e "$DIR/again" ]'

# Options reach the game.
printf '#!/bin/sh\necho "$@" > "%s/args"\n' "$DIR" > "$DIR/versions/v1.1.0/trainer"
sh "$DIR/run.sh" --windowed --low
check '[ "$(cat "$DIR/args")" = "--windowed --low" ]'

# A check run (--ble-scan and the like) of a fresh version: its exit code
# doesn't roll the version back, and the version is still fresh afterwards.
printf '#!/bin/sh\nexit 2\n' > "$DIR/versions/v1.1.0/trainer"
echo v1.1.0 > "$DIR/.fresh"
rm -f "$DIR/bad-version"
for opt in --ble-scan --ble-test --hr-test --version; do
  sh "$DIR/run.sh" $opt
  check '[ $? -eq 2 ]'
  check '[ "$(readlink "$DIR/current")" = versions/v1.1.0 ]'
  check '[ "$(cat "$DIR/.fresh")" = v1.1.0 ]'
  check '[ ! -e "$DIR/bad-version" ]'
done

[ "$fails" -eq 0 ] && echo "launcher: all passed"
exit "$fails"
