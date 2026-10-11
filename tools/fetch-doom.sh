#!/bin/sh
# Orvix OS - fetch the two things the Doom port needs and does not carry.
#
#     ./tools/fetch-doom.sh
#
# Neither is ours, so neither is in the repository:
#
#   doom/engine/    doomgeneric, which is id Software's Doom with a
#                   platform layer small enough to port. GPLv2.
#                   https://github.com/ozkl/doomgeneric
#
#   doom/DOOM1.WAD  the shareware episode, "Knee-Deep in the Dead".
#                   id Software have allowed this one file to be
#                   redistributed freely since 1993; the registered
#                   WADs have not and must not go here.
#
# Without them the kernel still builds and the Doom window says so.
# The eight platform backends doomgeneric ships with are skipped: Orvix
# has its own, in doom/doomgeneric_orvix.c.
set -eu

cd "$(dirname "$0")/.."

WAD_MD5=f0cefca49926d00903cf57551d901abe	# DOOM1.WAD v1.9, 4196020 bytes

if [ -d doom/engine ] && [ -n "$(ls doom/engine/*.c 2>/dev/null)" ]; then
	echo "  engine:   already in doom/engine"
else
	echo "  engine:   fetching doomgeneric..."
	tmp=$(mktemp -d)
	trap 'rm -rf "$tmp"' EXIT
	curl -sSL -o "$tmp/dg.tar.gz" \
	     https://codeload.github.com/ozkl/doomgeneric/tar.gz/refs/heads/master
	tar xzf "$tmp/dg.tar.gz" -C "$tmp"
	src=$tmp/doomgeneric-master/doomgeneric

	mkdir -p doom/engine
	cp "$src"/*.h doom/engine/
	for f in "$src"/*.c; do
		case "$(basename "$f")" in
		# Other people's platform layers, and the sound and input
		# backends that need libraries Orvix does not have.
		doomgeneric_*.c|i_sdl*.c|i_allegro*.c|i_cdmus.c|\
		i_joystick.c|icon.c|dummy.c) continue ;;
		esac
		cp "$f" doom/engine/
	done
	cp "$tmp/doomgeneric-master/LICENSE" doom/engine/LICENSE
	echo "  engine:   $(ls doom/engine/*.c | wc -l) sources in doom/engine"
fi

if [ -f doom/DOOM1.WAD ]; then
	echo "  game data: already in doom/DOOM1.WAD"
else
	echo "  game data: doom/DOOM1.WAD is not here."
	echo ""
	echo "  The shareware WAD is freely redistributable but is not"
	echo "  reliably downloadable from any one stable URL. If you have"
	echo "  a copy of Doom installed, or a shareware archive, put"
	echo "  DOOM1.WAD in doom/. Any IWAD works -- point the build at a"
	echo "  different one with:"
	echo ""
	echo "      make WAD=/path/to/other.wad"
	echo ""
	echo "  The v1.9 shareware WAD is 4196020 bytes, md5 $WAD_MD5."
fi

if [ -f doom/DOOM1.WAD ] && command -v md5sum >/dev/null 2>&1; then
	got=$(md5sum doom/DOOM1.WAD | cut -d' ' -f1)
	if [ "$got" != "$WAD_MD5" ]; then
		echo "  note:     that WAD is not the v1.9 shareware one"
		echo "            (md5 $got). It will still be used."
	fi
fi

echo ""
echo "  Now run: make"
