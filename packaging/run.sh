#!/bin/sh
# Starts the installed game: ~/cycle-trainer/run.sh [game options].
#
# The game updates itself by unpacking a new release into versions/ and
# pointing `current` at it (see src/updater.h). If that new version then
# fails within 30 seconds of its first start, this goes back to `previous`,
# notes the version in bad-version so it isn't fetched again, and starts
# the old one. Exit code 42 from the game means "start me again".
ROOT=$(dirname "$(readlink -f "$0")")

# The checks that print and exit (--version, --ble-scan, --ble-test,
# --hr-test) aren't a start of the game: their exit codes say nothing about
# whether a new version works, so they neither roll it back nor use up its
# first start.
for arg in "$@"; do
  case $arg in
    --version | --ble-scan | --ble-test | --hr-test) exec "$ROOT/current/trainer" "$@" ;;
  esac
done

while :; do
  fresh=""
  if [ -f "$ROOT/.fresh" ]; then
    tag=$(cat "$ROOT/.fresh")
    [ "$(readlink "$ROOT/current")" = "versions/$tag" ] && fresh=$tag
  fi
  started=$(date +%s)
  "$ROOT/current/trainer" "$@"
  rc=$?
  if [ -n "$fresh" ]; then
    rm -f "$ROOT/.fresh"
    if [ "$rc" -ne 0 ] && [ "$rc" -ne 42 ] && [ $(($(date +%s) - started)) -lt 30 ] && [ -L "$ROOT/previous" ]; then
      echo "$fresh" > "$ROOT/bad-version"
      ln -sfn "$(readlink "$ROOT/previous")" "$ROOT/current.new" && mv -T "$ROOT/current.new" "$ROOT/current"
      echo "cycle-trainer: $fresh didn't start (exit $rc), back to $(readlink "$ROOT/current")" >&2
      continue
    fi
  fi
  [ "$rc" -eq 42 ] && continue
  exit "$rc"
done
