#!/bin/sh
# Put the web page together in build/site, ready to be uploaded as it is.
#
#   make site
#
# The page itself is in site/. What it is missing is made here: the disk of
# the machine that runs in the page, which is Orvix built with LIMITED=1, and
# the two downloads, which are the ordinary Orvix. Both start from an empty
# disk: build/orvix.img has your own files in it, and this is for everybody.
set -e
B=${1:-build}
OUT=$B/site
LIM=$B/limited
REL=$B/release

rm -f "$LIM/orvix.img" "$REL/orvix.img"
${MAKE:-make} BUILD="$LIM" LIMITED=1 "$LIM/orvix.img"
${MAKE:-make} BUILD="$REL" all utm

rm -rf "$OUT"
mkdir -p "$OUT/downloads"
cp -r site/. "$OUT/"
rm -f "$OUT/BRIEF.md"
# Packed, and not called .gz: some servers would unpack it on the way.
gzip -9nc "$LIM/orvix.img" > "$OUT/machine/orvix.bin"
gzip -9nc site/machine/v86.wasm > "$OUT/machine/v86.bin"
rm "$OUT/machine/v86.wasm"
# Too big to be built into the machine: it fetches it when somebody wants it.
for f in apps/built/doom-*.opk; do cp "$f" "$OUT/machine/"; done
cp "$REL/orvix.iso" "$REL/Orvix-for-UTM.zip" "$OUT/downloads/"
echo "$OUT: $(du -sh "$OUT" | cut -f1), of which the downloads are $(du -sh "$OUT/downloads" | cut -f1)"
echo "look at it: python3 -m http.server -d $OUT 8000"
