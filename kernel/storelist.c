/* Made by tools/mkpkg.py from apps/: every application that Orvix will
 * run, and what its file has to be. */
#include "store.h"

const char store_place[] =
	"https://raw.githubusercontent.com/KingBennet800/orvix-os/updates/apps/";

const struct store_app store_apps[] = {
{ "blocks", "1.0", "Blocks",
  "games",
  "Falling pieces, and rows to clear",
  "Left and Right move the piece, Up turns it, Down hurries it, and S"
  "pace drops it where the shadow is. A full row goes, and several at"
  " once are worth more. Every ten rows it gets quicker. P pauses, N "
  "begins again.",
  13136, {
    0x96, 0x1d, 0x3f, 0x74, 0x19, 0x6e, 0x6f, 0xa8,
    0x9f, 0x93, 0x53, 0xf6, 0xf7, 0xa0, 0x1f, 0xc8,
    0xdc, 0x4b, 0xc0, 0x09, 0x9e, 0x15, 0x37, 0xfe,
    0x87, 0x39, 0xa8, 0xe0, 0xf3, 0x7d, 0xc2, 0x0c,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#4aa8f0\"/><stop offset=\"1\" sto"
  "p-color=\"#1f4fc0\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g fill=\"#fff\"><rect x=\"24\" y=\"58\" width=\"16\" he"
  "ight=\"16\" rx=\"4\"/><rect x=\"42\" y=\"58\" width=\"16\" height=\"16\" rx=\"4"
  "\"/><rect x=\"60\" y=\"58\" width=\"16\" height=\"16\" rx=\"4\"/><rect x=\"24\""
  " y=\"40\" width=\"16\" height=\"16\" rx=\"4\"/></g><g fill=\"#ffd34d\"><rect"
  " x=\"51\" y=\"22\" width=\"16\" height=\"16\" rx=\"4\"/></g></g><rect x=\".6\""
  " y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" str"
  "oke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "colors", "1.0", "Colors",
  "apps",
  "Can two colors be read together?",
  "Pick a color for the words and one for what is behind them. Colors"
  " shows them on a small page, works out the contrast the way the we"
  "b's accessibility rules do, and says which of them it passes. Fix "
  "changes the words just enough to pass. Type six digits to set a co"
  "lor, Tab for the other one. What you keep is in Apps/Colors.",
  13308, {
    0xb4, 0x0d, 0x6a, 0x4f, 0xc3, 0x3b, 0x01, 0x65,
    0x15, 0xb3, 0xe7, 0xa6, 0x60, 0x4f, 0xb7, 0x1f,
    0xd0, 0xb8, 0x5a, 0xdd, 0x14, 0x42, 0xa6, 0x8c,
    0x11, 0xe7, 0xc6, 0xfc, 0xe8, 0x07, 0x7d, 0x05,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#f06a9a\"/><stop offset=\"1\" sto"
  "p-color=\"#8a3ff0\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><circle cx=\"41\" cy=\"44\" r=\"21\" fill=\"#fff\" fill-"
  "opacity=\".92\"/><circle cx=\"60\" cy=\"58\" r=\"21\" fill=\"#ffd34d\" fill-"
  "opacity=\".88\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.8"
  "00\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" str"
  "oke-width=\"1.200\"/></svg>"
},
{ "doom", "1.0", "Doom",
  "games",
  "The first episode of the 1993 classic",
  "Knee-Deep in the Dead, nine levels, with sound and music. Arrow ke"
  "ys or W A S D to walk, F or Ctrl or the mouse button to shoot, Spa"
  "ce or E to open doors, Shift to run, 1 to 7 for weapons, Tab for t"
  "he map and Esc for the menu, where you can save. By id Software; t"
  "he engine is free software and the episode is the shareware they g"
  "ave away.",
  1930104, {
    0xe3, 0x83, 0x05, 0x09, 0x3e, 0xde, 0x87, 0x65,
    0x33, 0x8d, 0xbd, 0x05, 0x1d, 0x66, 0xc1, 0x2c,
    0xc2, 0x9b, 0x3d, 0x94, 0x53, 0x50, 0xf5, 0x45,
    0x3e, 0xf1, 0x25, 0xdc, 0x24, 0x76, 0x3d, 0xfc,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#d8453d\"/><stop offset=\"1\" sto"
  "p-color=\"#6d1414\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M50 20C69 20 79 32 79 47C79 56 75 62 68"
  " 65V73a5 5 0 0 1-5 5H37a5 5 0 0 1-5-5V65C25 62 21 56 21 47C21 32 3"
  "1 20 50 20z\" fill=\"#fff\" /><circle cx=\"38\" cy=\"48\" r=\"7.5\" fill=\"#"
  "8a1d1b\" /><circle cx=\"62\" cy=\"48\" r=\"7.5\" fill=\"#8a1d1b\" /><path d"
  "=\"M50 55l5 9H45z\" fill=\"#8a1d1b\" /><path d=\"M43 71V77M50 71V77M57 "
  "71V77\" fill=\"none\" stroke=\"#8a1d1b\" stroke-width=\"2.5\" stroke-line"
  "cap=\"round\" stroke-linejoin=\"round\"/></g><rect x=\".6\" y=\".6\" width"
  "=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" st"
  "roke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "focus", "1.0", "Focus",
  "apps",
  "Work a while, then rest a while",
  "Twenty five minutes of work, then five of rest, and a longer rest "
  "after every fourth. Plus and minus change how long each is, and it"
  " remembers. It beeps and says so when the time is up, and counts w"
  "hat you have done today.",
  13056, {
    0x50, 0x53, 0x92, 0xf8, 0xc1, 0xa9, 0x7f, 0xab,
    0x80, 0x32, 0x19, 0x0c, 0x20, 0x99, 0xf7, 0xfe,
    0x6b, 0xb5, 0xe3, 0x50, 0x43, 0x92, 0xf4, 0x14,
    0xa2, 0xd9, 0x5b, 0x86, 0x2a, 0xaf, 0xed, 0x02,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#3cc9a5\"/><stop offset=\"1\" sto"
  "p-color=\"#0f7a6a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><circle cx=\"50\" cy=\"54\" r=\"26\" fill=\"none\" strok"
  "e=\"#fff\" stroke-width=\"7\"/><path d=\"M50 54V39M43 19H57\" stroke=\"#f"
  "ff\" stroke-width=\"7\" stroke-linecap=\"round\" fill=\"none\"/><path d=\""
  "M50 54L60 60\" stroke=\"#ffd34d\" stroke-width=\"6\" stroke-linecap=\"ro"
  "und\" fill=\"none\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"9"
  "8.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" "
  "stroke-width=\"1.200\"/></svg>"
},
{ "life", "2.0", "Life",
  "games",
  "Cells that live, die and move",
  "Conway's Game of Life. Every cell looks at its eight neighbours: w"
  "ith two or three it lives on, with three an empty place comes aliv"
  "e, and otherwise it is empty. Draw with the mouse, then press Run."
  " Space runs and pauses, S goes one step, R scatters cells at rando"
  "m and C clears the board.",
  8720, {
    0x17, 0xbe, 0x92, 0xb1, 0xc1, 0x84, 0xe9, 0x11,
    0x91, 0xe7, 0xf2, 0xe3, 0xf7, 0x2c, 0xf8, 0xc0,
    0xf5, 0x18, 0x70, 0x52, 0x79, 0xea, 0x9b, 0x51,
    0xf2, 0xf7, 0x7e, 0xaf, 0x3c, 0x43, 0xd1, 0xdd,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#4b5a78\"/><stop offset=\"1\" sto"
  "p-color=\"#141a2a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g fill=\"#7fe3a1\"><rect x=\"42\" y=\"22\" width=\"16\""
  " height=\"16\" rx=\"4.500\"/><rect x=\"62\" y=\"42\" width=\"16\" height=\"16"
  "\" rx=\"4.500\"/><rect x=\"22\" y=\"62\" width=\"16\" height=\"16\" rx=\"4.500"
  "\"/><rect x=\"42\" y=\"62\" width=\"16\" height=\"16\" rx=\"4.500\"/><rect x="
  "\"62\" y=\"62\" width=\"16\" height=\"16\" rx=\"4.500\"/></g><g fill=\"#fff\" "
  "fill-opacity=\".1\"><rect x=\"22\" y=\"22\" width=\"16\" height=\"16\" rx=\"4"
  ".500\"/><rect x=\"62\" y=\"22\" width=\"16\" height=\"16\" rx=\"4.500\"/><rec"
  "t x=\"22\" y=\"42\" width=\"16\" height=\"16\" rx=\"4.500\"/><rect x=\"42\" y="
  "\"42\" width=\"16\" height=\"16\" rx=\"4.500\"/></g></g><rect x=\".6\" y=\".6"
  "\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#"
  "fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "merge", "1.0", "Merge",
  "games",
  "Slide the tiles until one says 2048",
  "The arrow keys, or a flick with the mouse, slide every tile as far"
  " as it goes. Two that are the same become one of twice as much. Af"
  "ter each move there is one tile more, so make room. The game is ke"
  "pt, and goes on where you left it.",
  12912, {
    0x5b, 0x09, 0x5f, 0x81, 0x09, 0x10, 0x1c, 0xb7,
    0x64, 0xe2, 0xab, 0x71, 0x5f, 0x45, 0x57, 0x87,
    0x3a, 0x01, 0xb0, 0xae, 0xbd, 0xd5, 0xd4, 0xb9,
    0x38, 0x14, 0x8d, 0xb8, 0x4e, 0x2d, 0x3c, 0xd6,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#f7b35c\"/><stop offset=\"1\" sto"
  "p-color=\"#d9621e\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><rect x=\"21\" y=\"35\" width=\"30\" height=\"30\" rx=\"8"
  "\" fill=\"#fff\" fill-opacity=\".55\"/><rect x=\"45\" y=\"29\" width=\"42\" h"
  "eight=\"42\" rx=\"11\" fill=\"#fff\"/><path d=\"M57 50H75M68 42L76 50L68 "
  "58\" stroke=\"#d9621e\" stroke-width=\"5\" stroke-linecap=\"round\" strok"
  "e-linejoin=\"round\" fill=\"none\"/></g><rect x=\".6\" y=\".6\" width=\"98."
  "800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-"
  "opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "mines", "1.0", "Mines",
  "games",
  "Find them all, step on none",
  "A number says how many mines are in the eight squares around it. W"
  "ork out where they are, and step on everything else. The first ste"
  "p is always safe. Press Flag, or F, to mark where one must be; ste"
  "pping on a number with all of its flags opens the rest around it. "
  "Your best times are kept.",
  13304, {
    0x7b, 0xae, 0x74, 0x54, 0x05, 0x6a, 0x33, 0x5a,
    0x47, 0x23, 0x84, 0xb5, 0x81, 0xf7, 0x7f, 0xd8,
    0x33, 0x2b, 0xf4, 0xc8, 0x44, 0x64, 0x12, 0x5a,
    0x4d, 0xd8, 0x5c, 0x23, 0xd8, 0x25, 0x21, 0x95,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#5b6b84\"/><stop offset=\"1\" sto"
  "p-color=\"#232b3a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M50 20V80M20 50H80M29 29L71 71M71 29L29"
  " 71\" stroke=\"#fff\" stroke-width=\"6\" stroke-linecap=\"round\" fill=\"n"
  "one\"/><circle cx=\"50\" cy=\"50\" r=\"19\" fill=\"#fff\"/><circle cx=\"43\" "
  "cy=\"43\" r=\"5\" fill=\"#f0553a\"/></g><rect x=\".6\" y=\".6\" width=\"98.80"
  "0\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-op"
  "acity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "units", "1.0", "Units",
  "apps",
  "Inches to pixels, and the like",
  "Type a number and see it in every unit at once. Click a unit, or p"
  "ress Up and Down, to say which one it is in, and Tab for the next "
  "kind: length, weight, data, type and heat. Type is what the web us"
  "es: 96 pixels to the inch, and 16 to the rem.",
  13036, {
    0x55, 0x7a, 0x95, 0x6c, 0x11, 0xfe, 0x85, 0xa6,
    0x3c, 0x44, 0xfc, 0x36, 0xc1, 0x42, 0x69, 0x42,
    0x69, 0xad, 0x93, 0x96, 0xec, 0x5e, 0xb7, 0x5e,
    0x01, 0x8e, 0x22, 0x2d, 0x71, 0xc4, 0x3b, 0xcd,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#8d7bf5\"/><stop offset=\"1\" sto"
  "p-color=\"#4a35b8\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M24 40H74M64 28L76 40L64 52M76 63H26M36"
  " 51L24 63L36 75\" stroke=\"#fff\" stroke-width=\"7\" stroke-linecap=\"ro"
  "und\" stroke-linejoin=\"round\" fill=\"none\"/></g><rect x=\".6\" y=\".6\" "
  "width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#ff"
  "f\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
};
const int store_count = sizeof(store_apps) / sizeof(store_apps[0]);
