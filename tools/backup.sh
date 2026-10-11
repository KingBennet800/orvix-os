#!/bin/sh
# Orvix OS - write the whole project history to one file.
#
#     ./tools/backup.sh [destination-directory]
#
# A git bundle is the entire repository -- every commit, every branch,
# all of the history -- in a single file you can copy anywhere. It is
# about 400 KB, which is small enough to email to yourself, drop on a
# stick, or keep in a cloud folder.
#
# To get the project back from one:
#
#     git clone orvix-YYYY-MM-DD.bundle orvix-os
#
# and then ./tools/fetch-doom.sh for the parts that are not ours.
#
# The default destination is ~/orvix-backups, which is on the same disk
# as the project -- that protects against deleting the project, and
# against nothing else. Pass a directory on a stick or a different
# machine for a backup that survives the disk.
set -eu

cd "$(dirname "$0")/.."

DEST=${1:-$HOME/orvix-backups}
STAMP=$(date +%Y-%m-%d-%H%M)
OUT=$DEST/orvix-$STAMP.bundle

if ! git rev-parse --git-dir >/dev/null 2>&1; then
	echo "backup: this is not a git repository yet. Start one with:" >&2
	echo "    git init && git add -A && git commit -m 'Orvix OS'" >&2
	exit 1
fi

# Uncommitted work is not in the history, so it would not be in the
# bundle. Say so rather than quietly backing up yesterday's state.
if [ -n "$(git status --porcelain)" ]; then
	echo "  note: there are uncommitted changes. They will NOT be in"
	echo "        this bundle. Commit them first with:"
	echo "            git add -A && git commit -m 'what changed'"
	echo ""
fi

mkdir -p "$DEST"
git bundle create "$OUT" --all 2>&1 | sed 's/^/  /'

echo ""
echo "  wrote $OUT ($(du -h "$OUT" | cut -f1))"
echo ""
echo "  This is the whole history in one file. Copy it somewhere that"
echo "  is not this disk -- that is the half that actually matters."
echo ""

# Keep the last ten and no more; a directory of hundreds of bundles is
# its own kind of lost.
count=$(ls -1 "$DEST"/orvix-*.bundle 2>/dev/null | wc -l)
if [ "$count" -gt 10 ]; then
	ls -1t "$DEST"/orvix-*.bundle | tail -n +11 | while read -r old; do
		rm -f "$old"
		echo "  pruned $(basename "$old")"
	done
fi
