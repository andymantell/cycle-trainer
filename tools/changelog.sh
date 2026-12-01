#!/bin/sh
# Every published release's notes, as the game's What's new screen reads
# them (src/whats_new.h): tools/changelog.sh <out.json>
#
# The release workflow runs this before packing, so each build carries the
# notes of its own version and all those before it, and shows them without
# the internet. Drafts and pre-releases are left out. Needs gh, signed in
# (GH_TOKEN in a workflow).
set -eu
REPO=${GITHUB_REPOSITORY:-andymantell/cycle-trainer}
OUT=$1
gh api "repos/$REPO/releases?per_page=100" \
  --jq '[.[] | select(.draft | not) | select(.prerelease | not) | {tag: .tag_name, date: .published_at, body: (.body // "")}]' > "$OUT.tmp"
mv "$OUT.tmp" "$OUT"
echo "notes for $(jq length "$OUT") releases in $OUT"
