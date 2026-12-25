/* Made by tools/mkpkg.py from apps/: every application that Orvix will
 * run, and what its file has to be. */
#include "store.h"

const char store_place[] =
	"https://raw.githubusercontent.com/KingBennet800/orvix-os/updates/apps/";

const char *const store_shelf[] = {
	"Arcade",
	"Puzzles",
	"Cards and board",
	"Toys",
	"Create",
	"Music",
	"Design",
	"Work",
	"Learn",
	"Every day",
};
const int store_shelves = 10;

const struct store_app store_apps[] = {
{ "ant", "1.0", "Ant",
  "apps",
  "It turns left, it turns right, it builds",
  "Langton's ant. On white it turns right, on color left, and it chan"
  "ges the square it leaves. For ten thousand steps it makes a mess, "
  "and then, all at once, it builds a road. Click to put more ants in"
  "; the letters choose what they do with more colors.",
  3, 5064, {
    0x64, 0xed, 0x06, 0x4a, 0x51, 0xfc, 0x15, 0xd1,
    0x8c, 0xe2, 0xae, 0x41, 0x7c, 0xab, 0x6e, 0x57,
    0x7b, 0x99, 0x54, 0x5c, 0x6e, 0x6a, 0xec, 0xc7,
    0x88, 0x4b, 0xf5, 0x67, 0x93, 0x3c, 0x23, 0x98,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#d8602a\"/><stop offset=\"1\" sto"
  "p-color=\"#5a1f14\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g stroke=\"#2a0d08\" stroke-width=\"4\" stroke-line"
  "cap=\"round\"><path d=\"M44 40L30 30M56 40L70 30M42 52H26M58 52H74M44"
  " 64L30 74M56 64L70 74\"/></g><g fill=\"#ffe0c0\"><circle cx=\"50\" cy=\""
  "32\" r=\"8\"/><circle cx=\"50\" cy=\"48\" r=\"7\"/><ellipse cx=\"50\" cy=\"66\""
  " rx=\"10\" ry=\"13\"/></g></g><rect x=\".6\" y=\".6\" width=\"98.800\" heigh"
  "t=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\"."
  "22\" stroke-width=\"1.200\"/></svg>"
},
{ "bases", "1.0", "Bases",
  "apps",
  "Binary, hex, decimal, and what bits are",
  "One number in every way a computer writes it: decimal, hex, binary"
  ", octal, with a sign, as a letter, as a color, and as a Roman nume"
  "ral. Click the bits to flip them, type into any of the lines, and "
  "shift, turn and negate it with a key.",
  7, 4637, {
    0xd3, 0xb4, 0x9c, 0x8f, 0xe4, 0x98, 0xcb, 0xaa,
    0x4e, 0x61, 0x9e, 0xfa, 0xba, 0xc9, 0xbd, 0xc0,
    0x6c, 0xac, 0x34, 0xb8, 0x0c, 0xf8, 0x90, 0x0d,
    0x36, 0xc8, 0xde, 0x64, 0x55, 0xcd, 0xf9, 0x9f,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#1f8a8a\"/><stop offset=\"1\" sto"
  "p-color=\"#0c2f3f\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g fill=\"#fff\" ><path d=\"M24 30H32V48H24ZM40 30H"
  "46V48H40Z\" fill=\"none\" stroke=\"#fff\" stroke-width=\"5\"/><path d=\"M5"
  "6 30V48M70 30V48\" stroke=\"#fff\" stroke-width=\"5\" stroke-linecap=\"r"
  "ound\"/><path d=\"M26 58V74\" stroke=\"#ffd34d\" stroke-width=\"5\" strok"
  "e-linecap=\"round\"/><rect x=\"38\" y=\"58\" width=\"9\" height=\"16\" rx=\"2"
  "\" fill=\"none\" stroke=\"#ffd34d\" stroke-width=\"5\"/><path d=\"M58 58V7"
  "4M70 58V74\" stroke=\"#ffd34d\" stroke-width=\"5\" stroke-linecap=\"roun"
  "d\"/></g></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx="
  "\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-wid"
  "th=\"1.200\"/></svg>"
},
{ "blocks", "1.0", "Blocks",
  "games",
  "Falling pieces, and rows to clear",
  "Left and Right move the piece, Up turns it, Down hurries it, and S"
  "pace drops it where the shadow is. A full row goes, and several at"
  " once are worth more. Every ten rows it gets quicker. P pauses, N "
  "begins again.",
  0, 13136, {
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
{ "board", "1.0", "Board",
  "apps",
  "To do, doing, done",
  "Three columns, and cards that go from one to the next. Type and pr"
  "ess Enter to add a card, drag it to where it belongs, click its do"
  "t to give it another color, and drop it on Bin to be rid of it. Ev"
  "erything stays where you left it.",
  7, 6604, {
    0x32, 0x36, 0x4d, 0x4f, 0x2d, 0x33, 0x48, 0x03,
    0xb3, 0xdb, 0x78, 0xff, 0x00, 0x44, 0x05, 0x49,
    0x5e, 0x8f, 0xf0, 0x97, 0x18, 0x46, 0x5a, 0x46,
    0x67, 0xf3, 0xe8, 0x45, 0xf8, 0x02, 0xef, 0x2d,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#4a7af0\"/><stop offset=\"1\" sto"
  "p-color=\"#23348a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><rect x=\"18\" y=\"24\" width=\"19\" height=\"52\" rx=\"5"
  "\" fill=\"#fff\" fill-opacity=\".9\"/><rect x=\"41\" y=\"24\" width=\"19\" he"
  "ight=\"36\" rx=\"5\" fill=\"#fff\" fill-opacity=\".9\"/><rect x=\"64\" y=\"24"
  "\" width=\"19\" height=\"22\" rx=\"5\" fill=\"#fff\" fill-opacity=\".9\"/><g "
  "fill=\"#4a7af0\"><rect x=\"22\" y=\"29\" width=\"11\" height=\"8\" rx=\"2\"/><"
  "rect x=\"22\" y=\"41\" width=\"11\" height=\"8\" rx=\"2\"/><rect x=\"45\" y=\"2"
  "9\" width=\"11\" height=\"8\" rx=\"2\"/></g><rect x=\"68\" y=\"29\" width=\"11"
  "\" height=\"8\" rx=\"2\" fill=\"#3fc56b\"/></g><rect x=\".6\" y=\".6\" width="
  "\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" str"
  "oke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "bounce", "1.0", "Bounce",
  "games",
  "Up, up, from one step to the next",
  "It jumps by itself, and you only steer, with Left and Right or by "
  "moving the mouse with the button down. Blue steps move, brown ones"
  " break after one jump, and a yellow one throws you far up. Out at "
  "one side is in at the other. How high?",
  0, 5181, {
    0x4f, 0xd2, 0x00, 0xab, 0xc5, 0xd5, 0x3b, 0x3a,
    0xb5, 0x41, 0x89, 0xf4, 0xa5, 0x0b, 0xa4, 0x0a,
    0xf2, 0xc0, 0x0f, 0x15, 0x72, 0x94, 0x63, 0xc9,
    0xb8, 0xf3, 0x97, 0xbd, 0x71, 0xb4, 0x21, 0xbd,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#7dd069\"/><stop offset=\"1\" sto"
  "p-color=\"#2a8f7a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><circle cx=\"50\" cy=\"40\" r=\"16\" fill=\"#ffd34d\"/><"
  "circle cx=\"44\" cy=\"37\" r=\"3\" fill=\"#222\"/><circle cx=\"56\" cy=\"37\" "
  "r=\"3\" fill=\"#222\"/><path d=\"M44 45Q50 50 56 45\" stroke=\"#222\" stro"
  "ke-width=\"3\" fill=\"none\" stroke-linecap=\"round\"/><rect x=\"28\" y=\"6"
  "6\" width=\"44\" height=\"9\" rx=\"4.500\" fill=\"#fff\" /><path d=\"M50 60V"
  "56\" stroke=\"#fff\" stroke-width=\"7\" stroke-linecap=\"round\" stroke-l"
  "inejoin=\"round\" fill=\"none\"/></g><rect x=\".6\" y=\".6\" width=\"98.800"
  "\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opa"
  "city=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "boxes", "1.0", "Boxes",
  "games",
  "Dots, lines, and whose box it is",
  "Take turns to draw a line between two dots. Whoever closes a box h"
  "as it, and draws again. The trick is never to draw the third side."
  " S changes the size of the board, and N begins again.",
  2, 5263, {
    0xc0, 0x47, 0x5e, 0xff, 0xdc, 0x58, 0x5b, 0xe8,
    0xe0, 0x1c, 0x10, 0xea, 0x12, 0x37, 0xdf, 0x11,
    0xa1, 0x02, 0x01, 0x86, 0x58, 0x41, 0xd3, 0xdd,
    0x50, 0xc7, 0x19, 0xa4, 0x7b, 0x13, 0x03, 0xec,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#7a5cf0\"/><stop offset=\"1\" sto"
  "p-color=\"#3c2499\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M30 30H70V70\" stroke=\"#fff\" stroke-widt"
  "h=\"7\" stroke-linecap=\"round\" stroke-linejoin=\"round\" fill=\"none\" /"
  "><path d=\"M30 30V70H70\" stroke=\"#fff\" stroke-width=\"7\" stroke-line"
  "cap=\"round\" stroke-linejoin=\"round\" fill=\"none\" stroke-opacity=\".3"
  "5\"/><g fill=\"#fff\" ><circle cx=\"30\" cy=\"30\" r=\"8\"/><circle cx=\"70\""
  " cy=\"30\" r=\"8\"/><circle cx=\"30\" cy=\"70\" r=\"8\"/><circle cx=\"70\" cy="
  "\"70\" r=\"8\"/></g></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98."
  "800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" st"
  "roke-width=\"1.200\"/></svg>"
},
{ "breathe", "1.0", "Breathe",
  "apps",
  "In, hold, out. A minute for yourself",
  "A circle that grows and shrinks. Breathe in while it grows, hold, "
  "and breathe out while it shrinks. Three rhythms: even, square, and"
  " four, seven, eight to fall asleep. It counts your minutes, and pl"
  "ays a soft tone if you want to close your eyes.",
  9, 5948, {
    0x8f, 0xc7, 0xfc, 0xe7, 0x49, 0xb2, 0xbd, 0xd6,
    0x07, 0x42, 0x70, 0xe7, 0xd2, 0xe5, 0xff, 0x6e,
    0xcd, 0x25, 0xd8, 0x04, 0x78, 0x05, 0xcb, 0x70,
    0x42, 0xa3, 0x0e, 0x74, 0x37, 0xa2, 0x4d, 0x53,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#6ad0c0\"/><stop offset=\"1\" sto"
  "p-color=\"#2a6aa0\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><circle cx=\"50\" cy=\"50\" r=\"31\" fill=\"#fff\" fill-"
  "opacity=\".25\"/><circle cx=\"50\" cy=\"50\" r=\"22\" fill=\"#fff\" fill-opa"
  "city=\".45\"/><circle cx=\"50\" cy=\"50\" r=\"13\" fill=\"#fff\" /></g><rect"
  " x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"no"
  "ne\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg"
  ">"
},
{ "bricks", "1.0", "Bricks",
  "games",
  "A bat, a ball, and a wall to take down",
  "Keep the ball up with the bat and take the wall down brick by bric"
  "k. Move with the arrow keys or the mouse button held down; where t"
  "he ball meets the bat decides where it goes. Some bricks drop some"
  "thing: wider, slower, or two more balls. Space lets it go.",
  0, 7032, {
    0xf0, 0x96, 0x1c, 0x91, 0xbf, 0xe9, 0x15, 0x73,
    0xb1, 0xfc, 0x35, 0x2f, 0xd0, 0x83, 0x19, 0xc7,
    0x78, 0x2f, 0x41, 0xbf, 0x3e, 0x49, 0x00, 0xe7,
    0xe8, 0x6e, 0x5b, 0x51, 0x75, 0x5d, 0x50, 0x77,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#ff8a3d\"/><stop offset=\"1\" sto"
  "p-color=\"#c22f4a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g><rect x=\"20\" y=\"24\" width=\"18\" height=\"9\" rx="
  "\"3\" fill=\"#fff\" /><rect x=\"41\" y=\"24\" width=\"18\" height=\"9\" rx=\"3\""
  " fill=\"#ffd34d\"/><rect x=\"62\" y=\"24\" width=\"18\" height=\"9\" rx=\"3\" "
  "fill=\"#fff\" /><rect x=\"20\" y=\"37\" width=\"18\" height=\"9\" rx=\"3\" fil"
  "l=\"#ffd34d\"/><rect x=\"62\" y=\"37\" width=\"18\" height=\"9\" rx=\"3\" fill"
  "=\"#fff\" /><circle cx=\"54\" cy=\"56\" r=\"6\" fill=\"#fff\" /><rect x=\"34\""
  " y=\"70\" width=\"32\" height=\"8\" rx=\"4\" fill=\"#fff\" /></g></g><rect x"
  "=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none"
  "\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "bubbles", "1.0", "Bubbles",
  "games",
  "Aim, shoot, and let three of a kind meet",
  "Point with the mouse and click, or turn with Left and Right and pr"
  "ess Space. Three or more of one color burst, and whatever hung on "
  "them falls and counts double. Walls bounce. After every few shots "
  "the ceiling comes down a row.",
  0, 7425, {
    0x4a, 0x2f, 0xfc, 0x26, 0xa4, 0x12, 0xe2, 0x41,
    0xaa, 0x36, 0x63, 0xf6, 0xed, 0x0e, 0x31, 0x34,
    0xfc, 0x53, 0xcc, 0x39, 0x75, 0x45, 0x52, 0x1c,
    0x5b, 0x34, 0xf3, 0x70, 0xb2, 0x5f, 0xc5, 0x27,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#4a7df0\"/><stop offset=\"1\" sto"
  "p-color=\"#6a2fc0\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><circle cx=\"34\" cy=\"30\" r=\"13\" fill=\"#ff7a9a\"/><"
  "circle cx=\"62\" cy=\"30\" r=\"13\" fill=\"#ffd34d\"/><circle cx=\"48\" cy=\""
  "53\" r=\"13\" fill=\"#ff7a9a\"/><circle cx=\"50\" cy=\"80\" r=\"10\" fill=\"#f"
  "ff\" /><path d=\"M50 66V70\" stroke=\"#fff\" stroke-width=\"7\" stroke-li"
  "necap=\"round\" stroke-linejoin=\"round\" fill=\"none\"/></g><rect x=\".6"
  "\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" st"
  "roke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "cannons", "1.0", "Cannons",
  "games",
  "Two cannons, a hill, and some wind",
  "You and Orvix take turns over the hills. Left and Right turn the b"
  "arrel, Up and Down set how hard, Space fires; or drag from the can"
  "non. The wind is another one for each shot. Hitting the ground dig"
  "s a hole in it. T is for a second player.",
  0, 7630, {
    0x91, 0x87, 0x1c, 0xd0, 0x6b, 0x03, 0x04, 0xa7,
    0xb3, 0x18, 0x66, 0x65, 0xca, 0xce, 0x23, 0x3a,
    0xcd, 0x1a, 0x01, 0x37, 0xf3, 0x63, 0x62, 0xee,
    0x58, 0x8c, 0x1e, 0xbc, 0xf4, 0x82, 0x4e, 0xa8,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#7a8a3a\"/><stop offset=\"1\" sto"
  "p-color=\"#2f3f1a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M14 78Q34 40 50 56T86 74V84H14Z\" fill=\""
  "#fff\" fill-opacity=\".5\"/><circle cx=\"34\" cy=\"58\" r=\"10\" fill=\"#fff"
  "\" /><path d=\"M36 54L56 34\" stroke=\"#fff\" stroke-width=\"7\" stroke-l"
  "inecap=\"round\" stroke-linejoin=\"round\" fill=\"none\"/><circle cx=\"72"
  "\" cy=\"28\" r=\"6\" fill=\"#ffd34d\"/><path d=\"M62 30Q66 27 68 28\" strok"
  "e=\"#ffd34d\" stroke-width=\"3\"/></g><rect x=\".6\" y=\".6\" width=\"98.80"
  "0\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-op"
  "acity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "capitals", "1.0", "Capitals",
  "games",
  "Which city runs which country?",
  "A hundred and twenty countries. Pick the capital out of four, or t"
  "he country that goes with a capital. The ones you get wrong come a"
  "gain. Choose a part of the world, or all of it.",
  8, 6551, {
    0x71, 0x97, 0xb9, 0x01, 0xde, 0xf8, 0xfe, 0x41,
    0xb4, 0x50, 0x52, 0xaa, 0xd2, 0x4b, 0x27, 0xe0,
    0x79, 0x86, 0x8e, 0x14, 0xfa, 0xd4, 0x6a, 0x4b,
    0x75, 0x1e, 0x6e, 0xd1, 0x65, 0xd7, 0x03, 0x6c,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#2f8ad0\"/><stop offset=\"1\" sto"
  "p-color=\"#1a3f7a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><circle cx=\"50\" cy=\"50\" r=\"30\" stroke=\"#fff\" str"
  "oke-width=\"7\" stroke-linecap=\"round\" stroke-linejoin=\"round\" fill="
  "\"none\"/><path d=\"M20 50H80M50 20C38 32 38 68 50 80M50 20C62 32 62 "
  "68 50 80\" stroke=\"#fff\" stroke-width=\"7\" stroke-linecap=\"round\" st"
  "roke-linejoin=\"round\" fill=\"none\"/><path d=\"M64 26A12 12 0 0 1 76 "
  "38C76 46 64 58 64 58S52 46 52 38A12 12 0 0 1 64 26Z\" fill=\"#ffd34d"
  "\"/><circle cx=\"64\" cy=\"38\" r=\"4\" fill=\"#1a3f7a\"/></g><rect x=\".6\" "
  "y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stro"
  "ke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "cave", "1.0", "Cave",
  "games",
  "Hold to rise, let go to fall",
  "A small craft in a long cave. Hold Space or the mouse button to ri"
  "se, let go to sink. The cave gets narrower as you go, and there ar"
  "e crystals to pick up on the way. Nothing in there is soft.",
  0, 5580, {
    0xd0, 0xae, 0xe7, 0x68, 0xef, 0x2f, 0x4d, 0xbe,
    0x66, 0xfe, 0x0c, 0x4e, 0xcb, 0x6e, 0x87, 0xa2,
    0xf6, 0xbf, 0xe9, 0x7b, 0x94, 0xfb, 0x5d, 0x22,
    0xfe, 0xa7, 0xab, 0x62, 0xbe, 0x43, 0xa5, 0x32,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#6a4a9a\"/><stop offset=\"1\" sto"
  "p-color=\"#1f1236\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M14 22L30 38L48 24L66 40L86 22V14H14Z\" "
  "fill=\"#fff\" fill-opacity=\".45\"/><path d=\"M14 80L32 64L52 78L70 62L"
  "86 78V86H14Z\" fill=\"#fff\" fill-opacity=\".45\"/><path d=\"M28 52H52\" "
  "stroke=\"#ffb02e\" stroke-width=\"6\" stroke-linecap=\"round\"/><path d="
  "\"M50 42L74 52L50 62Z\" fill=\"#ffd34d\"/></g><rect x=\".6\" y=\".6\" widt"
  "h=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" s"
  "troke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "chase", "1.0", "Chase",
  "games",
  "Eat the dots, mind the four",
  "Eat all the dots in the maze while four of them come after you, ea"
  "ch in a way of its own: one follows, one goes where you will be, o"
  "ne likes the corners and one just wanders. A large dot turns that "
  "around for some seconds. Arrow keys.",
  0, 7690, {
    0x94, 0x4f, 0xaa, 0x39, 0xc0, 0xee, 0x6f, 0x55,
    0xc9, 0x91, 0x58, 0xe9, 0x1e, 0x54, 0x90, 0x18,
    0x22, 0x21, 0xd4, 0x90, 0xec, 0x48, 0x0b, 0x09,
    0x84, 0xcb, 0x82, 0xa2, 0x8e, 0xcf, 0x48, 0xea,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#2a3fd0\"/><stop offset=\"1\" sto"
  "p-color=\"#0d0d3a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M66 34A22 22 0 1 0 66 66L48 50Z\" fill=\""
  "#ffd34d\"/><circle cx=\"68\" cy=\"50\" r=\"5\" fill=\"#fff\" /><circle cx=\""
  "84\" cy=\"50\" r=\"5\" fill=\"#fff\" /></g><rect x=\".6\" y=\".6\" width=\"98."
  "800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-"
  "opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "checkers", "1.0", "Checkers",
  "games",
  "Jump over them all",
  "You are red and move up. Click a piece and then where it goes. If "
  "you can jump you have to, and go on jumping with the same piece fo"
  "r as long as you can. A piece that gets across is crowned and goes"
  " both ways. N begins again.",
  2, 5697, {
    0x89, 0x9b, 0x19, 0xca, 0x08, 0x6b, 0x6b, 0xf3,
    0xc6, 0xc6, 0xe0, 0xfa, 0xfc, 0x07, 0x72, 0x80,
    0xc5, 0xdd, 0x5b, 0x0a, 0x46, 0x0b, 0x6f, 0xdc,
    0x1f, 0x42, 0x0b, 0xa3, 0x3f, 0x24, 0xa0, 0x04,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#c4574b\"/><stop offset=\"1\" sto"
  "p-color=\"#6e2320\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><circle cx=\"42\" cy=\"56\" r=\"20\" fill=\"#fff\" /><ci"
  "rcle cx=\"62\" cy=\"42\" r=\"20\" fill=\"#2a1a1a\"/><circle cx=\"62\" cy=\"42"
  "\" r=\"12\" stroke=\"#fff\" stroke-opacity=\".5\" stroke-width=\"3\" fill=\""
  "none\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\""
  "28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-widt"
  "h=\"1.200\"/></svg>"
},
{ "chess", "1.0", "Chess",
  "games",
  "Against Orvix, at three strengths",
  "You have the white pieces. Click a piece to see where it can go, a"
  "nd then the square. Castle by moving the king two squares; a pawn "
  "that gets across becomes a queen. U takes your last move back, L c"
  "hanges how hard Orvix thinks, and N begins again.",
  2, 8768, {
    0x44, 0xac, 0xd0, 0xbd, 0x5c, 0xa5, 0x0d, 0xba,
    0xc8, 0x41, 0x8d, 0x60, 0xce, 0x5e, 0x6d, 0x77,
    0xbf, 0x82, 0x0d, 0xf7, 0xfb, 0x70, 0xff, 0xed,
    0xa6, 0x2e, 0x75, 0x22, 0xaf, 0x32, 0x8a, 0x10,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#6d7a8c\"/><stop offset=\"1\" sto"
  "p-color=\"#2b3442\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M38 76H70L66 66C70 48 66 30 48 25L46 19"
  "L39 27C31 33 26 44 27 50L34 54L45 48C46 56 38 60 41 67Z\" fill=\"#ff"
  "f\" /></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28"
  ".400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width="
  "\"1.200\"/></svg>"
},
{ "chords", "1.0", "Chords",
  "apps",
  "Which notes go together, and how it sounds",
  "Pick a root and a kind of chord, and see it on the piano and on th"
  "e guitar, and hear it. Below are the chords that belong to the sam"
  "e key: click some, one after the other, and you have a song. Space"
  " plays it again, S as a broken chord.",
  5, 6145, {
    0xda, 0x24, 0x7b, 0x4b, 0x4d, 0x07, 0x7d, 0x66,
    0x2c, 0x51, 0xaa, 0x0d, 0xab, 0xde, 0x6d, 0xba,
    0x46, 0xca, 0xd8, 0x98, 0xf5, 0x64, 0xd1, 0xee,
    0xcf, 0x67, 0x9e, 0xae, 0xf1, 0xa8, 0x88, 0xb4,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#e8a02e\"/><stop offset=\"1\" sto"
  "p-color=\"#a83f1f\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M34 26H66M34 26V76M42 26V76M50 26V76M58"
  " 26V76M66 26V76M34 42H66M34 58H66\" stroke=\"#fff\" stroke-width=\"7\" "
  "stroke-linecap=\"round\" stroke-linejoin=\"round\" fill=\"none\"/><circl"
  "e cx=\"42\" cy=\"50\" r=\"6\" fill=\"#2a1408\"/><circle cx=\"58\" cy=\"34\" r="
  "\"6\" fill=\"#2a1408\"/><circle cx=\"50\" cy=\"66\" r=\"6\" fill=\"#2a1408\"/>"
  "</g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\""
  " fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.20"
  "0\"/></svg>"
},
{ "cipher", "1.0", "Cipher",
  "apps",
  "Secret writing, and how it is broken",
  "Four old ciphers: Caesar, who moved the alphabet; the mirror; a ke"
  "yword, which was not broken for three hundred years; and the fence"
  ". Type a message and see it change. Break tries a Caesar message b"
  "y how often each letter comes, as people did in the ninth century.",
  8, 5021, {
    0xfb, 0x09, 0x3c, 0x73, 0x92, 0xff, 0x12, 0xd1,
    0x05, 0xce, 0xd3, 0x02, 0x05, 0x8e, 0xaf, 0x73,
    0x90, 0xc6, 0x6d, 0xb2, 0x91, 0x9c, 0x33, 0x9c,
    0x23, 0x12, 0x25, 0xdb, 0x14, 0xab, 0x90, 0x0e,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#5a3a2a\"/><stop offset=\"1\" sto"
  "p-color=\"#20140f\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><circle cx=\"50\" cy=\"50\" r=\"31\" stroke=\"#fff\" str"
  "oke-width=\"7\" stroke-linecap=\"round\" stroke-linejoin=\"round\" fill="
  "\"none\"/><circle cx=\"50\" cy=\"50\" r=\"17\" fill=\"#ffd34d\"/><g fill=\"#f"
  "ff\" ><circle cx=\"50\" cy=\"19\" r=\"4\"/><circle cx=\"77\" cy=\"35\" r=\"4\"/"
  "><circle cx=\"77\" cy=\"65\" r=\"4\"/><circle cx=\"50\" cy=\"81\" r=\"4\"/><ci"
  "rcle cx=\"23\" cy=\"65\" r=\"4\"/><circle cx=\"23\" cy=\"35\" r=\"4\"/></g><pa"
  "th d=\"M50 58V44M44 49L50 43L56 49\" stroke=\"#5a3a2a\" stroke-width=\""
  "4\" fill=\"none\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98."
  "800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" st"
  "roke-width=\"1.200\"/></svg>"
},
{ "clusters", "1.0", "Clusters",
  "games",
  "Pop groups, the larger the better",
  "Click a group of two or more of one color and it goes; what was ab"
  "ove falls, and empty columns close up. A group of ten is worth far"
  " more than five pairs, so save them up. Clearing the board earns 5"
  "00. U takes one back.",
  1, 4850, {
    0x05, 0xd0, 0xb1, 0xe0, 0xc3, 0xb5, 0x68, 0x0f,
    0xca, 0xc3, 0x21, 0xe9, 0xee, 0xa1, 0x2b, 0xdb,
    0xd5, 0x57, 0x7a, 0x58, 0x03, 0x99, 0x8c, 0xd1,
    0x4b, 0x2b, 0x19, 0x5c, 0x98, 0x8d, 0x6e, 0x54,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#f0608a\"/><stop offset=\"1\" sto"
  "p-color=\"#8a1f78\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g><circle cx=\"36\" cy=\"64\" r=\"13\" fill=\"#fff\" />"
  "<circle cx=\"62\" cy=\"64\" r=\"13\" fill=\"#fff\" /><circle cx=\"49\" cy=\"4"
  "2\" r=\"13\" fill=\"#fff\" /><circle cx=\"70\" cy=\"34\" r=\"8\" fill=\"#ffd34"
  "d\"/></g></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx="
  "\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-wid"
  "th=\"1.200\"/></svg>"
},
{ "codebreaker", "1.0", "Codebreaker",
  "games",
  "Four colors, ten guesses",
  "Orvix has chosen four colors in some order, maybe one of them twic"
  "e. Guess, and a black dot tells you that a color is right and wher"
  "e it should be; a white one that it is there, but somewhere else. "
  "1 to 6 put a color in, Enter asks.",
  1, 4484, {
    0x43, 0xa6, 0xc7, 0x57, 0x16, 0x46, 0x29, 0x4c,
    0x74, 0xd0, 0x94, 0x12, 0x27, 0x7a, 0xd6, 0x9e,
    0xd3, 0xe7, 0x5d, 0x58, 0xed, 0x2e, 0xa6, 0x2c,
    0x15, 0x9c, 0xfa, 0x46, 0x0a, 0xc2, 0x5c, 0x63,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#3fb56b\"/><stop offset=\"1\" sto"
  "p-color=\"#14606a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g><circle cx=\"26\" cy=\"42\" r=\"10\" fill=\"#ff5d4d\""
  "/><circle cx=\"50\" cy=\"42\" r=\"10\" fill=\"#ffd34d\"/><circle cx=\"74\" c"
  "y=\"42\" r=\"10\" fill=\"#fff\" /><path d=\"M28 68H72\" stroke=\"#fff\" stro"
  "ke-width=\"7\" stroke-linecap=\"round\" stroke-linejoin=\"round\" fill=\""
  "none\" stroke-dasharray=\"1 14\"/></g></g><rect x=\".6\" y=\".6\" width=\""
  "98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stro"
  "ke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "colors", "1.0", "Colors",
  "apps",
  "Can two colors be read together?",
  "Pick a color for the words and one for what is behind them. Colors"
  " shows them on a small page, works out the contrast the way the we"
  "b's accessibility rules do, and says which of them it passes. Fix "
  "changes the words just enough to pass. Type six digits to set a co"
  "lor, Tab for the other one. What you keep is in Apps/Colors.",
  6, 13308, {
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
{ "countdown", "1.0", "Countdown",
  "apps",
  "How long until the things you wait for",
  "The days, hours and seconds until New Year, a birthday or a trip. "
  "Put in as many as eight. Type a name, choose the day with the arro"
  "ws, and Add. Those that come every year start again by themselves;"
  " the others say how long ago it was.",
  9, 6894, {
    0x55, 0x5b, 0xc5, 0xab, 0x67, 0x10, 0x11, 0xdd,
    0xb4, 0x16, 0x37, 0x98, 0x95, 0x53, 0x19, 0xc8,
    0xab, 0x8c, 0x42, 0x2a, 0x95, 0xb8, 0xcd, 0xf1,
    0x66, 0x71, 0xbc, 0xc4, 0x22, 0x82, 0x50, 0x65,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#8a4af0\"/><stop offset=\"1\" sto"
  "p-color=\"#f0508a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M30 20H70M30 80H70\" stroke=\"#fff\" strok"
  "e-width=\"7\" stroke-linecap=\"round\" stroke-linejoin=\"round\" fill=\"n"
  "one\"/><path d=\"M34 24V32C34 42 66 58 66 68V76M66 24V32C66 42 34 58"
  " 34 68V76\" stroke=\"#fff\" stroke-width=\"7\" stroke-linecap=\"round\" s"
  "troke-linejoin=\"round\" fill=\"none\"/><path d=\"M42 74H58L50 64Z\" fil"
  "l=\"#ffd34d\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800"
  "\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" strok"
  "e-width=\"1.200\"/></svg>"
},
{ "crates", "1.0", "Crates",
  "games",
  "Push every crate to its place",
  "Push the crates onto the marks. You can push one, never two, and n"
  "ever pull, so mind the corners. Arrow keys walk, U takes a step ba"
  "ck, R begins the room again. There is no last room: each is made f"
  "rom its number, and each can be done.",
  1, 5922, {
    0x47, 0x2c, 0x7c, 0xcb, 0x0f, 0x82, 0xa8, 0xcc,
    0x6a, 0x4e, 0x92, 0xfb, 0x03, 0x9a, 0x4d, 0x6f,
    0x2e, 0x6d, 0x99, 0xc0, 0xe3, 0x90, 0x7b, 0x9d,
    0x9c, 0x86, 0x40, 0x2b, 0xa4, 0xab, 0x68, 0x42,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#d98a3d\"/><stop offset=\"1\" sto"
  "p-color=\"#7a4213\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><rect x=\"26\" y=\"26\" width=\"48\" height=\"48\" rx=\"6"
  "\" fill=\"#ffd9a0\"/><path d=\"M30 30L70 70M70 30L30 70\" stroke=\"#a866"
  "2a\" stroke-width=\"7\"/><rect x=\"26\" y=\"26\" width=\"48\" height=\"48\" r"
  "x=\"6\" stroke=\"#8a4f1c\" stroke-width=\"6\" fill=\"none\"/></g><rect x=\""
  ".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" "
  "stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "dash", "1.0", "Dash",
  "games",
  "Run, jump, and keep going",
  "Someone runs through the desert, and does not stop. Space or Up ju"
  "mps, longer if you hold it; Down makes them small, for the birds. "
  "It gets faster and faster, and every hundred steps the day turns i"
  "nto night or back.",
  0, 6512, {
    0xab, 0xda, 0x25, 0xfa, 0x6f, 0x7d, 0xef, 0x9c,
    0x96, 0xdf, 0xb8, 0x5d, 0xaf, 0x67, 0xcc, 0xb8,
    0x6c, 0x20, 0x65, 0x19, 0x6e, 0x03, 0xd3, 0xc0,
    0xa0, 0xa7, 0x74, 0xc7, 0x78, 0x70, 0x2f, 0xc2,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#f0a83a\"/><stop offset=\"1\" sto"
  "p-color=\"#b8482a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M16 76H84\" stroke=\"#fff\" stroke-width=\""
  "7\" stroke-linecap=\"round\" stroke-linejoin=\"round\" fill=\"none\"/><ci"
  "rcle cx=\"46\" cy=\"28\" r=\"8\" fill=\"#fff\" /><path d=\"M44 38L40 56L52 "
  "64L48 74M40 56L28 66M44 42L58 48M44 42L30 46\" stroke=\"#fff\" stroke"
  "-width=\"7\" stroke-linecap=\"round\" stroke-linejoin=\"round\" fill=\"no"
  "ne\"/><path d=\"M74 76V60M74 66H81V60\" stroke=\"#3a7a3a\" stroke-width"
  "=\"5\" fill=\"none\" stroke-linecap=\"round\"/></g><rect x=\".6\" y=\".6\" w"
  "idth=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff"
  "\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "dates", "1.0", "Dates",
  "apps",
  "How many days from here to there",
  "Two days, and everything about what lies between them: days, weeks"
  ", working days, months, and which day of the week they are. Click "
  "the arrows above and below, or use the keys. Below, it counts from"
  " the first day on: what is 90 days later?",
  7, 6993, {
    0xf7, 0xb5, 0x91, 0x98, 0x62, 0x2c, 0xc1, 0xf1,
    0x07, 0x06, 0x59, 0x3d, 0x53, 0xfc, 0x1b, 0x8e,
    0x5c, 0x3f, 0x3b, 0x2d, 0xbb, 0xc2, 0x22, 0xa7,
    0xc2, 0xb4, 0xf6, 0x93, 0x82, 0x60, 0x37, 0x56,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#e84d5b\"/><stop offset=\"1\" sto"
  "p-color=\"#7a1f4a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><rect x=\"22\" y=\"26\" width=\"56\" height=\"52\" rx=\"9"
  "\" fill=\"#fff\" /><path d=\"M22 40H78\" stroke=\"#e84d5b\" stroke-width="
  "\"9\"/><path d=\"M36 18V30M64 18V30\" stroke=\"#fff\" stroke-width=\"7\" s"
  "troke-linecap=\"round\" stroke-linejoin=\"round\" fill=\"none\"/><path d"
  "=\"M34 60H64M56 52L65 60L56 68\" stroke=\"#7a1f4a\" stroke-width=\"5\" f"
  "ill=\"none\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/></g><re"
  "ct x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\""
  "none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></s"
  "vg>"
},
{ "diary", "1.0", "Diary",
  "apps",
  "A page for every day, behind a word",
  "One page for each day. Turn the pages with Up and Down, and see in"
  " the calendar which days you wrote on. Lock it with a word, and th"
  "e pages are written to the disk scrambled with it. If you forget t"
  "he word, nobody can bring them back.",
  9, 8522, {
    0x02, 0x71, 0xf3, 0xa2, 0xcf, 0x92, 0xaa, 0x1c,
    0x87, 0x33, 0x9c, 0x9a, 0x77, 0xa8, 0x60, 0x4a,
    0x46, 0xb2, 0xa0, 0x83, 0xd8, 0x3c, 0x9a, 0xc3,
    0xb9, 0xaf, 0x24, 0xbb, 0x18, 0x12, 0x85, 0xc9,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#7a2a3a\"/><stop offset=\"1\" sto"
  "p-color=\"#34101f\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M26 22H70A6 6 0 0 1 76 28V72A6 6 0 0 1 "
  "70 78H26Z\" fill=\"#fff\" /><path d=\"M26 22V78\" stroke=\"#ffd34d\" stro"
  "ke-width=\"7\"/><path d=\"M40 36H64M40 47H64M40 58H56\" stroke=\"#7a2a3"
  "a\" stroke-width=\"4\" stroke-linecap=\"round\"/><path d=\"M62 78V88L57 "
  "84L52 88V78\" fill=\"#ffd34d\"/></g><rect x=\".6\" y=\".6\" width=\"98.800"
  "\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opa"
  "city=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "dicey", "1.0", "Five Dice",
  "games",
  "Three throws for each of thirteen lines",
  "Throw five dice up to three times, keeping the ones you click, and"
  " write the result in one of thirteen lines. Every line is used onc"
  "e, so choose well: it shows what each would give. 63 or more in th"
  "e upper six earns 35 besides. Space throws, 1 to 5 keeps.",
  2, 5349, {
    0x6b, 0xa1, 0xc8, 0xdc, 0x79, 0xf0, 0x02, 0x84,
    0xab, 0xc8, 0x88, 0xf1, 0xd4, 0xc2, 0xbf, 0x00,
    0x2e, 0x4d, 0x18, 0xec, 0x73, 0xae, 0x4d, 0x88,
    0x6d, 0x7e, 0x03, 0x27, 0x6c, 0x41, 0x53, 0x36,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#e84d6a\"/><stop offset=\"1\" sto"
  "p-color=\"#8a1740\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g transform=\"rotate(-10 50 50)\"><rect x=\"26\" y="
  "\"26\" width=\"48\" height=\"48\" rx=\"11\" fill=\"#fff\" /><g fill=\"#c22b50"
  "\"><circle cx=\"38\" cy=\"38\" r=\"5\"/><circle cx=\"62\" cy=\"38\" r=\"5\"/><c"
  "ircle cx=\"50\" cy=\"50\" r=\"5\"/><circle cx=\"38\" cy=\"62\" r=\"5\"/><circl"
  "e cx=\"62\" cy=\"62\" r=\"5\"/></g></g></g><rect x=\".6\" y=\".6\" width=\"98"
  ".800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke"
  "-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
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
  0, 1930104, {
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
{ "drums", "1.0", "Drums",
  "apps",
  "A set of pads to hit",
  "Nine pads: kick, snare, hats, toms, a clap, a cowbell and a crash."
  " Hit them with the mouse or with the number keys, which lie the sa"
  "me way as the pads. B lets a drummer play along with you, in four "
  "styles, and you can play over it.",
  5, 5638, {
    0x98, 0xd5, 0x80, 0x44, 0x54, 0x26, 0x2f, 0x87,
    0x88, 0x83, 0x3a, 0xad, 0x8d, 0x72, 0x96, 0xd6,
    0xe1, 0xb5, 0x64, 0x35, 0x67, 0x5f, 0xa7, 0x4d,
    0xbc, 0x10, 0x6e, 0x49, 0x1f, 0xf7, 0xb0, 0x8e,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#3a3a48\"/><stop offset=\"1\" sto"
  "p-color=\"#101018\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g><circle cx=\"35\" cy=\"42\" r=\"15\" fill=\"#ff6a4a\""
  "/><circle cx=\"66\" cy=\"38\" r=\"11\" fill=\"#ffd34d\"/><circle cx=\"58\" c"
  "y=\"66\" r=\"14\" fill=\"#4aa8ff\"/></g><path d=\"M20 78L44 54M80 74L62 5"
  "8\" stroke=\"#fff\" stroke-width=\"7\" stroke-linecap=\"round\" stroke-li"
  "nejoin=\"round\" fill=\"none\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\""
  " height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opac"
  "ity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "easing", "1.0", "Easing",
  "apps",
  "Bend a curve, and see how it moves",
  "A cubic-bezier editor. Drag the two handles and watch a ball, a bo"
  "x and a fade move the way the curve says, next to one that moves e"
  "venly. The usual ones, and some that overshoot, are a click away. "
  "Save writes the CSS into Files.",
  6, 5606, {
    0x4c, 0x67, 0xc3, 0xe4, 0x16, 0x53, 0x39, 0xf5,
    0x43, 0x50, 0xaa, 0xa4, 0xf5, 0xfb, 0x05, 0xce,
    0x4d, 0xc2, 0x73, 0x7f, 0x26, 0x40, 0x6a, 0xed,
    0xbb, 0x23, 0x48, 0x2c, 0x00, 0x81, 0x92, 0x56,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#7a5af0\"/><stop offset=\"1\" sto"
  "p-color=\"#d03a8a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M24 76C40 76 44 24 76 24\" stroke=\"#fff\""
  " stroke-width=\"7\" stroke-linecap=\"round\" stroke-linejoin=\"round\" f"
  "ill=\"none\"/><path d=\"M24 76H46M76 24H54\" stroke=\"#ffd34d\" stroke-w"
  "idth=\"4\" stroke-linecap=\"round\"/><circle cx=\"46\" cy=\"76\" r=\"6\" fil"
  "l=\"#ffd34d\"/><circle cx=\"54\" cy=\"24\" r=\"6\" fill=\"#ffd34d\"/></g><re"
  "ct x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\""
  "none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></s"
  "vg>"
},
{ "echo", "1.0", "Echo",
  "games",
  "Four colors, and a tune that grows",
  "Orvix plays a note, and you play it back. Then it plays that and o"
  "ne more, and so on, a little faster each time. Click the colors, o"
  "r use 1, 2, 3 and 4. How long a tune can you keep in your head?",
  0, 6214, {
    0x5b, 0x0e, 0x63, 0x6c, 0x43, 0x30, 0x14, 0x01,
    0xf1, 0x8b, 0xaf, 0x47, 0xf9, 0xd5, 0x41, 0x10,
    0x41, 0x34, 0x15, 0x97, 0x7d, 0x64, 0x6b, 0xe0,
    0x22, 0xcb, 0x73, 0xc5, 0x86, 0x7b, 0x86, 0x47,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#3a3a4a\"/><stop offset=\"1\" sto"
  "p-color=\"#14141c\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M47 20A30 30 0 0 0 20 47H36A15 15 0 0 1"
  " 47 36Z\" fill=\"#3fc56b\"/><path d=\"M53 20A30 30 0 0 1 80 47H64A15 1"
  "5 0 0 0 53 36Z\" fill=\"#ff5d4d\"/><path d=\"M47 80A30 30 0 0 1 20 53H"
  "36A15 15 0 0 0 47 64Z\" fill=\"#ffd34d\"/><path d=\"M53 80A30 30 0 0 0"
  " 80 53H64A15 15 0 0 1 53 64Z\" fill=\"#4a9aff\"/></g><rect x=\".6\" y=\""
  ".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke="
  "\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "elements", "1.0", "Elements",
  "apps",
  "All 118 of them, on one table",
  "The periodic table. Point at an element and read its name, number,"
  " weight, what kind it is and who its neighbors are. Type to find o"
  "ne by its name or sign. Quiz asks for a sign and lets you find it "
  "on the table.",
  8, 6802, {
    0x82, 0x2b, 0x27, 0x6c, 0xf7, 0xa2, 0x58, 0xc6,
    0x48, 0x1c, 0xaf, 0xdd, 0xf0, 0x4c, 0xf7, 0xc0,
    0xc8, 0x61, 0x49, 0x3a, 0xde, 0xc3, 0xd3, 0x52,
    0x81, 0x4d, 0x1b, 0x66, 0xed, 0x02, 0xef, 0xc9,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#2ab0a0\"/><stop offset=\"1\" sto"
  "p-color=\"#124a5a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><rect x=\"22\" y=\"20\" width=\"56\" height=\"60\" rx=\"8"
  "\" fill=\"#fff\" /><g fill=\"#124a5a\"><path d=\"M34 40H40V52H50V40H56V7"
  "4H50V58H40V74H34Z\"/><rect x=\"64\" y=\"28\" width=\"5\" height=\"12\"/></g"
  "></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400"
  "\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.2"
  "00\"/></svg>"
},
{ "eyeball", "1.0", "Eyeball",
  "games",
  "How good is your eye, in pixels?",
  "Put a dot in the very middle, make a box exactly square, cut a lin"
  "e at a third, set text in the center of a button, find the right a"
  "ngle, make two grays the same. Ten tasks, no tools, and at the end"
  " it tells you by how much you were off.",
  6, 6213, {
    0x8f, 0xf4, 0xb3, 0xf0, 0x86, 0x99, 0x65, 0x2b,
    0xfd, 0x20, 0x4f, 0x5f, 0xa9, 0xa6, 0x3f, 0x88,
    0x1d, 0xe2, 0xcd, 0xd0, 0x1a, 0x8a, 0x33, 0x01,
    0x33, 0xe5, 0x6e, 0x2b, 0xa1, 0x0c, 0xcf, 0x09,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#f2f2f6\"/><stop offset=\"1\" sto"
  "p-color=\"#a0a8c0\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><ellipse cx=\"50\" cy=\"50\" rx=\"32\" ry=\"21\" fill=\"#"
  "fff\" stroke=\"#22242e\" stroke-width=\"5\"/><circle cx=\"50\" cy=\"50\" r="
  "\"12\" fill=\"#3a83ee\"/><circle cx=\"50\" cy=\"50\" r=\"5\" fill=\"#22242e\"/"
  "><path d=\"M50 18V34M50 66V82\" stroke=\"#f0503a\" stroke-width=\"4\" st"
  "roke-linecap=\"round\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" heigh"
  "t=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\"."
  "22\" stroke-width=\"1.200\"/></svg>"
},
{ "factors", "1.0", "Factors",
  "apps",
  "What a number is made of",
  "Type a number up to four billion, and see the primes it is made of"
  ", as a tree, and as a pattern of dots. Up and Down go to the next "
  "number. It also tells how many divisors there are, what they add u"
  "p to, and which prime comes next.",
  8, 7155, {
    0x8a, 0xb0, 0x95, 0xc0, 0x32, 0x5e, 0xa4, 0x4d,
    0x25, 0x5b, 0x0b, 0x90, 0x24, 0xaf, 0xa4, 0x22,
    0x5e, 0xab, 0x76, 0x82, 0xfa, 0xe1, 0xda, 0x79,
    0xf4, 0x99, 0x5a, 0x90, 0xe1, 0xdd, 0x98, 0xf9,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#e0508a\"/><stop offset=\"1\" sto"
  "p-color=\"#5a1f7a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g fill=\"#fff\" ><circle cx=\"50\" cy=\"26\" r=\"11\"/>"
  "<circle cx=\"31\" cy=\"50\" r=\"10\"/><circle cx=\"69\" cy=\"50\" r=\"10\" fil"
  "l=\"#ffd34d\"/><circle cx=\"22\" cy=\"74\" r=\"9\" fill=\"#ffd34d\"/><circle"
  " cx=\"43\" cy=\"74\" r=\"9\" fill=\"#ffd34d\"/></g><path d=\"M44 34L36 43M5"
  "6 34L64 43M27 58L24 66M35 58L40 66\" stroke=\"#fff\" stroke-width=\"7\""
  " stroke-linecap=\"round\" stroke-linejoin=\"round\" fill=\"none\"/></g><"
  "rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill"
  "=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/><"
  "/svg>"
},
{ "fireworks", "1.0", "Fireworks",
  "apps",
  "Click, and up it goes",
  "Click where one should burst. There are balls, rings, willows, cra"
  "ckers and hearts, and each comes in colors of its own. Left alone,"
  " it lets some up by itself. Space gives you a finale.",
  3, 5724, {
    0x00, 0x0e, 0x98, 0x9f, 0xda, 0x87, 0x54, 0x61,
    0x9b, 0xcc, 0x92, 0x4c, 0xad, 0x0b, 0xe6, 0x09,
    0x61, 0xe8, 0x6f, 0xe8, 0x9a, 0x68, 0xb4, 0x45,
    0xed, 0x4f, 0x7c, 0x6b, 0xed, 0xad, 0xab, 0x5a,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#2a1a5a\"/><stop offset=\"1\" sto"
  "p-color=\"#0a0a20\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g stroke-width=\"5\" stroke-linecap=\"round\"><path"
  " d=\"M50 44V26M50 56V74M44 50H26M56 50H74\" stroke=\"#ffd34d\"/><path "
  "d=\"M45 45L33 33M55 45L67 33M45 55L33 67M55 55L67 67\" stroke=\"#ff6a"
  "8a\"/></g><circle cx=\"50\" cy=\"50\" r=\"5\" fill=\"#fff\" /></g><rect x=\""
  ".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" "
  "stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "five", "1.0", "Five",
  "games",
  "Five stones in a row on a large board",
  "Gomoku, on a board of fifteen lines. You have the black stones and"
  " begin. Five in a row in any direction wins, and an open three has"
  " to be answered at once. U takes a move back and N begins again.",
  2, 4734, {
    0x76, 0xee, 0xb1, 0x54, 0x21, 0xff, 0xc7, 0x5e,
    0x55, 0xfe, 0xfe, 0x14, 0xbf, 0x70, 0x86, 0x61,
    0x1c, 0x54, 0xc4, 0x80, 0xe1, 0x4f, 0x6d, 0x03,
    0x58, 0x3b, 0x32, 0x2a, 0x64, 0xb1, 0xc1, 0xd1,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#d9b06a\"/><stop offset=\"1\" sto"
  "p-color=\"#8d6328\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M26 20V80M50 20V80M74 20V80M20 26H80M20"
  " 50H80M20 74H80\" stroke=\"#5a3c12\" stroke-width=\"3\"/><circle cx=\"50"
  "\" cy=\"50\" r=\"12\" fill=\"#1c1c22\"/><circle cx=\"74\" cy=\"26\" r=\"12\" fi"
  "ll=\"#fff\" /><circle cx=\"26\" cy=\"74\" r=\"12\" fill=\"#1c1c22\"/></g><re"
  "ct x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\""
  "none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></s"
  "vg>"
},
{ "flap", "1.0", "Flap",
  "games",
  "One key, and a lot of pillars",
  "Space, a click, or any key flaps the wings, and the bird goes up a"
  " little; otherwise it falls. Fly through the gaps. Each one is a p"
  "oint, and hitting anything is the end of it. It is much harder tha"
  "n it sounds.",
  0, 5140, {
    0x13, 0xbc, 0x35, 0xb2, 0x09, 0x3d, 0x5a, 0x51,
    0x25, 0x4a, 0x2d, 0x4f, 0x99, 0x11, 0x44, 0x40,
    0x71, 0xf5, 0x40, 0xba, 0x73, 0x9c, 0x0e, 0x27,
    0xfc, 0x71, 0xe4, 0x05, 0xe8, 0x50, 0x1a, 0xc1,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#6ec8f5\"/><stop offset=\"1\" sto"
  "p-color=\"#2f7fc4\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><rect x=\"64\" y=\"0\" width=\"16\" height=\"36\" rx=\"3\""
  " fill=\"#3fb56b\"/><rect x=\"64\" y=\"64\" width=\"16\" height=\"40\" rx=\"3\""
  " fill=\"#3fb56b\"/><circle cx=\"38\" cy=\"50\" r=\"15\" fill=\"#ffd34d\"/><c"
  "ircle cx=\"43\" cy=\"46\" r=\"4\" fill=\"#fff\" /><circle cx=\"44\" cy=\"46\" "
  "r=\"2\" fill=\"#222\"/><path d=\"M52 49L62 52L52 56Z\" fill=\"#f0803d\"/><"
  "/g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" "
  "fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200"
  "\"/></svg>"
},
{ "flashcards", "1.0", "Flashcards",
  "apps",
  "Cards that come back when you forget",
  "Write a question and an answer, and learn them. A card you know co"
  "mes back tomorrow, then after three days, after a week, and so on;"
  " one you do not know comes back at once. It begins with a few word"
  "s of Spanish, which you can delete.",
  8, 5666, {
    0x1f, 0xd7, 0x59, 0x4b, 0xbd, 0xcf, 0x70, 0xe9,
    0x68, 0x93, 0x95, 0x7d, 0xbf, 0x08, 0xd9, 0x4c,
    0xe9, 0x9f, 0x08, 0x76, 0x24, 0xca, 0xbf, 0x50,
    0x60, 0x54, 0x6b, 0xa1, 0x8e, 0x04, 0x13, 0x4a,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#ffb03a\"/><stop offset=\"1\" sto"
  "p-color=\"#d0501f\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><rect x=\"32\" y=\"22\" width=\"44\" height=\"34\" rx=\"6"
  "\" fill=\"#fff\" fill-opacity=\".55\"/><rect x=\"24\" y=\"38\" width=\"48\" h"
  "eight=\"36\" rx=\"6\" fill=\"#fff\" /><path d=\"M34 50H62M34 60H52\" strok"
  "e=\"#d0501f\" stroke-width=\"5\" stroke-linecap=\"round\"/></g><rect x=\""
  ".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" "
  "stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "fleet", "1.0", "Fleet",
  "games",
  "Find their ships before they find yours",
  "Five ships are hidden on the sea at the top, and yours are below. "
  "Click a square to fire: a splash is a miss, a flame is a hit, and "
  "a hit goes again. Orvix fires back and hunts around what it hits. "
  "M moves your ships before the first shot.",
  2, 5201, {
    0x7c, 0xde, 0x9b, 0xd9, 0x11, 0x1f, 0x1d, 0xcf,
    0xd4, 0xa2, 0x1e, 0x71, 0xee, 0x16, 0xd5, 0x5f,
    0x02, 0x12, 0xc8, 0x1a, 0xec, 0x16, 0x70, 0x6e,
    0xb3, 0x2e, 0xc0, 0xb2, 0xb1, 0xd8, 0xfb, 0x11,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#2f8fc4\"/><stop offset=\"1\" sto"
  "p-color=\"#123f6b\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M18 58H82L72 74H30Z\" fill=\"#fff\" /><pat"
  "h d=\"M36 54V42H60V54M48 42V28\" stroke=\"#fff\" stroke-width=\"7\" stro"
  "ke-linecap=\"round\" stroke-linejoin=\"round\" fill=\"none\" /><path d=\""
  "M16 84Q26 78 36 84T56 84T76 84T96 84\" stroke=\"#fff\" stroke-width=\""
  "7\" stroke-linecap=\"round\" stroke-linejoin=\"round\" fill=\"none\" stro"
  "ke-opacity=\".5\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98"
  ".800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" s"
  "troke-width=\"1.200\"/></svg>"
},
{ "flock", "1.0", "Flock",
  "apps",
  "Birds that only mind their neighbors",
  "Every bird does three things: it keeps a little away from the othe"
  "rs, flies where they fly, and stays with them. That is all, and it"
  " is a flock. Click to scare them, and turn each of the three rules"
  " up and down to see what becomes of it.",
  3, 5833, {
    0x9b, 0x07, 0x18, 0xc1, 0xb1, 0x90, 0xa7, 0xdc,
    0x91, 0x1a, 0xde, 0x05, 0x92, 0xf3, 0x98, 0x12,
    0x16, 0xca, 0xc8, 0xda, 0x5d, 0xf3, 0x9e, 0x33,
    0x89, 0xd8, 0xea, 0x2a, 0x77, 0xde, 0x01, 0xcf,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#6ab8f0\"/><stop offset=\"1\" sto"
  "p-color=\"#2a5a9a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g fill=\"#fff\" ><path d=\"M20 40L36 34L28 48Z\"/><"
  "path d=\"M42 28L58 24L49 38Z\"/><path d=\"M40 54L56 49L48 63Z\"/><path"
  " d=\"M64 44L80 39L71 53Z\"/><path d=\"M60 68L76 64L67 78Z\"/></g></g><"
  "rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill"
  "=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/><"
  "/svg>"
},
{ "flood", "1.0", "Flood",
  "games",
  "One color, in as few pours as you can",
  "You have the corner at the top left. Pick a color and all of yours"
  " turns into it, and takes in whatever it touches that has that col"
  "or already. Make the whole board one color before the pours run ou"
  "t. 1 to 6, or click any square of the color you want.",
  1, 4486, {
    0xb1, 0x71, 0xce, 0x2b, 0xb4, 0x44, 0xfc, 0xb1,
    0x61, 0x95, 0x77, 0x73, 0xdf, 0x7a, 0xd3, 0xa0,
    0x30, 0x40, 0x8a, 0x71, 0xad, 0xb1, 0x30, 0x18,
    0x31, 0xa6, 0xc0, 0x29, 0x40, 0xbd, 0x6e, 0xac,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#2fb5a8\"/><stop offset=\"1\" sto"
  "p-color=\"#0d5f73\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M50 20C60 36 70 46 70 58A20 20 0 0 1 30"
  " 58C30 46 40 36 50 20Z\" fill=\"#fff\" /><path d=\"M40 58A10 10 0 0 0 "
  "50 68\" stroke=\"#2fb5a8\" stroke-width=\"5\" fill=\"none\" stroke-lineca"
  "p=\"round\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" "
  "rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-"
  "width=\"1.200\"/></svg>"
},
{ "focus", "1.0", "Focus",
  "apps",
  "Work a while, then rest a while",
  "Twenty five minutes of work, then five of rest, and a longer rest "
  "after every fourth. Plus and minus change how long each is, and it"
  " remembers. It beeps and says so when the time is up, and counts w"
  "hat you have done today.",
  9, 13056, {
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
{ "four", "1.0", "Four",
  "games",
  "Four in a row, dropped in from the top",
  "Drop a disc into one of the seven columns. The first to have four "
  "beside each other, across, down or aslant, has won. Click a column"
  " or press 1 to 7. Orvix looks seven moves ahead, so watch the midd"
  "le. N begins again.",
  2, 5067, {
    0x9c, 0x35, 0xa9, 0xff, 0xfa, 0x96, 0xa1, 0x34,
    0xf2, 0xa0, 0xd0, 0xeb, 0x17, 0xb7, 0x15, 0x8c,
    0xf3, 0x0b, 0x90, 0x04, 0xd5, 0x73, 0xce, 0x6a,
    0x55, 0x28, 0xdf, 0xae, 0x77, 0x98, 0x7b, 0xe5,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#3d7df0\"/><stop offset=\"1\" sto"
  "p-color=\"#1b3f9e\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g fill=\"#fff\" ><circle cx=\"32\" cy=\"32\" r=\"10\" f"
  "ill-opacity=\".35\"/><circle cx=\"68\" cy=\"32\" r=\"10\" fill-opacity=\".3"
  "5\"/><circle cx=\"68\" cy=\"68\" r=\"10\" fill-opacity=\".35\"/></g><circle"
  " cx=\"50\" cy=\"50\" r=\"13\" fill=\"#ffd34d\"/><circle cx=\"32\" cy=\"68\" r="
  "\"10\" fill=\"#ff5d4d\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height"
  "=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".2"
  "2\" stroke-width=\"1.200\"/></svg>"
},
{ "fractals", "1.0", "Fractals",
  "apps",
  "Look into the edge of a number set",
  "The Mandelbrot set, and the Julia sets that belong to its points. "
  "Click to go closer to a place, Backspace to go back out, the arrow"
  " keys to move. J shows the Julia set of the point in the middle, C"
  " changes the colors. It gets sharper while you watch.",
  3, 6098, {
    0x85, 0xe4, 0x05, 0x92, 0x2b, 0x10, 0x07, 0x59,
    0x86, 0x56, 0x00, 0x8a, 0x49, 0xb8, 0x1b, 0x0b,
    0xae, 0xc5, 0x5c, 0x02, 0x66, 0x21, 0x38, 0x96,
    0x4b, 0x56, 0xa5, 0x33, 0x8a, 0xe7, 0xc5, 0x99,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#3a2f9a\"/><stop offset=\"1\" sto"
  "p-color=\"#0a0a2a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M62 50A17 17 0 1 0 62 51ZM30 50A9 9 0 1"
  " 0 30 51ZM45 26A6 6 0 1 1 45 38ZM45 62A6 6 0 1 1 45 74Z\" fill=\"#ff"
  "d34d\"/><path d=\"M62 50C78 44 76 32 66 26M62 50C78 56 76 68 66 74\" "
  "stroke=\"#8a7dff\" stroke-width=\"4\" fill=\"none\" stroke-linecap=\"roun"
  "d\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28."
  "400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\""
  "1.200\"/></svg>"
},
{ "freecell", "1.0", "Freecell",
  "games",
  "Nothing is hidden, and it can be won",
  "All the cards are open, and nearly every deal can be won. Four fre"
  "e places hold one card each. Build down in turning colors, and up "
  "by suit from the ace. Click a card, then where it goes; twice send"
  "s it up. A row moves as far as there is room for it.",
  2, 7271, {
    0xe4, 0x4d, 0x64, 0x05, 0x25, 0xe0, 0x3c, 0xff,
    0x4c, 0x59, 0x86, 0xdf, 0x09, 0xc1, 0xbb, 0x27,
    0xa2, 0x32, 0x9b, 0x1d, 0xf1, 0x11, 0x66, 0xde,
    0xe4, 0xd9, 0x9e, 0x74, 0xee, 0x69, 0xe5, 0xd4,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#3a6fd8\"/><stop offset=\"1\" sto"
  "p-color=\"#1c2f7a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><rect x=\"20\" y=\"24\" width=\"26\" height=\"20\" rx=\"5"
  "\" stroke=\"#fff\" stroke-width=\"4\" fill=\"none\"/><rect x=\"54\" y=\"24\" "
  "width=\"26\" height=\"20\" rx=\"5\" fill=\"#fff\" /><rect x=\"20\" y=\"52\" wi"
  "dth=\"26\" height=\"28\" rx=\"5\" fill=\"#fff\" /><rect x=\"54\" y=\"52\" widt"
  "h=\"26\" height=\"28\" rx=\"5\" fill=\"#ffd34d\"/></g><rect x=\".6\" y=\".6\" "
  "width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#ff"
  "f\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "gems", "1.0", "Gems",
  "games",
  "Swap two, line up three",
  "Swap two neighbors so that three or more of a kind stand in a line"
  ". They go, the rest falls, and what falls can make lines of its ow"
  "n, each worth more than the last. Click one gem and then the next,"
  " or drag. There are 30 moves, so look for the big ones.",
  1, 5859, {
    0x72, 0x83, 0x4b, 0x60, 0x7f, 0xbc, 0xdb, 0xb5,
    0xfa, 0xb4, 0x92, 0x6a, 0x4a, 0x3a, 0x24, 0xa7,
    0xb0, 0xb5, 0x6c, 0x7f, 0x66, 0x30, 0x8f, 0x7a,
    0x4b, 0x33, 0xf7, 0x2a, 0x0b, 0xfe, 0x95, 0xb7,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#6a5cf0\"/><stop offset=\"1\" sto"
  "p-color=\"#b0309a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M32 28H68L82 46L50 80L18 46Z\" fill=\"#ff"
  "f\" /><path d=\"M18 46H82M32 28L50 46L68 28M36 46L50 80L64 46\" strok"
  "e=\"#8a4ae0\" stroke-width=\"3.500\" fill=\"none\" stroke-linejoin=\"roun"
  "d\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28."
  "400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\""
  "1.200\"/></svg>"
},
{ "gradients", "1.0", "Gradients",
  "apps",
  "Blend colors, and take the CSS with you",
  "Two to five colors, linear or round, at any angle. Drag the stops "
  "along the bar, change a color with the three sliders, and the line"
  " of CSS for it is always below. Save writes it into Files. N makes"
  " one up, and there is a row of good ones to begin with.",
  6, 8130, {
    0xb3, 0x4b, 0xa5, 0x74, 0x87, 0xda, 0xd2, 0x3f,
    0x91, 0x54, 0x30, 0x69, 0xfd, 0xaf, 0x31, 0xae,
    0x48, 0x09, 0x1f, 0x41, 0x75, 0x76, 0x04, 0x2d,
    0x23, 0x14, 0xf8, 0x7d, 0x27, 0x75, 0xb1, 0x5e,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#ff7a5a\"/><stop offset=\"1\" sto"
  "p-color=\"#7a3ff0\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><defs><linearGradient id=\"gg\" x1=\"0\" y1=\"0\" x2=\""
  "1\" y2=\"1\"><stop offset=\"0\" stop-color=\"#ffe08a\"/><stop offset=\"1\" "
  "stop-color=\"#7df0ff\"/></linearGradient></defs><rect x=\"22\" y=\"22\" "
  "width=\"56\" height=\"56\" rx=\"14\" fill=\"url(#gg)\" stroke=\"#fff\" strok"
  "e-width=\"5\"/><circle cx=\"34\" cy=\"66\" r=\"5\" fill=\"#fff\" /><circle c"
  "x=\"66\" cy=\"34\" r=\"5\" fill=\"#fff\" /></g><rect x=\".6\" y=\".6\" width=\""
  "98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stro"
  "ke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "grids", "1.0", "Grids",
  "apps",
  "Columns, gutters and margins, worked out",
  "Say how wide the page is, how many columns there are, and how larg"
  "e the gutters and margins should be: it tells you how wide a colum"
  "n gets, warns when that is not a whole pixel, and lists every span"
  ". The picture is to scale. Save writes it as CSS.",
  6, 5021, {
    0xcc, 0x13, 0x78, 0x1f, 0x86, 0x95, 0xf9, 0x3a,
    0x9f, 0x60, 0x9b, 0x6f, 0x4e, 0x40, 0xaf, 0xbd,
    0x23, 0x67, 0xd9, 0x9f, 0x06, 0x0f, 0x13, 0xf1,
    0x3d, 0xf6, 0xb2, 0x00, 0x6c, 0x99, 0x4b, 0xd2,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#3a83ee\"/><stop offset=\"1\" sto"
  "p-color=\"#1a3a9a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><rect x=\"20\" y=\"24\" width=\"60\" height=\"52\" rx=\"6"
  "\" fill=\"#fff\" fill-opacity=\".25\"/><g fill=\"#fff\" ><rect x=\"25\" y=\""
  "24\" width=\"8\" height=\"52\"/><rect x=\"37\" y=\"24\" width=\"8\" height=\"5"
  "2\"/><rect x=\"49\" y=\"24\" width=\"8\" height=\"52\"/><rect x=\"61\" y=\"24\""
  " width=\"8\" height=\"52\"/></g><path d=\"M20 76H80\" stroke=\"#ffd34d\" s"
  "troke-width=\"5\" stroke-linecap=\"round\"/></g><rect x=\".6\" y=\".6\" wi"
  "dth=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\""
  " stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "guess", "1.0", "Five Letters",
  "games",
  "Six guesses for one word",
  "Orvix thinks of a word with five letters. Type one and press Enter"
  ": green letters are right, yellow ones are in the word but elsewhe"
  "re, and gray ones are not in it. You have six guesses. It counts h"
  "ow many words you find in a row.",
  1, 6771, {
    0x32, 0x6c, 0xa2, 0x55, 0xaf, 0x84, 0x42, 0x76,
    0x9a, 0xe7, 0xae, 0xfd, 0x68, 0x30, 0x84, 0x07,
    0x87, 0x2e, 0x22, 0x24, 0x24, 0x87, 0xd4, 0xc0,
    0xab, 0x85, 0xb6, 0xcf, 0xd6, 0x3f, 0xad, 0x92,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#4faa64\"/><stop offset=\"1\" sto"
  "p-color=\"#1e6a4a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g fill=\"#fff\" ><rect x=\"16\" y=\"38\" width=\"20\" h"
  "eight=\"24\" rx=\"5\" fill-opacity=\".4\"/><rect x=\"40\" y=\"38\" width=\"20"
  "\" height=\"24\" rx=\"5\" fill=\"#ffd34d\"/><rect x=\"64\" y=\"38\" width=\"20"
  "\" height=\"24\" rx=\"5\"/></g></g><rect x=\".6\" y=\".6\" width=\"98.800\" h"
  "eight=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacit"
  "y=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "habits", "1.0", "Habits",
  "apps",
  "Small things, every day, in a row",
  "Up to eight things you want to do every day. Click the square of t"
  "oday when you have done one; the last two weeks are there as well,"
  " and the number is how many days in a row it has been. Click a nam"
  "e to change it, and empty it to take it off the list.",
  9, 6328, {
    0x91, 0xe0, 0x74, 0x59, 0xb2, 0xbf, 0xac, 0xdf,
    0x0e, 0x15, 0x8a, 0xfb, 0xd7, 0xe9, 0xe6, 0xdd,
    0x3d, 0xc5, 0x3a, 0x5c, 0x31, 0xf9, 0x0f, 0xb0,
    0xda, 0xb9, 0x57, 0x37, 0x90, 0xf1, 0xf9, 0x44,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#3fb58a\"/><stop offset=\"1\" sto"
  "p-color=\"#1a6a6a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g><rect x=\"22\" y=\"24\" width=\"15\" height=\"15\" rx"
  "=\"5\" fill=\"#fff\" /><rect x=\"42\" y=\"24\" width=\"15\" height=\"15\" rx=\""
  "5\" fill=\"#fff\" /><rect x=\"62\" y=\"24\" width=\"15\" height=\"15\" rx=\"5\""
  " fill=\"#fff\" fill-opacity=\".35\"/><rect x=\"22\" y=\"43\" width=\"15\" he"
  "ight=\"15\" rx=\"5\" fill=\"#fff\" /><rect x=\"42\" y=\"43\" width=\"15\" heig"
  "ht=\"15\" rx=\"5\" fill=\"#fff\" fill-opacity=\".35\"/><rect x=\"62\" y=\"43\""
  " width=\"15\" height=\"15\" rx=\"5\" fill=\"#fff\" /><rect x=\"22\" y=\"62\" w"
  "idth=\"15\" height=\"15\" rx=\"5\" fill=\"#ffd34d\"/><rect x=\"42\" y=\"62\" w"
  "idth=\"15\" height=\"15\" rx=\"5\" fill=\"#ffd34d\"/><rect x=\"62\" y=\"62\" w"
  "idth=\"15\" height=\"15\" rx=\"5\" fill=\"#ffd34d\"/></g></g><rect x=\".6\" "
  "y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stro"
  "ke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "halls", "1.0", "Halls",
  "games",
  "Find the way out, seen from the inside",
  "A maze again, but this time you are in it. Up and Down walk, Left "
  "and Right turn. Pick up the lights that lie around and find the gr"
  "een door. M shows the map of where you have been. Every maze is a "
  "new one, and larger.",
  0, 7499, {
    0xd2, 0x57, 0xd3, 0xdf, 0xf2, 0xb1, 0x05, 0x11,
    0x63, 0x70, 0xc0, 0xe3, 0xbf, 0x57, 0x4f, 0x52,
    0x27, 0x6f, 0x97, 0x9b, 0xc0, 0x67, 0xf3, 0xf0,
    0xb2, 0xa6, 0x00, 0x19, 0xa8, 0x61, 0x1f, 0x54,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#c0703a\"/><stop offset=\"1\" sto"
  "p-color=\"#3a1f2a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M14 20L40 34V66L14 80ZM86 20L60 34V66L8"
  "6 80Z\" fill=\"#fff\" fill-opacity=\".75\"/><rect x=\"40\" y=\"34\" width=\""
  "20\" height=\"32\" fill=\"#3a1f2a\"/><circle cx=\"50\" cy=\"52\" r=\"6\" fill"
  "=\"#ffd34d\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\""
  " rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke"
  "-width=\"1.200\"/></svg>"
},
{ "hangman", "1.0", "Hangman",
  "games",
  "Guess the word before the drawing is done",
  "One line for each letter of the word. Guess letters: right ones ap"
  "pear, and with each wrong one the drawing gets a stroke more. Ten "
  "strokes and it is done, and so are you. Type, or click the letters"
  ".",
  1, 5318, {
    0xf8, 0x04, 0xd0, 0x9a, 0xc5, 0x23, 0xed, 0x20,
    0x71, 0xc9, 0x65, 0x9e, 0x8d, 0xbc, 0xa6, 0x3c,
    0x7d, 0xb4, 0x92, 0x70, 0x38, 0xfb, 0xc8, 0xba,
    0x22, 0x56, 0x31, 0xed, 0x9c, 0x5b, 0x8f, 0x96,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#5a5f7a\"/><stop offset=\"1\" sto"
  "p-color=\"#23263a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M26 78H58M36 78V22H64V32\" stroke=\"#fff\""
  " stroke-width=\"7\" stroke-linecap=\"round\" stroke-linejoin=\"round\" f"
  "ill=\"none\"/><circle cx=\"64\" cy=\"40\" r=\"7\" stroke=\"#ffd34d\" stroke-"
  "width=\"5\" fill=\"none\"/><path d=\"M64 48V62M64 52L56 58M64 52L72 58M"
  "64 62L57 71M64 62L71 71\" stroke=\"#ffd34d\" stroke-width=\"5\" stroke-"
  "linecap=\"round\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98"
  ".800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" s"
  "troke-width=\"1.200\"/></svg>"
},
{ "hanoi", "1.0", "Towers",
  "games",
  "Move the tower, one disk at a time",
  "The towers of Hanoi. Move the whole tower to the right, one disk a"
  "t a time, and never put a larger one on a smaller. Click a peg to "
  "pick up and another to put down, or press 1, 2 and 3. S adds a dis"
  "k. P plays it for you, to see how it goes.",
  1, 5689, {
    0xad, 0x59, 0x34, 0xb0, 0xee, 0x7f, 0x9b, 0xb9,
    0xe5, 0xa7, 0x99, 0x56, 0x2c, 0x8e, 0x08, 0x95,
    0xcc, 0xee, 0xa1, 0xad, 0xfe, 0xf5, 0x7b, 0x77,
    0xcf, 0x50, 0x01, 0x4b, 0x7f, 0xed, 0xd5, 0x5b,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#e0b03a\"/><stop offset=\"1\" sto"
  "p-color=\"#a8431f\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M50 20V72\" stroke=\"#fff\" stroke-width=\""
  "7\" stroke-linecap=\"round\" stroke-linejoin=\"round\" fill=\"none\"/><g "
  "fill=\"#fff\" ><rect x=\"38\" y=\"36\" width=\"24\" height=\"10\" rx=\"5\"/><r"
  "ect x=\"30\" y=\"49\" width=\"40\" height=\"10\" rx=\"5\"/><rect x=\"20\" y=\"6"
  "2\" width=\"60\" height=\"10\" rx=\"5\"/></g></g><rect x=\".6\" y=\".6\" widt"
  "h=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" s"
  "troke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "harmony", "1.0", "Harmony",
  "apps",
  "One color, and the ones that go with it",
  "Turn the wheel to a color, and choose how the others are found: op"
  "posite, side by side, three or four around the circle, or one colo"
  "r in many shades. Below is what they look like on a page, light an"
  "d dark. Save writes the palette as CSS variables.",
  6, 6667, {
    0xa2, 0x8e, 0x72, 0xf8, 0xb9, 0x55, 0x35, 0xf3,
    0xd9, 0xa2, 0xa4, 0x91, 0xf6, 0xe4, 0x2b, 0x44,
    0x46, 0xfa, 0xbc, 0x12, 0xe9, 0xb4, 0x2d, 0x88,
    0xcd, 0xc2, 0x6b, 0xe1, 0x5b, 0xd5, 0xbe, 0xa6,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#f0503a\"/><stop offset=\"1\" sto"
  "p-color=\"#3a5af0\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g stroke=\"#fff\" stroke-width=\"3\"><path d=\"M50 5"
  "0L50 20A30 30 0 0 1 76 35Z\" fill=\"#ffd34d\"/><path d=\"M50 50L76 35A"
  "30 30 0 0 1 76 65Z\" fill=\"#3fc56b\"/><path d=\"M50 50L76 65A30 30 0 "
  "0 1 50 80Z\" fill=\"#3ac8f0\"/><path d=\"M50 50L50 80A30 30 0 0 1 24 6"
  "5Z\" fill=\"#5a6af0\"/><path d=\"M50 50L24 65A30 30 0 0 1 24 35Z\" fill"
  "=\"#c050e0\"/><path d=\"M50 50L24 35A30 30 0 0 1 50 20Z\" fill=\"#ff5a5"
  "a\"/></g></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx="
  "\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-wid"
  "th=\"1.200\"/></svg>"
},
{ "hexes", "1.0", "Hexes",
  "games",
  "Which color is #d95f3a?",
  "You see six digits and have to find the color they belong to. It b"
  "egins with three that are far apart, and they get closer and more "
  "with every one you have right. How far do you get before the third"
  " mistake? You will read hex codes like words after a while.",
  6, 4546, {
    0x4b, 0x07, 0x93, 0x97, 0xbf, 0x27, 0x77, 0x2e,
    0x36, 0x4e, 0x90, 0xd4, 0x32, 0x9c, 0xba, 0x37,
    0xcd, 0x9f, 0xf7, 0x3c, 0xb9, 0xb0, 0xfb, 0xe2,
    0xe2, 0xa6, 0x83, 0x4a, 0x76, 0x5e, 0xe0, 0x2b,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#d95f3a\"/><stop offset=\"1\" sto"
  "p-color=\"#6a2a4a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M50 20L76 35V65L50 80L24 65V35Z\" fill=\""
  "#fff\" /><path d=\"M40 38L36 62M60 38L56 62M32 45H66M30 56H64\" strok"
  "e=\"#d95f3a\" stroke-width=\"5\" stroke-linecap=\"round\"/></g><rect x=\""
  ".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" "
  "stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "higher", "1.0", "Higher",
  "games",
  "Is the next one higher or lower?",
  "A card lies there, and the next one is higher or lower: say which."
  " Up or Down, or click. The same is never wrong, and aces are low. "
  "Below is how often each is still in the deck, so counting helps. H"
  "ow long can you go on?",
  2, 6679, {
    0xf0, 0x29, 0x1a, 0x19, 0x64, 0xc9, 0xf5, 0xbd,
    0xff, 0x24, 0x70, 0xa1, 0x07, 0x69, 0xc4, 0xb3,
    0xc2, 0x79, 0x8b, 0x44, 0xca, 0x80, 0xce, 0x47,
    0x93, 0x23, 0xcc, 0xb1, 0xcd, 0xe1, 0xbb, 0x33,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#f2784b\"/><stop offset=\"1\" sto"
  "p-color=\"#b02a55\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M34 46L50 28L66 46\" stroke=\"#fff\" strok"
  "e-width=\"7\" stroke-linecap=\"round\" stroke-linejoin=\"round\" fill=\"n"
  "one\" /><path d=\"M34 58L50 76L66 58\" stroke=\"#fff\" stroke-width=\"7\""
  " stroke-linecap=\"round\" stroke-linejoin=\"round\" fill=\"none\" stroke"
  "-opacity=\".5\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.8"
  "00\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" str"
  "oke-width=\"1.200\"/></svg>"
},
{ "hop", "1.0", "Hop",
  "games",
  "Across the road, and then the river",
  "A frog wants home. First there is a road with cars, then a river, "
  "where only the logs and turtles carry you, and they do not wait. F"
  "ill all five places at the top and it begins again, faster. Arrow "
  "keys hop.",
  0, 6804, {
    0x31, 0x66, 0xe0, 0x27, 0x5c, 0x75, 0x79, 0x1d,
    0x1e, 0xf5, 0xce, 0x84, 0x10, 0x01, 0x50, 0x7f,
    0x01, 0x61, 0xa5, 0x83, 0xda, 0xbf, 0x8d, 0x06,
    0x79, 0x30, 0x9e, 0x7e, 0xc7, 0x67, 0xd1, 0x58,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#56b84a\"/><stop offset=\"1\" sto"
  "p-color=\"#1c5e3a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><ellipse cx=\"50\" cy=\"56\" rx=\"20\" ry=\"17\" fill=\"#"
  "d6ffb8\"/><circle cx=\"38\" cy=\"36\" r=\"9\" fill=\"#d6ffb8\"/><circle cx="
  "\"62\" cy=\"36\" r=\"9\" fill=\"#d6ffb8\"/><circle cx=\"38\" cy=\"35\" r=\"4\" f"
  "ill=\"#1c3a1c\"/><circle cx=\"62\" cy=\"35\" r=\"4\" fill=\"#1c3a1c\"/><path"
  " d=\"M41 58Q50 66 59 58\" stroke=\"#1c5e3a\" stroke-width=\"4\" fill=\"no"
  "ne\" stroke-linecap=\"round\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\""
  " height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opac"
  "ity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "huerow", "1.0", "Hue Row",
  "games",
  "Put the colors in order, by eye",
  "Between the first color and the last lie some that have been mixed"
  " up. Drag them, or click two to swap them, until one runs into the"
  " next. Each level has more of them, and they are more alike. The f"
  "irst and the last stay where they are.",
  6, 5950, {
    0x91, 0x6e, 0x64, 0xd9, 0x7f, 0x9e, 0x11, 0xca,
    0x45, 0xad, 0xaa, 0xfd, 0xdb, 0x08, 0x38, 0x59,
    0xb7, 0x36, 0x3a, 0x55, 0x62, 0x8c, 0x9f, 0x91,
    0x3e, 0x53, 0xaa, 0x82, 0x37, 0xf8, 0x89, 0x95,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#f0803a\"/><stop offset=\"1\" sto"
  "p-color=\"#3a9af0\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g><rect x=\"18\" y=\"34\" width=\"13\" height=\"32\" rx"
  "=\"4\" fill=\"#ffd34d\"/><rect x=\"34\" y=\"34\" width=\"13\" height=\"32\" rx"
  "=\"4\" fill=\"#ff8a4a\"/><rect x=\"50\" y=\"28\" width=\"13\" height=\"32\" rx"
  "=\"4\" fill=\"#ff5a8a\" stroke=\"#fff\" stroke-width=\"3\"/><rect x=\"66\" y"
  "=\"34\" width=\"13\" height=\"32\" rx=\"4\" fill=\"#a05af0\"/></g></g><rect "
  "x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"non"
  "e\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "interval", "1.0", "Intervals",
  "apps",
  "Two notes: how far apart are they?",
  "Ear training. You hear two notes and say how far apart they are, f"
  "rom a second to an octave. It begins with three of them and brings"
  " in another one whenever you have five right in a row. Space plays"
  " them again, as often as you like.",
  5, 5927, {
    0x92, 0x33, 0x89, 0x49, 0xc4, 0xd2, 0xf9, 0xe9,
    0x8d, 0x65, 0xed, 0x14, 0x9b, 0x88, 0x56, 0x93,
    0xac, 0xaf, 0xcd, 0x43, 0x0d, 0x1c, 0xff, 0x16,
    0x72, 0x65, 0xe6, 0x6c, 0x9e, 0x96, 0x07, 0x40,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#2fa88a\"/><stop offset=\"1\" sto"
  "p-color=\"#1a4a6a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M34 66V30L70 24V60\" stroke=\"#fff\" strok"
  "e-width=\"7\" stroke-linecap=\"round\" stroke-linejoin=\"round\" fill=\"n"
  "one\"/><ellipse cx=\"27\" cy=\"67\" rx=\"9\" ry=\"7\" fill=\"#fff\" /><ellips"
  "e cx=\"63\" cy=\"61\" rx=\"9\" ry=\"7\" fill=\"#ffd34d\"/></g><rect x=\".6\" y"
  "=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" strok"
  "e=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "invaders", "1.0", "Invaders",
  "games",
  "They come down in rows, and faster",
  "Fifty of them march to and fro and come down a row each time. Move"
  " with Left and Right, fire with Space; one shot at a time. The wal"
  "ls protect you until they are shot away. The fewer are left, the f"
  "aster they are, and none may reach the ground.",
  0, 6107, {
    0xfa, 0x80, 0x2f, 0xf6, 0x9c, 0xaa, 0x4f, 0x4c,
    0x1d, 0xb4, 0xea, 0x5f, 0x40, 0x31, 0xd2, 0xc1,
    0x4e, 0xfd, 0x25, 0x25, 0x06, 0xa4, 0x71, 0xb0,
    0xc5, 0x96, 0x0d, 0x8b, 0xd8, 0x91, 0xff, 0x85,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#1f6e4a\"/><stop offset=\"1\" sto"
  "p-color=\"#07150f\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g fill=\"#7dffb0\"><rect x=\"34\" y=\"30\" width=\"32\""
  " height=\"8\"/><rect x=\"26\" y=\"38\" width=\"48\" height=\"8\"/><rect x=\"2"
  "6\" y=\"46\" width=\"8\" height=\"8\"/><rect x=\"42\" y=\"46\" width=\"16\" hei"
  "ght=\"8\"/><rect x=\"66\" y=\"46\" width=\"8\" height=\"8\"/><rect x=\"26\" y="
  "\"54\" width=\"48\" height=\"8\"/><rect x=\"34\" y=\"62\" width=\"8\" height=\""
  "8\"/><rect x=\"58\" y=\"62\" width=\"8\" height=\"8\"/></g></g><rect x=\".6\""
  " y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" str"
  "oke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "islands", "1.0", "Islands",
  "apps",
  "Maps of places that are not there",
  "Every number is an island, or a few, with mountains, woods, beache"
  "s and rivers of snow. N draws the next one. Higher and lower move "
  "the sea, L turns the light, and S writes down the number of one yo"
  "u like, to come back to it.",
  3, 4590, {
    0x1b, 0xcd, 0x5d, 0x8b, 0x02, 0x35, 0x62, 0x41,
    0x0e, 0x1e, 0xf7, 0x5c, 0xfd, 0x72, 0xa6, 0xcf,
    0x5b, 0xcc, 0xbd, 0xa9, 0x59, 0xfe, 0xa1, 0x34,
    0x5f, 0x27, 0xf1, 0x1f, 0x1b, 0xdb, 0x11, 0xef,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#3a9ac8\"/><stop offset=\"1\" sto"
  "p-color=\"#1f5a4a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M22 60Q26 40 40 44T62 34T80 56Q76 72 56"
  " 70T22 60Z\" fill=\"#f0dca0\"/><path d=\"M30 58Q34 46 44 50T62 42T72 5"
  "6Q66 64 54 62T30 58Z\" fill=\"#4fae5a\"/><path d=\"M48 56L56 44L64 57Z"
  "\" fill=\"#fff\" /></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98."
  "800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" st"
  "roke-width=\"1.200\"/></svg>"
},
{ "kaleido", "1.0", "Kaleidoscope",
  "apps",
  "Draw one line, and get twelve",
  "Draw with the mouse, and mirrors all around do the same. Choose ho"
  "w many mirrors there are and how thick the pen is; the color chang"
  "es as you go. U takes the last line back, N clears it, and P lets "
  "it draw by itself.",
  3, 5479, {
    0x7e, 0x77, 0x52, 0x45, 0xcb, 0xb8, 0x22, 0x7e,
    0x30, 0x4e, 0xdf, 0x0a, 0xeb, 0x3f, 0x18, 0x85,
    0x72, 0x07, 0xc6, 0x1b, 0x04, 0x57, 0x46, 0x4f,
    0x09, 0x06, 0x5d, 0xae, 0xd7, 0x35, 0xd6, 0x8f,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#20b8b0\"/><stop offset=\"1\" sto"
  "p-color=\"#6a2fb0\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g transform=\"translate(50 50)\"><g id=\"a\"><path "
  "d=\"M0 -8L9 -28L0 -34L-9 -28Z\" fill=\"#ffd34d\"/><path d=\"M0 8L9 28L0"
  " 34L-9 28Z\" fill=\"#ffd34d\"/></g><g transform=\"rotate(60)\"><path d="
  "\"M0 -8L9 -28L0 -34L-9 -28Z\" fill=\"#fff\" /><path d=\"M0 8L9 28L0 34L"
  "-9 28Z\" fill=\"#fff\" /></g><g transform=\"rotate(120)\"><path d=\"M0 -"
  "8L9 -28L0 -34L-9 -28Z\" fill=\"#ff8ab0\"/><path d=\"M0 8L9 28L0 34L-9 "
  "28Z\" fill=\"#ff8ab0\"/></g></g></g><rect x=\".6\" y=\".6\" width=\"98.800"
  "\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opa"
  "city=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "kitchen", "1.0", "Kitchen",
  "apps",
  "Four timers, and cups into grams",
  "Four timers at once, with names: the eggs, the rice, the oven. Rea"
  "dy ones for a soft egg, pasta and tea. Below, it turns cups and sp"
  "oons of flour, sugar, butter and more into grams, and one oven sca"
  "le into the other.",
  9, 6809, {
    0x5e, 0x73, 0xb6, 0xe9, 0x01, 0x0d, 0x17, 0xd9,
    0x84, 0x34, 0x59, 0x36, 0xe0, 0xbf, 0x5f, 0x30,
    0xb5, 0x17, 0x36, 0xe2, 0x29, 0x16, 0x4c, 0x99,
    0xe4, 0x85, 0x26, 0xbb, 0x42, 0x26, 0x44, 0x44,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#e8503a\"/><stop offset=\"1\" sto"
  "p-color=\"#f0a03a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M28 44H72L68 74A6 6 0 0 1 62 79H38A6 6 "
  "0 0 1 32 74Z\" fill=\"#fff\" /><path d=\"M20 44H80\" stroke=\"#fff\" stro"
  "ke-width=\"7\" stroke-linecap=\"round\" stroke-linejoin=\"round\" fill=\""
  "none\"/><path d=\"M40 34C36 28 44 26 40 19M50 34C46 28 54 26 50 19M6"
  "0 34C56 28 64 26 60 19\" stroke=\"#fff\" stroke-width=\"7\" stroke-line"
  "cap=\"round\" stroke-linejoin=\"round\" fill=\"none\"/></g><rect x=\".6\" "
  "y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stro"
  "ke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "knight", "1.0", "Knight",
  "games",
  "One horse, every square, and only once",
  "The knight's tour. Move as a knight does in chess and stand on eve"
  "ry square exactly once. The small numbers say how many ways lead o"
  "n from there, and the old advice is to go where there are fewest. "
  "S changes the board, U takes a move back.",
  1, 4877, {
    0x03, 0xd8, 0x55, 0x02, 0x3e, 0x3f, 0xbf, 0x7f,
    0xf8, 0x4d, 0xf8, 0x05, 0xe4, 0x76, 0xc6, 0xd1,
    0x52, 0xc0, 0xda, 0x90, 0xfd, 0x85, 0x15, 0x59,
    0x08, 0x74, 0x00, 0x42, 0x79, 0xde, 0x83, 0xaa,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#7a6a5a\"/><stop offset=\"1\" sto"
  "p-color=\"#332a24\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M34 78H70L66 66C70 46 64 28 46 24L44 18"
  "L38 26C30 32 26 42 27 48L34 52L44 46C45 54 38 60 40 68Z\" fill=\"#ff"
  "f\" /><path d=\"M68 24L78 24L78 34\" stroke=\"#ffd34d\" stroke-width=\"5"
  "\" fill=\"none\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/></g>"
  "<rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fil"
  "l=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/>"
  "</svg>"
},
{ "lander", "1.0", "Lander",
  "games",
  "Down gently, with what fuel there is",
  "Set the ship down on one of the flat places. Left and Right tilt i"
  "t, Up burns, and the moon pulls all the time. Slowly, and upright:"
  " the numbers turn green when it is good enough. Narrow places are "
  "worth more, and the fuel has to last for all of them.",
  0, 7658, {
    0xed, 0x7b, 0xaf, 0x7a, 0x07, 0xce, 0xb7, 0xed,
    0x46, 0xb0, 0xb6, 0xbf, 0xec, 0x64, 0xb9, 0x1f,
    0x5a, 0xc9, 0x50, 0x9a, 0xe5, 0x25, 0xbe, 0xad,
    0xe8, 0xeb, 0xd0, 0x68, 0x9b, 0xdd, 0xe1, 0xad,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#5a6a9a\"/><stop offset=\"1\" sto"
  "p-color=\"#151a35\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M36 30H64L70 54H30Z\" fill=\"#fff\" /><pat"
  "h d=\"M32 56L24 74M68 56L76 74\" stroke=\"#fff\" stroke-width=\"7\" stro"
  "ke-linecap=\"round\" stroke-linejoin=\"round\" fill=\"none\"/><path d=\"M"
  "44 60L50 82L56 60Z\" fill=\"#ffb02e\"/><circle cx=\"50\" cy=\"42\" r=\"6\" "
  "fill=\"#5a6a9a\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98."
  "800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" st"
  "roke-width=\"1.200\"/></svg>"
},
{ "ledger", "1.0", "Ledger",
  "apps",
  "What comes in, what goes out, what is left",
  "Type what it was and how much, press Enter, and it is in the book "
  "with today's date: lunch 12.50 goes out, +2000 salary comes in. Th"
  "e bars show where this month's money went. Save as table writes a "
  "file that a spreadsheet can open.",
  7, 8245, {
    0x86, 0x59, 0x73, 0x22, 0x8a, 0x39, 0x3d, 0x87,
    0x00, 0xd6, 0xf7, 0x94, 0x2b, 0x9e, 0x53, 0x01,
    0x08, 0x20, 0x26, 0x1e, 0x45, 0x61, 0x17, 0x9b,
    0x24, 0xd3, 0xe0, 0x1b, 0xbf, 0x7d, 0xf4, 0x1c,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#2f9a6a\"/><stop offset=\"1\" sto"
  "p-color=\"#144a3a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><rect x=\"24\" y=\"20\" width=\"52\" height=\"60\" rx=\"7"
  "\" fill=\"#fff\" /><path d=\"M32 34H50M32 46H46M32 58H52\" stroke=\"#2f9"
  "a6a\" stroke-width=\"5\" stroke-linecap=\"round\"/><path d=\"M66 32V62M7"
  "2 38C70 34 60 34 60 40C60 47 72 45 72 53C72 59 61 59 59 55\" stroke"
  "=\"#144a3a\" stroke-width=\"4\" fill=\"none\" stroke-linecap=\"round\"/></"
  "g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" f"
  "ill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\""
  "/></svg>"
},
{ "life", "2.0", "Life",
  "games",
  "Cells that live, die and move",
  "Conway's Game of Life. Every cell looks at its eight neighbours: w"
  "ith two or three it lives on, with three an empty place comes aliv"
  "e, and otherwise it is empty. Draw with the mouse, then press Run."
  " Space runs and pauses, S goes one step, R scatters cells at rando"
  "m and C clears the board.",
  3, 8720, {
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
{ "lights", "1.0", "Lights Out",
  "games",
  "Press one, and its neighbors change too",
  "Turn all of the lights out. Pressing one changes it and the four b"
  "eside it. The first levels take a few presses and the later ones m"
  "ore, and the number of presses it can be done in is written above."
  " H shows one that has to be pressed.",
  1, 4727, {
    0xf1, 0x06, 0x40, 0x00, 0xac, 0x3d, 0x89, 0xa9,
    0x4c, 0x2c, 0x02, 0x66, 0xb2, 0x4c, 0xeb, 0xf7,
    0x56, 0xf1, 0x91, 0x63, 0x4f, 0xcf, 0x81, 0x58,
    0x3e, 0xb7, 0x51, 0xc8, 0x99, 0x37, 0x93, 0x82,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#ffb52e\"/><stop offset=\"1\" sto"
  "p-color=\"#d96f0a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><circle cx=\"50\" cy=\"42\" r=\"21\" fill=\"#fff\" /><pa"
  "th d=\"M42 68H58M45 77H55\" stroke=\"#fff\" stroke-width=\"7\" stroke-li"
  "necap=\"round\" stroke-linejoin=\"round\" fill=\"none\"/><path d=\"M44 42"
  "L50 50L56 42\" stroke=\"#f0960f\" stroke-width=\"5\" fill=\"none\" stroke"
  "-linecap=\"round\" stroke-linejoin=\"round\"/></g><rect x=\".6\" y=\".6\" "
  "width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#ff"
  "f\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "loan", "1.0", "Loan",
  "apps",
  "What it costs in the end",
  "How much, at what interest, for how many years: it works out the m"
  "onthly payment and what all of it comes to. The picture shows, yea"
  "r by year, how much of what you pay is interest and how much goes "
  "off the loan. Drag along it to look at one year.",
  7, 5924, {
    0x76, 0xa4, 0x82, 0x0a, 0x00, 0x6a, 0x9c, 0x6f,
    0x3a, 0x24, 0xe8, 0x86, 0x24, 0x25, 0x5d, 0x3d,
    0x83, 0xa8, 0xba, 0x72, 0x67, 0x1c, 0x23, 0x16,
    0xef, 0xec, 0xcf, 0xba, 0xb1, 0x01, 0x4b, 0xc4,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#6a7a9a\"/><stop offset=\"1\" sto"
  "p-color=\"#2a3450\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M20 44L50 24L80 44V50H20Z\" fill=\"#fff\" "
  "/><g fill=\"#fff\" ><rect x=\"26\" y=\"54\" width=\"8\" height=\"18\"/><rect"
  " x=\"40\" y=\"54\" width=\"8\" height=\"18\"/><rect x=\"54\" y=\"54\" width=\"8"
  "\" height=\"18\"/><rect x=\"68\" y=\"54\" width=\"8\" height=\"18\"/><rect x="
  "\"20\" y=\"74\" width=\"60\" height=\"6\" rx=\"2\"/></g></g><rect x=\".6\" y=\""
  ".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke="
  "\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "loops", "1.0", "Loops",
  "apps",
  "Sixteen steps, eight sounds, and round again",
  "A step sequencer. Click squares to switch them on, and the line go"
  "es round and plays them: a kick, a snare, two hats, and four lines"
  " of notes. Space stops and starts, the arrow keys change how fast "
  "it goes, and there are four patterns of yours that it keeps.",
  5, 6233, {
    0x09, 0x84, 0xc0, 0x88, 0x0f, 0x07, 0x91, 0xcc,
    0x61, 0x5d, 0xaa, 0xeb, 0x00, 0x7d, 0x11, 0xa5,
    0xae, 0xc2, 0xdc, 0x4e, 0xf9, 0xd3, 0xaf, 0xe8,
    0x54, 0x76, 0xd5, 0x12, 0xf9, 0xe9, 0xe2, 0xf7,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#f2683a\"/><stop offset=\"1\" sto"
  "p-color=\"#7a1f6a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g><rect x=\"20\" y=\"26\" width=\"13\" height=\"13\" rx"
  "=\"4\" fill=\"#fff\" /><rect x=\"36\" y=\"26\" width=\"13\" height=\"13\" rx=\""
  "4\" fill=\"#fff\" fill-opacity=\".3\"/><rect x=\"52\" y=\"26\" width=\"13\" h"
  "eight=\"13\" rx=\"4\" fill=\"#ffd34d\"/><rect x=\"68\" y=\"26\" width=\"13\" h"
  "eight=\"13\" rx=\"4\" fill=\"#fff\" fill-opacity=\".3\"/><rect x=\"20\" y=\"4"
  "4\" width=\"13\" height=\"13\" rx=\"4\" fill=\"#fff\" fill-opacity=\".3\"/><r"
  "ect x=\"36\" y=\"44\" width=\"13\" height=\"13\" rx=\"4\" fill=\"#ffd34d\"/><r"
  "ect x=\"52\" y=\"44\" width=\"13\" height=\"13\" rx=\"4\" fill=\"#fff\" /><rec"
  "t x=\"68\" y=\"44\" width=\"13\" height=\"13\" rx=\"4\" fill=\"#fff\" /><rect "
  "x=\"20\" y=\"62\" width=\"13\" height=\"13\" rx=\"4\" fill=\"#fff\" /><rect x="
  "\"36\" y=\"62\" width=\"13\" height=\"13\" rx=\"4\" fill=\"#fff\" fill-opacity"
  "=\".3\"/><rect x=\"52\" y=\"62\" width=\"13\" height=\"13\" rx=\"4\" fill=\"#ff"
  "f\" fill-opacity=\".3\"/><rect x=\"68\" y=\"62\" width=\"13\" height=\"13\" r"
  "x=\"4\" fill=\"#fff\" /></g></g><rect x=\".6\" y=\".6\" width=\"98.800\" hei"
  "ght=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity="
  "\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "lorem", "1.0", "Lorem",
  "apps",
  "Words for where the words will go",
  "Text to fill a layout with: as many paragraphs, sentences or words"
  " as you need, in old Latin, in plain English about nothing at all,"
  " or in the voice of an office. It counts the words, shows how it l"
  "ooks at the width you choose, and Save puts it into Files.",
  6, 6088, {
    0x69, 0xfb, 0x8e, 0x65, 0xc5, 0x97, 0x47, 0xd9,
    0xaa, 0x88, 0x61, 0x8d, 0xf9, 0x39, 0x4e, 0x0a,
    0x86, 0x80, 0x3b, 0x6a, 0x0e, 0xf9, 0xb2, 0x9d,
    0x77, 0xc7, 0xab, 0x51, 0x77, 0xa1, 0x4b, 0xd8,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#8a6a4a\"/><stop offset=\"1\" sto"
  "p-color=\"#3a2a24\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M26 28H74M26 40H66M26 52H72M26 64H54\" s"
  "troke=\"#fff\" stroke-width=\"7\" stroke-linecap=\"round\" stroke-linejo"
  "in=\"round\" fill=\"none\"/><path d=\"M64 60V74M60 60H68M60 74H68\" stro"
  "ke=\"#ffd34d\" stroke-width=\"4\" stroke-linecap=\"round\"/></g><rect x="
  "\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\""
  " stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "mancala", "1.0", "Mancala",
  "games",
  "Sow the seeds, one in each hollow",
  "Click one of your six hollows, the lower row, and its seeds go one"
  " by one around the board. End in your store on the right and you g"
  "o again; end in an empty hollow of yours and you take what is oppo"
  "site. When a side is empty it is over: most seeds wins.",
  2, 6193, {
    0xb6, 0x12, 0x02, 0x21, 0x01, 0xce, 0xd7, 0xc1,
    0x74, 0xec, 0x47, 0xc9, 0x13, 0x59, 0xd4, 0x29,
    0x17, 0x75, 0x1b, 0x28, 0xaa, 0x16, 0x03, 0xe0,
    0x66, 0x74, 0x15, 0xc7, 0x64, 0x04, 0x8b, 0x29,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#b5763f\"/><stop offset=\"1\" sto"
  "p-color=\"#5e3416\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><rect x=\"16\" y=\"32\" width=\"68\" height=\"36\" rx=\"1"
  "8\" fill=\"#3a1f0c\"/><g fill=\"#ffd9a0\"><circle cx=\"32\" cy=\"46\" r=\"6\""
  "/><circle cx=\"38\" cy=\"56\" r=\"6\"/><circle cx=\"54\" cy=\"44\" r=\"6\"/><c"
  "ircle cx=\"66\" cy=\"50\" r=\"6\"/><circle cx=\"56\" cy=\"57\" r=\"6\"/></g></"
  "g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" f"
  "ill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\""
  "/></svg>"
},
{ "matches", "1.0", "Matches",
  "games",
  "Do not take the last one",
  "Rows of matches lie on the table. Take as many as you like, but fr"
  "om one row only, and whoever has to take the last one loses. Click"
  " the match from which on you want them. There is a way to win ever"
  "y time, if you begin right. Orvix knows it, mostly.",
  2, 4479, {
    0xe2, 0x73, 0x2a, 0x34, 0x87, 0x80, 0x93, 0xef,
    0x08, 0xf0, 0xc5, 0x79, 0x37, 0x1e, 0x6a, 0x55,
    0x8f, 0xd4, 0x8e, 0x5b, 0xdb, 0x86, 0xbc, 0xa3,
    0xaa, 0x93, 0xab, 0x1b, 0xfd, 0xb2, 0x0d, 0x40,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#e8553d\"/><stop offset=\"1\" sto"
  "p-color=\"#8f1f2b\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M30 38V78M50 38V78M70 38V78\" stroke=\"#f"
  "fe2b0\" stroke-width=\"8\" stroke-linecap=\"round\"/><g fill=\"#fff\"><ci"
  "rcle cx=\"30\" cy=\"30\" r=\"8\"/><circle cx=\"50\" cy=\"30\" r=\"8\"/><circle"
  " cx=\"70\" cy=\"30\" r=\"8\"/></g></g><rect x=\".6\" y=\".6\" width=\"98.800\""
  " height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opac"
  "ity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "maze", "1.0", "Maze",
  "games",
  "A way through, and it is never the same",
  "Find the way from the top left to the bottom right. Walk with the "
  "arrow keys or drag the dot; it goes on by itself until there is a "
  "choice. Each maze is larger than the one before. H shows the way f"
  "or a moment.",
  1, 5399, {
    0x4c, 0x6a, 0x40, 0xd3, 0x5f, 0x08, 0x2a, 0x23,
    0x81, 0x67, 0xa8, 0x22, 0xbb, 0x00, 0x73, 0x72,
    0xbb, 0x45, 0x27, 0xd1, 0x36, 0x74, 0x21, 0xb6,
    0x3c, 0x16, 0x0a, 0xde, 0x16, 0x0c, 0x9c, 0x13,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#3fae8f\"/><stop offset=\"1\" sto"
  "p-color=\"#16536b\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M24 24H76V76H24V40H60V60H40\" stroke=\"#f"
  "ff\" stroke-width=\"7\" stroke-linecap=\"round\" stroke-linejoin=\"round"
  "\" fill=\"none\"/><circle cx=\"50\" cy=\"50\" r=\"4\" fill=\"#ffd34d\"/></g><"
  "rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill"
  "=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/><"
  "/svg>"
},
{ "merge", "1.0", "Merge",
  "games",
  "Slide the tiles until one says 2048",
  "The arrow keys, or a flick with the mouse, slide every tile as far"
  " as it goes. Two that are the same become one of twice as much. Af"
  "ter each move there is one tile more, so make room. The game is ke"
  "pt, and goes on where you left it.",
  1, 12912, {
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
{ "metronome", "1.0", "Metronome",
  "apps",
  "It keeps time, so that you can",
  "From 30 to 240 beats a minute, in bars of one to nine, with a stro"
  "nger first beat. Click the pendulum or press Space to start it, th"
  "e wheel or the arrow keys change the speed, and T, pressed in time"
  " a few times, finds it out from you.",
  5, 6540, {
    0xc0, 0x0c, 0xa5, 0xe5, 0xfe, 0x8e, 0x42, 0xc1,
    0x4c, 0x08, 0x2f, 0x54, 0xe0, 0xbb, 0x4c, 0x63,
    0xdd, 0x1c, 0x61, 0xc5, 0x33, 0xdb, 0x7d, 0x2a,
    0x90, 0x37, 0x4f, 0xed, 0x12, 0x54, 0xe9, 0x0c,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#a8683a\"/><stop offset=\"1\" sto"
  "p-color=\"#4a2814\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M38 20H62L74 80H26Z\" fill=\"#fff\" /><pat"
  "h d=\"M50 66L66 30\" stroke=\"#a8683a\" stroke-width=\"5\" stroke-lineca"
  "p=\"round\"/><circle cx=\"60\" cy=\"43\" r=\"6\" fill=\"#e0503a\"/><rect x=\""
  "30\" y=\"66\" width=\"40\" height=\"8\" rx=\"2\" fill=\"#a8683a\"/></g><rect "
  "x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"non"
  "e\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "mines", "1.0", "Mines",
  "games",
  "Find them all, step on none",
  "A number says how many mines are in the eight squares around it. W"
  "ork out where they are, and step on everything else. The first ste"
  "p is always safe. Press Flag, or F, to mark where one must be; ste"
  "pping on a number with all of its flags opens the rest around it. "
  "Your best times are kept.",
  1, 13304, {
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
{ "minigolf", "1.0", "Mini Golf",
  "games",
  "Nine holes, and walls to play over",
  "Drag back from the ball and let go: the further, the harder, and t"
  "he line shows the way it will take. Walls bounce it, sand slows it"
  ", and water costs a stroke and brings it back. Nine holes, and the"
  " fewest strokes win. R plays the round again.",
  0, 7877, {
    0x51, 0x2c, 0x91, 0xf1, 0x59, 0x71, 0x29, 0xb3,
    0x05, 0xbe, 0xb8, 0x28, 0xa1, 0xeb, 0xef, 0x70,
    0x0a, 0x26, 0x0c, 0x53, 0xc1, 0xd7, 0x67, 0x7f,
    0xfe, 0x9b, 0xcd, 0x70, 0x2c, 0x8c, 0xe6, 0x53,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#4fbf6a\"/><stop offset=\"1\" sto"
  "p-color=\"#14604a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M54 22V72\" stroke=\"#fff\" stroke-width=\""
  "7\" stroke-linecap=\"round\" stroke-linejoin=\"round\" fill=\"none\"/><pa"
  "th d=\"M54 22L78 32L54 42Z\" fill=\"#ff5d4d\"/><ellipse cx=\"54\" cy=\"74"
  "\" rx=\"14\" ry=\"5\" fill=\"#0d3a2a\"/><circle cx=\"28\" cy=\"70\" r=\"8\" fil"
  "l=\"#fff\" /></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" "
  "rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-"
  "width=\"1.200\"/></svg>"
},
{ "moles", "1.0", "Moles",
  "games",
  "They come up, and you send them back",
  "Nine holes, and a mole in one of them, and then in more. Click it "
  "before it is gone, or use the number keys, which lie the same way "
  "as the holes. The one with the flower is a friend: leave it alone."
  " Forty-five seconds.",
  0, 6246, {
    0xaa, 0x35, 0x4f, 0x2e, 0xb3, 0x48, 0x7c, 0x6a,
    0xa0, 0xf8, 0xf3, 0x53, 0xc1, 0xe8, 0x3c, 0x6e,
    0xfc, 0xf6, 0xad, 0x5b, 0x0e, 0x75, 0x67, 0x62,
    0xcf, 0x47, 0x1b, 0xf4, 0x31, 0xa9, 0x23, 0x5c,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#8a5a2f\"/><stop offset=\"1\" sto"
  "p-color=\"#3a5f1f\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><ellipse cx=\"50\" cy=\"70\" rx=\"30\" ry=\"10\" fill=\"#"
  "3a2410\"/><path d=\"M32 70V48A18 18 0 0 1 68 48V70Q50 78 32 70Z\" fil"
  "l=\"#fff\" /><circle cx=\"43\" cy=\"46\" r=\"3.500\" fill=\"#3a2410\"/><circ"
  "le cx=\"57\" cy=\"46\" r=\"3.500\" fill=\"#3a2410\"/><ellipse cx=\"50\" cy=\""
  "55\" rx=\"5\" ry=\"4\" fill=\"#ff8a9a\"/></g><rect x=\".6\" y=\".6\" width=\"9"
  "8.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" strok"
  "e-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "mood", "1.0", "Mood",
  "apps",
  "One color a day, and a word about it",
  "How was today? Pick one of five faces and write a few words if you"
  " like. The year is there as a field of colored squares, and you ca"
  "n click any day to read what you wrote. Nobody else sees it: it st"
  "ays on this machine.",
  9, 6729, {
    0xb7, 0xa7, 0x7c, 0x97, 0x1a, 0x31, 0xb5, 0x2b,
    0x25, 0xda, 0x29, 0x13, 0x73, 0x89, 0x8b, 0xfa,
    0x14, 0xcf, 0x31, 0x26, 0xf0, 0x85, 0x2d, 0x65,
    0x29, 0xfc, 0x6a, 0x6d, 0x3f, 0x54, 0xec, 0xae,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#f0b03a\"/><stop offset=\"1\" sto"
  "p-color=\"#f0608a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><circle cx=\"50\" cy=\"50\" r=\"30\" fill=\"#fff\" /><g "
  "fill=\"#f0608a\"><circle cx=\"40\" cy=\"44\" r=\"4.500\"/><circle cx=\"60\" "
  "cy=\"44\" r=\"4.500\"/></g><path d=\"M37 57C42 66 58 66 63 57\" stroke=\""
  "#f0608a\" stroke-width=\"5\" fill=\"none\" stroke-linecap=\"round\"/></g>"
  "<rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fil"
  "l=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/>"
  "</svg>"
},
{ "moon", "1.0", "Moon",
  "apps",
  "Tonight's moon, and the next full one",
  "How the moon looks tonight: how much of it is lit, how old it is, "
  "and when it will be full and new. Left and Right turn the days, an"
  "d below is the whole month. South turns it over, as it is seen fro"
  "m the other half of the Earth.",
  9, 6765, {
    0x53, 0xa6, 0x33, 0xd1, 0x76, 0x43, 0x5e, 0xe8,
    0x95, 0x51, 0x6e, 0x13, 0x68, 0x5c, 0x43, 0x37,
    0x88, 0x4f, 0xee, 0x36, 0x66, 0xdf, 0xfd, 0x45,
    0xef, 0x30, 0x9f, 0xad, 0x97, 0x81, 0x88, 0x14,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#1a1f3a\"/><stop offset=\"1\" sto"
  "p-color=\"#05060f\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><circle cx=\"50\" cy=\"50\" r=\"29\" fill=\"#f2ecd2\"/><"
  "path d=\"M50 21A29 29 0 0 1 50 79A20 29 0 0 0 50 21Z\" fill=\"#05060f"
  "\" fill-opacity=\".72\"/><g fill=\"#cfc7a6\"><circle cx=\"38\" cy=\"42\" r="
  "\"5\"/><circle cx=\"44\" cy=\"60\" r=\"7\"/><circle cx=\"34\" cy=\"55\" r=\"3\"/"
  "></g></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28"
  ".400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width="
  "\"1.200\"/></svg>"
},
{ "morse", "1.0", "Morse",
  "apps",
  "Dots and dashes, both ways",
  "Type, and hear it in Morse, as slowly as you like. Or turn it arou"
  "nd: tap with the key that is drawn there, short and long, and see "
  "which letters come of it. Practice plays a letter and waits until "
  "you know it.",
  8, 7512, {
    0xf4, 0x81, 0xe5, 0x62, 0xe8, 0x72, 0x3c, 0x7b,
    0x28, 0xa9, 0xfa, 0x93, 0xc7, 0x75, 0xbd, 0xb0,
    0x83, 0x11, 0x80, 0x4a, 0x48, 0xe5, 0x17, 0x50,
    0x70, 0x80, 0x68, 0x34, 0x91, 0x3a, 0xdf, 0x2e,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#3a4a5a\"/><stop offset=\"1\" sto"
  "p-color=\"#141c26\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g fill=\"#fff\" ><circle cx=\"28\" cy=\"36\" r=\"6\"/><"
  "rect x=\"40\" y=\"30\" width=\"32\" height=\"12\" rx=\"6\"/><rect x=\"22\" y=\""
  "58\" width=\"32\" height=\"12\" rx=\"6\" fill=\"#ffd34d\"/><circle cx=\"66\" "
  "cy=\"64\" r=\"6\" fill=\"#ffd34d\"/></g></g><rect x=\".6\" y=\".6\" width=\"9"
  "8.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" strok"
  "e-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "muddle", "1.0", "Muddle",
  "games",
  "Put the letters back in order",
  "The letters of a word have been muddled. Type them in order, or cl"
  "ick them, and you have a minute and a half for as many words as yo"
  "u can. Space muddles them again, Backspace takes one back, and Ent"
  "er gives the word up for a few seconds.",
  1, 6305, {
    0xf6, 0x41, 0xf5, 0xe5, 0x8b, 0x04, 0xe4, 0x27,
    0xdb, 0x9e, 0xda, 0xba, 0x68, 0xd9, 0xc1, 0xac,
    0x2a, 0x0e, 0xde, 0xb5, 0x70, 0xc0, 0x30, 0x48,
    0x51, 0xa6, 0xaa, 0xaa, 0x63, 0xd8, 0xcd, 0x22,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#f0823d\"/><stop offset=\"1\" sto"
  "p-color=\"#a82f5a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g fill=\"#fff\" ><rect x=\"18\" y=\"32\" width=\"19\" h"
  "eight=\"22\" rx=\"4\" transform=\"rotate(-9 27 43)\"/><rect x=\"41\" y=\"44"
  "\" width=\"19\" height=\"22\" rx=\"4\" transform=\"rotate(7 50 55)\"/><rect"
  " x=\"64\" y=\"34\" width=\"19\" height=\"22\" rx=\"4\" transform=\"rotate(-5 "
  "73 45)\"/></g><path d=\"M30 74H70\" stroke=\"#fff\" stroke-width=\"7\" st"
  "roke-linecap=\"round\" stroke-linejoin=\"round\" fill=\"none\"/></g><rec"
  "t x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"n"
  "one\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></sv"
  "g>"
},
{ "nonogram", "1.0", "Nonogram",
  "games",
  "Paint by numbers, until it is a picture",
  "The numbers say how many squares in a row are painted, in that ord"
  "er, with a gap between. Click paints a square, a second click mark"
  "s it as empty, a third clears it; drag to do several. Twelve pictu"
  "res to find, and after them as many patterns as you like.",
  1, 5265, {
    0x06, 0x18, 0xa6, 0x89, 0x8f, 0xfe, 0x63, 0xde,
    0x6c, 0x22, 0x23, 0x32, 0x3f, 0x2e, 0xba, 0xec,
    0x34, 0x86, 0x1d, 0x61, 0x5d, 0xf7, 0xd3, 0xc0,
    0xad, 0x38, 0x23, 0x16, 0x08, 0x16, 0x24, 0x76,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#5a6a7a\"/><stop offset=\"1\" sto"
  "p-color=\"#26303c\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g fill=\"#fff\" ><rect x=\"26\" y=\"26\" width=\"14\" h"
  "eight=\"14\" rx=\"2\"/><rect x=\"60\" y=\"26\" width=\"14\" height=\"14\" rx=\""
  "2\"/><rect x=\"26\" y=\"43\" width=\"14\" height=\"14\" rx=\"2\"/><rect x=\"43"
  "\" y=\"43\" width=\"14\" height=\"14\" rx=\"2\"/><rect x=\"60\" y=\"43\" width="
  "\"14\" height=\"14\" rx=\"2\"/><rect x=\"43\" y=\"60\" width=\"14\" height=\"14"
  "\" rx=\"2\"/></g></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.80"
  "0\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stro"
  "ke-width=\"1.200\"/></svg>"
},
{ "noughts", "1.0", "Noughts",
  "games",
  "Noughts and crosses, by yourself or for two",
  "Three in a row wins. Click a square or press its number. T changes"
  " who you play: Orvix, which can be beaten, Orvix, which cannot, or"
  " somebody beside you. The count of who won stays until you close i"
  "t. N begins again.",
  2, 4315, {
    0x41, 0xb8, 0x2c, 0x17, 0x6f, 0xb9, 0x52, 0xc2,
    0x38, 0xd4, 0x3c, 0xe5, 0x54, 0xe3, 0x2d, 0xd0,
    0x29, 0x8b, 0x1a, 0xe4, 0x83, 0x1e, 0x22, 0x47,
    0x98, 0x64, 0x03, 0x53, 0x1f, 0xf8, 0x75, 0x96,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#f0a13d\"/><stop offset=\"1\" sto"
  "p-color=\"#c95a1f\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M28 26L46 44M46 26L28 44\" stroke=\"#fff\""
  " stroke-width=\"7\" stroke-linecap=\"round\" stroke-linejoin=\"round\" f"
  "ill=\"none\" /><circle cx=\"64\" cy=\"64\" r=\"13\" stroke=\"#fff\" stroke-w"
  "idth=\"7\" stroke-linecap=\"round\" stroke-linejoin=\"round\" fill=\"none"
  "\" /></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28."
  "400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\""
  "1.200\"/></svg>"
},
{ "oracle", "1.0", "Oracle",
  "apps",
  "Ask it anything that has a yes or a no",
  "Think of a question, one that can be answered with yes or no, and "
  "click the ball. It always has an answer. Whether it is the right o"
  "ne is another question, and you can ask that as well.",
  3, 5710, {
    0xdf, 0xfd, 0x5c, 0x8b, 0x10, 0xb3, 0xe6, 0x90,
    0xe8, 0xba, 0x2c, 0xed, 0xa7, 0xb5, 0x44, 0x9f,
    0x0b, 0xbb, 0x1e, 0x02, 0xc6, 0xb9, 0xf5, 0x31,
    0xce, 0x0d, 0x03, 0xc4, 0x0c, 0xb5, 0x20, 0xb1,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#2a2a34\"/><stop offset=\"1\" sto"
  "p-color=\"#08080c\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><circle cx=\"50\" cy=\"50\" r=\"31\" fill=\"#1a1a22\" st"
  "roke=\"#fff\" stroke-opacity=\".25\" stroke-width=\"3\"/><circle cx=\"50\""
  " cy=\"50\" r=\"17\" fill=\"#2f4fd0\"/><path d=\"M50 40L59 56H41Z\" fill=\"#"
  "fff\" /></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\""
  "28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-widt"
  "h=\"1.200\"/></svg>"
},
{ "orbits", "1.0", "Orbits",
  "apps",
  "Throw planets at a sun",
  "Press the button, drag, and let go: a planet flies off that way, a"
  "nd the sun does the rest. Some go round for ever, some fall in, so"
  "me are never seen again. They pull each other too. 2 gives you a s"
  "econd sun, and then it is much harder to stay.",
  3, 5789, {
    0x96, 0x18, 0x57, 0x77, 0xa5, 0xec, 0xb7, 0xf9,
    0x9e, 0x2b, 0x1f, 0xfc, 0x07, 0xc2, 0x23, 0xa9,
    0x94, 0x1c, 0xd0, 0xf6, 0x29, 0xae, 0x52, 0x20,
    0x61, 0x54, 0x90, 0x2a, 0x37, 0x19, 0x15, 0x7a,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#f0962e\"/><stop offset=\"1\" sto"
  "p-color=\"#2a1a4a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><ellipse cx=\"50\" cy=\"50\" rx=\"34\" ry=\"15\" stroke="
  "\"#fff\" stroke-opacity=\".6\" stroke-width=\"4\" fill=\"none\" transform="
  "\"rotate(-20 50 50)\"/><circle cx=\"50\" cy=\"50\" r=\"13\" fill=\"#ffd34d\""
  "/><circle cx=\"80\" cy=\"37\" r=\"7\" fill=\"#6ac0ff\"/></g><rect x=\".6\" y"
  "=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" strok"
  "e=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "paddle", "1.0", "Paddle",
  "games",
  "The first game there was, more or less",
  "Two bats and a ball. You are on the left: arrow keys, W and S, or "
  "drag the mouse. Orvix is on the right and gets better as you do. T"
  " lets a friend have the right side, with the arrow keys, while you"
  " use W and S. Eleven points win.",
  0, 4996, {
    0x6b, 0xe5, 0xd2, 0x05, 0x0d, 0x41, 0xbb, 0x1a,
    0xcb, 0x09, 0x69, 0xd2, 0x5e, 0xfb, 0xb7, 0xaf,
    0x9e, 0x9e, 0x96, 0x94, 0x20, 0x09, 0xca, 0xdc,
    0x8f, 0x3e, 0xa0, 0xec, 0x89, 0xbc, 0xf1, 0x9a,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#34343e\"/><stop offset=\"1\" sto"
  "p-color=\"#0e0e14\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><rect x=\"20\" y=\"30\" width=\"8\" height=\"30\" rx=\"4\""
  " fill=\"#fff\" /><rect x=\"72\" y=\"42\" width=\"8\" height=\"30\" rx=\"4\" fi"
  "ll=\"#fff\" /><circle cx=\"54\" cy=\"46\" r=\"7\" fill=\"#ffd34d\"/><path d="
  "\"M50 20V80\" stroke=\"#fff\" stroke-opacity=\".3\" stroke-width=\"4\" str"
  "oke-dasharray=\"6 8\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height"
  "=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".2"
  "2\" stroke-width=\"1.200\"/></svg>"
},
{ "pairs", "1.0", "Pairs",
  "games",
  "Turn two over. Remember them.",
  "Eighteen pairs lie face down. Turn two over: if they are the same "
  "they stay open, and if not, remember where they were. The fewer tu"
  "rns, the better, and the best is kept. S changes how many there ar"
  "e, and N lays them out again.",
  2, 6857, {
    0x97, 0x61, 0x6f, 0x57, 0xa3, 0x22, 0x3c, 0x6c,
    0x44, 0xcc, 0x19, 0x0c, 0x86, 0xd1, 0x5f, 0xe4,
    0xaf, 0xfd, 0x55, 0xe8, 0xcf, 0xb5, 0xc6, 0xbf,
    0x0c, 0xd3, 0x10, 0xee, 0x4f, 0xf7, 0x21, 0x9d,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#9a5cf0\"/><stop offset=\"1\" sto"
  "p-color=\"#4a1fa8\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><rect x=\"20\" y=\"30\" width=\"28\" height=\"40\" rx=\"6"
  "\" fill=\"#fff\" fill-opacity=\".45\"/><rect x=\"52\" y=\"30\" width=\"28\" h"
  "eight=\"40\" rx=\"6\" fill=\"#fff\" /><path d=\"M66 42L69 48L76 49L71 54L"
  "72 61L66 57L60 61L61 54L56 49L63 48Z\" fill=\"#7a3fd8\"/></g><rect x="
  "\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\""
  " stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "parking", "1.0", "Parking",
  "games",
  "Let the red car out",
  "The red car wants out on the right, and the others stand in its wa"
  "y. Each goes only forward and back. Drag them, or click one and us"
  "e the arrow keys. Every level is made here and has been solved bef"
  "ore you see it: the number says in how few moves.",
  1, 7332, {
    0x48, 0x82, 0x87, 0x87, 0xb4, 0xed, 0x7e, 0x77,
    0x20, 0x9d, 0xd5, 0x4b, 0x1e, 0xd6, 0xb7, 0x1c,
    0x2f, 0xc2, 0x12, 0x47, 0x7f, 0x68, 0xe3, 0x02,
    0xc1, 0x53, 0x26, 0x77, 0x7a, 0x1a, 0x93, 0x33,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#e84d4d\"/><stop offset=\"1\" sto"
  "p-color=\"#5a1f2f\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><rect x=\"18\" y=\"40\" width=\"42\" height=\"20\" rx=\"7"
  "\" fill=\"#fff\" /><rect x=\"26\" y=\"44\" width=\"18\" height=\"12\" rx=\"3\" "
  "fill=\"#b03030\"/><path d=\"M66 50H82M75 42L83 50L75 58\" stroke=\"#ffd"
  "34d\" stroke-width=\"6\" stroke-linecap=\"round\" stroke-linejoin=\"roun"
  "d\" fill=\"none\"/><path d=\"M18 26H60M18 74H60\" stroke=\"#fff\" stroke-"
  "width=\"7\" stroke-linecap=\"round\" stroke-linejoin=\"round\" fill=\"non"
  "e\" stroke-opacity=\".4\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" hei"
  "ght=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity="
  "\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "passwords", "1.0", "Passwords",
  "apps",
  "Long ones, made up on the spot",
  "Makes a password out of letters, digits and signs, or out of ordin"
  "ary words, which are easier to remember and just as good if there "
  "are enough of them. It says how long somebody would have to guess."
  " It keeps none of them, and it cannot send them anywhere.",
  7, 7300, {
    0xd0, 0xf1, 0x0c, 0x76, 0x5a, 0xba, 0x2b, 0x50,
    0xb9, 0xfc, 0xda, 0x97, 0x4e, 0x42, 0xdc, 0xac,
    0x09, 0x33, 0x36, 0x1d, 0x13, 0x69, 0x82, 0xa1,
    0x63, 0x94, 0xfa, 0x58, 0xe2, 0x6c, 0xad, 0x2a,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#3a3a4a\"/><stop offset=\"1\" sto"
  "p-color=\"#0f0f1a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><rect x=\"26\" y=\"44\" width=\"48\" height=\"36\" rx=\"8"
  "\" fill=\"#fff\" /><path d=\"M36 44V34A14 14 0 0 1 64 34V44\" stroke=\"#"
  "fff\" stroke-width=\"7\" stroke-linecap=\"round\" stroke-linejoin=\"roun"
  "d\" fill=\"none\"/><circle cx=\"50\" cy=\"59\" r=\"5\" fill=\"#3a3a4a\"/><pat"
  "h d=\"M50 61V69\" stroke=\"#3a3a4a\" stroke-width=\"5\" stroke-linecap=\""
  "round\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx="
  "\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-wid"
  "th=\"1.200\"/></svg>"
},
{ "pegs", "1.0", "Pegs",
  "games",
  "Jump until only one is left",
  "Peg solitaire. A peg jumps over another into the empty hole behind"
  " it, and the one it jumped over is taken off. Click a peg and then"
  " the hole. One left is good, and one in the middle is perfect. S c"
  "hanges the board, U takes a jump back.",
  2, 4600, {
    0x37, 0xe6, 0xa9, 0xa5, 0x00, 0xe0, 0x4b, 0x3e,
    0xca, 0x7a, 0x5c, 0x9b, 0xe7, 0x85, 0x9c, 0xa8,
    0x1d, 0xd7, 0x3f, 0xd7, 0xee, 0x62, 0x30, 0x43,
    0xb9, 0x02, 0x6e, 0x70, 0x34, 0x29, 0x44, 0xdf,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#c98a45\"/><stop offset=\"1\" sto"
  "p-color=\"#6d3d14\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><circle cx=\"50\" cy=\"50\" r=\"32\" fill=\"#4a2a0e\"/><"
  "g fill=\"#ffd9a0\"><circle cx=\"50\" cy=\"28\" r=\"6\"/><circle cx=\"34\" cy"
  "=\"50\" r=\"6\"/><circle cx=\"66\" cy=\"50\" r=\"6\"/><circle cx=\"50\" cy=\"72"
  "\" r=\"6\"/><circle cx=\"34\" cy=\"34\" r=\"5\"/><circle cx=\"66\" cy=\"34\" r="
  "\"5\"/><circle cx=\"34\" cy=\"66\" r=\"5\"/><circle cx=\"66\" cy=\"66\" r=\"5\"/"
  "></g><circle cx=\"50\" cy=\"50\" r=\"5\" fill=\"#2a1606\"/></g><rect x=\".6"
  "\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" st"
  "roke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "pendulum", "1.0", "Pendulum",
  "apps",
  "Two of them, and nobody can say where",
  "A pendulum that hangs from another one. It follows simple rules, a"
  "nd still nobody can say where it will be in a minute: M hangs up f"
  "ive of them that begin almost the same, and see how long that last"
  "s. Drag the lower one to begin somewhere else.",
  3, 7017, {
    0x41, 0x65, 0x89, 0xad, 0x2b, 0x9f, 0xe0, 0xc1,
    0xf4, 0x64, 0x42, 0x04, 0x56, 0x27, 0xec, 0xf1,
    0x88, 0x1c, 0x75, 0xc9, 0xf5, 0x99, 0x74, 0x85,
    0x70, 0xa7, 0xfe, 0x93, 0x89, 0x8c, 0xc2, 0x7e,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#2f3a5a\"/><stop offset=\"1\" sto"
  "p-color=\"#11131f\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M50 18L36 46L62 70\" stroke=\"#fff\" strok"
  "e-width=\"7\" stroke-linecap=\"round\" stroke-linejoin=\"round\" fill=\"n"
  "one\"/><circle cx=\"50\" cy=\"18\" r=\"4\" fill=\"#fff\" /><circle cx=\"36\" "
  "cy=\"46\" r=\"8\" fill=\"#ffd34d\"/><circle cx=\"62\" cy=\"70\" r=\"10\" fill="
  "\"#ff6a8a\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" "
  "rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-"
  "width=\"1.200\"/></svg>"
},
{ "piano", "1.0", "Piano",
  "apps",
  "Two octaves, played with the keyboard",
  "The keys A to L are the white ones and the row above has the black"
  " ones; or play with the mouse, and slide. Five kinds of sound. Rec"
  "ord keeps what you play, and Play plays it back at the same speed."
  " The arrow keys go up and down an octave.",
  5, 6191, {
    0x56, 0x0b, 0x02, 0x2e, 0x64, 0xf6, 0x0e, 0xe0,
    0xc2, 0x7f, 0x9d, 0x73, 0x95, 0x77, 0x47, 0x16,
    0xab, 0x49, 0x3a, 0xc8, 0x9f, 0xb7, 0xec, 0x2a,
    0x3b, 0xb5, 0x56, 0x81, 0xba, 0x39, 0x66, 0x80,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#f4f4f8\"/><stop offset=\"1\" sto"
  "p-color=\"#b8bccc\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><rect x=\"20\" y=\"28\" width=\"60\" height=\"44\" rx=\"6"
  "\" fill=\"#22242e\"/><g fill=\"#fff\" ><rect x=\"24\" y=\"32\" width=\"12\" h"
  "eight=\"36\" rx=\"2\"/><rect x=\"38\" y=\"32\" width=\"11\" height=\"36\" rx=\""
  "2\"/><rect x=\"51\" y=\"32\" width=\"11\" height=\"36\" rx=\"2\"/><rect x=\"64"
  "\" y=\"32\" width=\"12\" height=\"36\" rx=\"2\"/></g><g fill=\"#22242e\"><rec"
  "t x=\"32\" y=\"32\" width=\"8\" height=\"21\"/><rect x=\"46\" y=\"32\" width=\""
  "8\" height=\"21\"/><rect x=\"59\" y=\"32\" width=\"8\" height=\"21\"/></g></g"
  "><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fi"
  "ll=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/"
  "></svg>"
},
{ "pipes", "1.0", "Pipes",
  "games",
  "Turn them until the water gets everywhere",
  "Every piece is part of one net, and somebody has turned them all. "
  "Click a piece to turn it, until the water from the middle reaches "
  "every end and nothing runs out. S makes the net larger, N makes an"
  "other.",
  1, 4878, {
    0xd8, 0x5f, 0x23, 0xb2, 0x88, 0x6c, 0xad, 0x8c,
    0xb2, 0x62, 0xdf, 0x0b, 0xff, 0xea, 0x9d, 0xba,
    0x06, 0x8f, 0xaf, 0xa3, 0x80, 0x98, 0x48, 0xfd,
    0x5c, 0xa0, 0xb8, 0xc3, 0x84, 0x0c, 0x89, 0x30,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#3aa0d8\"/><stop offset=\"1\" sto"
  "p-color=\"#1c4f8f\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M18 36H42Q50 36 50 44V58Q50 66 58 66H82"
  "\" stroke=\"#fff\" stroke-width=\"16\" fill=\"none\"/><path d=\"M18 36H42Q"
  "50 36 50 44V58Q50 66 58 66H82\" stroke=\"#3a8fd8\" stroke-width=\"7\" f"
  "ill=\"none\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\""
  " rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke"
  "-width=\"1.200\"/></svg>"
},
{ "pixels", "1.0", "Pixels",
  "apps",
  "Small pictures, one square at a time",
  "For icons and sprites: 16 by 16 or 32 by 32, with sixteen colors, "
  "a pen, a bucket, an eraser and a mirror that draws the other half "
  "for you. The preview shows it at its real size. Your picture is ke"
  "pt, and Export writes it as a BMP into Files, Apps, Pixels.",
  4, 5050, {
    0x07, 0xcc, 0xbb, 0x4a, 0x4c, 0xe8, 0xa3, 0xd9,
    0x16, 0x4c, 0x73, 0xeb, 0x0c, 0x3a, 0xaf, 0x53,
    0x4b, 0x54, 0xc9, 0x8c, 0xba, 0x13, 0x92, 0xf8,
    0x86, 0x35, 0x52, 0x32, 0x38, 0x81, 0x9b, 0xb9,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#f06a8a\"/><stop offset=\"1\" sto"
  "p-color=\"#6a3ff0\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g><rect x=\"24\" y=\"24\" width=\"16\" height=\"16\" rx"
  "=\"3\" fill=\"#fff\" /><rect x=\"42\" y=\"24\" width=\"16\" height=\"16\" rx=\""
  "3\" fill=\"#ffd34d\"/><rect x=\"60\" y=\"24\" width=\"16\" height=\"16\" rx=\""
  "3\" fill=\"#fff\" /><rect x=\"24\" y=\"42\" width=\"16\" height=\"16\" rx=\"3\""
  " fill=\"#ffd34d\"/><rect x=\"42\" y=\"42\" width=\"16\" height=\"16\" rx=\"3\""
  " fill=\"#fff\" /><rect x=\"60\" y=\"42\" width=\"16\" height=\"16\" rx=\"3\" f"
  "ill=\"#7df0ff\"/><rect x=\"24\" y=\"60\" width=\"16\" height=\"16\" rx=\"3\" f"
  "ill=\"#fff\" /><rect x=\"42\" y=\"60\" width=\"16\" height=\"16\" rx=\"3\" fil"
  "l=\"#7df0ff\"/><rect x=\"60\" y=\"60\" width=\"16\" height=\"16\" rx=\"3\" fil"
  "l=\"#fff\" /></g></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.8"
  "00\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" str"
  "oke-width=\"1.200\"/></svg>"
},
{ "plants", "1.0", "Plants",
  "apps",
  "Ferns and trees that grow from a word",
  "A plant begins as one letter. Every letter is replaced by a few ot"
  "hers, again and again, and what comes out is read as a drawing: go"
  " on, turn left, turn right, branch off. Eight kinds of plants, and"
  " each one is a little different. N plants another.",
  3, 6076, {
    0x97, 0x23, 0x69, 0x93, 0xd2, 0x99, 0x76, 0x8e,
    0xbf, 0x2c, 0x6c, 0xa1, 0xd4, 0x19, 0x1f, 0xc7,
    0xaf, 0x28, 0x95, 0xd5, 0x3c, 0xd9, 0xe2, 0x9b,
    0x08, 0xb7, 0xc4, 0xc5, 0x2e, 0x12, 0x11, 0xe9,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#7ac05a\"/><stop offset=\"1\" sto"
  "p-color=\"#2a6a3a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M50 82V34M50 60L34 46M50 60L66 46M50 46"
  "L40 34M50 46L60 34M50 34L46 22M50 34L54 22\" stroke=\"#fff\" stroke-w"
  "idth=\"5\" stroke-linecap=\"round\" fill=\"none\"/><circle cx=\"34\" cy=\"4"
  "5\" r=\"5\" fill=\"#ffd34d\"/><circle cx=\"66\" cy=\"45\" r=\"5\" fill=\"#ffd3"
  "4d\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28"
  ".400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width="
  "\"1.200\"/></svg>"
},
{ "plot", "1.0", "Plot",
  "apps",
  "Draw the curve of a formula",
  "Type a formula with x in it, like sin(x)*x/3 or x^2-4, and its cur"
  "ve is there. Three of them at once, in three colors. Drag the pict"
  "ure to move it and turn the wheel to come closer; the point under "
  "the mouse is written below. It knows sin cos tan sqrt abs exp ln, "
  "pi and e.",
  8, 9185, {
    0x13, 0x61, 0x66, 0x41, 0x3d, 0xfe, 0xd5, 0xa3,
    0x1a, 0xb7, 0xb7, 0x3a, 0x3c, 0x36, 0x70, 0xad,
    0x59, 0x31, 0x2c, 0xb2, 0xb3, 0x3b, 0x5d, 0xce,
    0x0a, 0x3d, 0x34, 0x88, 0xab, 0x03, 0xf8, 0x6a,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#2a6af0\"/><stop offset=\"1\" sto"
  "p-color=\"#0f2a7a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M24 20V76H80\" stroke=\"#fff\" stroke-widt"
  "h=\"7\" stroke-linecap=\"round\" stroke-linejoin=\"round\" fill=\"none\"/>"
  "<path d=\"M26 62C36 62 38 28 48 28C58 28 58 60 66 60C72 60 74 44 78"
  " 36\" stroke=\"#ffd34d\" stroke-width=\"6\" fill=\"none\" stroke-linecap="
  "\"round\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx"
  "=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-wi"
  "dth=\"1.200\"/></svg>"
},
{ "poker", "1.0", "Draw Poker",
  "games",
  "Five cards, and one chance to change them",
  "You get five cards. Click the ones to keep, or press 1 to 5, and E"
  "nter changes the rest. A pair of jacks or better pays, and the tab"
  "le shows how much. Up and Down change the bet. The chips are only "
  "for counting.",
  2, 6734, {
    0xf8, 0xcd, 0x26, 0xc5, 0xba, 0x7f, 0x6c, 0x33,
    0x1d, 0xbc, 0x6f, 0x95, 0xd0, 0xfc, 0x55, 0x27,
    0x1d, 0xae, 0x86, 0x39, 0x4c, 0xda, 0x8b, 0x74,
    0x7e, 0xcb, 0x87, 0xc1, 0x1e, 0x90, 0xb5, 0x25,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#2b3a8f\"/><stop offset=\"1\" sto"
  "p-color=\"#121a4d\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g fill=\"#fff\" ><rect x=\"16\" y=\"32\" width=\"24\" h"
  "eight=\"36\" rx=\"5\" transform=\"rotate(-18 28 50)\"/><rect x=\"38\" y=\"2"
  "8\" width=\"24\" height=\"36\" rx=\"5\"/><rect x=\"60\" y=\"32\" width=\"24\" h"
  "eight=\"36\" rx=\"5\" transform=\"rotate(18 72 50)\"/></g><circle cx=\"50"
  "\" cy=\"46\" r=\"7\" fill=\"#c8283c\"/></g><rect x=\".6\" y=\".6\" width=\"98."
  "800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-"
  "opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "pool", "1.0", "Pool",
  "games",
  "A table, ten balls, and a cue",
  "Drag back from the white ball and let go; the line shows where it "
  "goes first. Put all nine into the pockets with as few shots as you"
  " can. If the white one goes in, it costs a shot and comes back to "
  "its spot.",
  0, 6251, {
    0xf1, 0x64, 0xa1, 0x3e, 0x8a, 0x33, 0x71, 0x0a,
    0xc0, 0x48, 0x03, 0x62, 0xd3, 0xe7, 0xcf, 0xa6,
    0x18, 0xee, 0xf0, 0x2a, 0x2c, 0x8b, 0x69, 0x0e,
    0xee, 0xa9, 0x54, 0x17, 0x17, 0xa7, 0x69, 0xd3,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#1f8a5a\"/><stop offset=\"1\" sto"
  "p-color=\"#0c3f34\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><circle cx=\"50\" cy=\"50\" r=\"27\" fill=\"#16181f\"/><"
  "circle cx=\"50\" cy=\"44\" r=\"13\" fill=\"#fff\" /><path d=\"M45 40A4 4 0 "
  "1 1 50 45A4.500 4.500 0 1 1 45 49\" stroke=\"#16181f\" stroke-width=\""
  "3\" fill=\"none\" transform=\"translate(0.500 -1)\"/></g><rect x=\".6\" y"
  "=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" strok"
  "e=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "pyramid", "1.0", "Pyramid",
  "games",
  "Take cards away in pairs of thirteen",
  "Two cards that make thirteen go away: a queen and an ace, a jack a"
  "nd a two, and so on. A king goes by himself. Only cards that nothi"
  "ng lies on can be taken. D turns the next card, and you go through"
  " the stock three times. Clear the pyramid.",
  2, 6957, {
    0x07, 0x0e, 0x75, 0x7a, 0xdf, 0x6d, 0xbf, 0xb0,
    0xf9, 0xd1, 0x78, 0x4d, 0x20, 0x87, 0x11, 0x20,
    0x4e, 0xde, 0x0c, 0xf7, 0xca, 0x2a, 0x7c, 0x24,
    0xe1, 0xc8, 0xeb, 0x87, 0xf6, 0x82, 0x0e, 0x3c,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#e0a83a\"/><stop offset=\"1\" sto"
  "p-color=\"#8c4a12\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g fill=\"#fff\" ><rect x=\"41\" y=\"18\" width=\"18\" h"
  "eight=\"24\" rx=\"4\"/><rect x=\"30\" y=\"36\" width=\"18\" height=\"24\" rx=\""
  "4\"/><rect x=\"52\" y=\"36\" width=\"18\" height=\"24\" rx=\"4\"/><rect x=\"19"
  "\" y=\"54\" width=\"18\" height=\"24\" rx=\"4\"/><rect x=\"41\" y=\"54\" width="
  "\"18\" height=\"24\" rx=\"4\"/><rect x=\"63\" y=\"54\" width=\"18\" height=\"24"
  "\" rx=\"4\"/></g><path d=\"M44 60H56M44 66H56\" stroke=\"#c98a2b\" stroke"
  "-width=\"3\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\""
  " rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke"
  "-width=\"1.200\"/></svg>"
},
{ "qr", "1.0", "QR",
  "apps",
  "Turn words or a link into a square",
  "Type a link, a phone number or a few words, and point a phone at i"
  "t. It is worked out here, on this machine, and nothing leaves it. "
  "Save writes it as a picture into Files. Up to 106 letters, and it "
  "can still be read if part of it is covered.",
  7, 5879, {
    0x9a, 0x7d, 0x8f, 0xdf, 0x0d, 0x37, 0x9d, 0xbd,
    0x5c, 0xc9, 0x63, 0x74, 0x5e, 0xb9, 0x19, 0x3a,
    0x0f, 0x44, 0x80, 0x6a, 0xea, 0x07, 0x84, 0xe1,
    0x82, 0x0c, 0xa7, 0xc1, 0x76, 0xaf, 0xfd, 0x8a,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#1a1a22\"/><stop offset=\"1\" sto"
  "p-color=\"#3a3a4a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g fill=\"#fff\" ><path d=\"M22 22H44V44H22ZM28 28V"
  "38H38V28Z\" fill-rule=\"evenodd\"/><path d=\"M56 22H78V44H56ZM62 28V38"
  "H72V28Z\" fill-rule=\"evenodd\"/><path d=\"M22 56H44V78H22ZM28 62V72H3"
  "8V62Z\" fill-rule=\"evenodd\"/><rect x=\"56\" y=\"56\" width=\"7\" height=\""
  "7\"/><rect x=\"71\" y=\"56\" width=\"7\" height=\"7\"/><rect x=\"63\" y=\"63\" "
  "width=\"8\" height=\"8\"/><rect x=\"56\" y=\"71\" width=\"7\" height=\"7\"/><r"
  "ect x=\"71\" y=\"71\" width=\"7\" height=\"7\"/></g></g><rect x=\".6\" y=\".6"
  "\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#"
  "fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "queens", "1.0", "Queens",
  "games",
  "Eight of them, and no two may meet",
  "Put a queen in every row so that none can take another: not across"
  ", not down, not aslant. The shaded squares are taken, and queens i"
  "n each other's way turn red. For eight there are 92 answers. S cha"
  "nges the size, from 4 to 10, and H finds the next one.",
  1, 4982, {
    0xd2, 0x52, 0x16, 0xf2, 0x46, 0x2c, 0x56, 0xf8,
    0xc4, 0x9a, 0xcf, 0x39, 0x76, 0x67, 0xc1, 0x33,
    0x76, 0x57, 0xca, 0xf3, 0x7e, 0xa8, 0x8d, 0x15,
    0x41, 0xb1, 0x13, 0x9c, 0xaf, 0xab, 0xa1, 0x2d,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#c84d8f\"/><stop offset=\"1\" sto"
  "p-color=\"#5a1a6e\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M24 34L34 58H66L76 34L62 48L50 26L38 48"
  "Z\" fill=\"#fff\" /><rect x=\"32\" y=\"63\" width=\"36\" height=\"9\" rx=\"4\" "
  "fill=\"#fff\" /><g fill=\"#ffd34d\"><circle cx=\"24\" cy=\"31\" r=\"5\"/><ci"
  "rcle cx=\"50\" cy=\"23\" r=\"5\"/><circle cx=\"76\" cy=\"31\" r=\"5\"/></g></g"
  "><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fi"
  "ll=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/"
  "></svg>"
},
{ "rain", "1.0", "Rain",
  "apps",
  "Rain, wind, waves and fire, to work by",
  "Five sounds that do not want anything from you: rain, wind, the se"
  "a, a fire, and a low hum. Mix them as you like with the sliders, a"
  "nd it plays on while you do something else. The timer turns it all"
  " down slowly after half an hour, or an hour.",
  5, 6447, {
    0xda, 0xb3, 0x3d, 0xf2, 0x16, 0x7c, 0xdc, 0xfa,
    0x2e, 0x3f, 0xd5, 0x03, 0x95, 0x3e, 0x9c, 0xb1,
    0xb4, 0x2f, 0xac, 0xf9, 0x9c, 0xcf, 0x99, 0xc2,
    0x1a, 0x64, 0xb4, 0x24, 0xd6, 0xd1, 0x88, 0x6c,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#5a7a9a\"/><stop offset=\"1\" sto"
  "p-color=\"#1f2f44\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M30 48A12 12 0 0 1 33 25A17 17 0 0 1 65"
  " 27A11 11 0 0 1 70 48Z\" fill=\"#fff\" /><path d=\"M34 58L30 68M48 58L"
  "42 74M62 58L58 68\" stroke=\"#8ad0ff\" stroke-width=\"6\" stroke-lineca"
  "p=\"round\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" "
  "rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-"
  "width=\"1.200\"/></svg>"
},
{ "reflex", "1.0", "Reflex",
  "games",
  "How long is your line, in thousandths?",
  "Wait until the window turns green, and click as fast as you can, o"
  "r press Space. Too early does not count. It does five in a row and"
  " tells you the average; the bars show how the last tries went. Mos"
  "t people take about a quarter of a second.",
  0, 3888, {
    0x93, 0x8f, 0xe2, 0x1e, 0x99, 0x09, 0x37, 0xed,
    0xf7, 0x40, 0x4a, 0x19, 0x93, 0x2d, 0x98, 0xcf,
    0x70, 0x49, 0x5f, 0x31, 0x12, 0x64, 0xf0, 0x83,
    0x3b, 0x63, 0x43, 0x17, 0xb4, 0x66, 0x6d, 0xf1,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#f0503a\"/><stop offset=\"1\" sto"
  "p-color=\"#a81a4a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M56 18L32 54H48L42 82L70 42H53Z\" fill=\""
  "#ffe08a\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" r"
  "x=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-w"
  "idth=\"1.200\"/></svg>"
},
{ "regex", "1.0", "Patterns",
  "apps",
  "Try out a regular expression",
  "Type a pattern above and a text below, and what it finds is colore"
  "d as you type. It knows . * + ? [a-z] [^0-9] ( ) | ^ $ and \\d \\w \\"
  "s \\b, and says so when a pattern makes no sense. Six useful ones t"
  "o begin with, for mails, dates, hex colors and more.",
  7, 5500, {
    0x99, 0x63, 0xa4, 0xa6, 0x8d, 0x37, 0x6a, 0x27,
    0xe4, 0x16, 0x97, 0x1d, 0xde, 0x4a, 0xeb, 0x3a,
    0x01, 0xdd, 0xc3, 0xdf, 0x11, 0xb5, 0x22, 0xa5,
    0xe6, 0x6e, 0x31, 0x5d, 0x83, 0xf1, 0x08, 0x82,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#c84a9a\"/><stop offset=\"1\" sto"
  "p-color=\"#4a1f6a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M22 50H40\" stroke=\"#fff\" stroke-width=\""
  "7\" stroke-linecap=\"round\" stroke-linejoin=\"round\" fill=\"none\" stro"
  "ke-dasharray=\"1 9\"/><path d=\"M58 30V54M47.600 36L68.400 48M68.400 "
  "36L47.600 48\" stroke=\"#fff\" stroke-width=\"7\" stroke-linecap=\"round"
  "\" stroke-linejoin=\"round\" fill=\"none\"/><path d=\"M26 74H74\" stroke="
  "\"#ffd34d\" stroke-width=\"6\" stroke-linecap=\"round\"/><path d=\"M80 30"
  "V58\" stroke=\"#fff\" stroke-width=\"7\" stroke-linecap=\"round\" stroke-"
  "linejoin=\"round\" fill=\"none\" stroke-opacity=\".5\"/></g><rect x=\".6\""
  " y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" str"
  "oke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "reversi", "1.0", "Reversi",
  "games",
  "Turn the board your color",
  "You are black. Put a disc where it closes in a line of white ones,"
  " and they all turn black. The dots show where that is. Whoever has"
  " more when the board is full has won, and the corners are worth mo"
  "st of all. N begins again.",
  2, 4861, {
    0xdc, 0xf1, 0xdb, 0x92, 0xc2, 0xf2, 0x4d, 0x0e,
    0x79, 0xb8, 0xc6, 0x43, 0x2a, 0xbf, 0x43, 0x92,
    0x99, 0x99, 0x78, 0xab, 0xad, 0xcd, 0x28, 0x22,
    0xe8, 0x47, 0x3c, 0xce, 0x7d, 0xfb, 0x37, 0xaf,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#2fa36b\"/><stop offset=\"1\" sto"
  "p-color=\"#0f5236\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><circle cx=\"50\" cy=\"50\" r=\"27\" fill=\"#fff\" /><pa"
  "th d=\"M50 23A27 27 0 0 1 50 77Z\" fill=\"#16161c\"/></g><rect x=\".6\" "
  "y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stro"
  "ke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "ripples", "1.0", "Ripples",
  "apps",
  "Put a finger in the water",
  "A pond that lies still until you touch it. Click for a drop, drag "
  "for a wake; the waves run through each other and come back from th"
  "e edges. R lets it rain, W puts a wall with two gaps in it, and yo"
  "u see what light does as well.",
  3, 5366, {
    0xdf, 0xef, 0x2e, 0xd5, 0x28, 0xed, 0x21, 0xdb,
    0xc1, 0x5e, 0xe2, 0x1e, 0x60, 0x8f, 0xf5, 0xf7,
    0x1e, 0x87, 0x79, 0x6a, 0x0d, 0x84, 0x14, 0x0a,
    0x56, 0xc8, 0xee, 0xa4, 0x8f, 0x9f, 0xa0, 0x7b,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#2fa8d8\"/><stop offset=\"1\" sto"
  "p-color=\"#0f3f7a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g stroke=\"#fff\" fill=\"none\" stroke-width=\"5\"><e"
  "llipse cx=\"50\" cy=\"54\" rx=\"10\" ry=\"5\"/><ellipse cx=\"50\" cy=\"54\" rx"
  "=\"22\" ry=\"12\" stroke-opacity=\".7\"/><ellipse cx=\"50\" cy=\"54\" rx=\"34"
  "\" ry=\"20\" stroke-opacity=\".4\"/></g><path d=\"M50 20C54 27 57 31 57 "
  "36A7 7 0 0 1 43 36C43 31 46 27 50 20Z\" fill=\"#fff\" /></g><rect x=\""
  ".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" "
  "stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "road", "1.0", "Road",
  "games",
  "Down the road, and past everybody",
  "Up drives, Down brakes, Left and Right steer. Stay on the road, fo"
  "r the grass is slow, and mind the others, for they are not as fast"
  " as you. Every checkpoint gives some more seconds. How far do you "
  "get?",
  0, 7464, {
    0x8f, 0xcb, 0xde, 0x24, 0x9a, 0x5a, 0xe2, 0xb6,
    0x01, 0xbc, 0x09, 0xc7, 0x59, 0xd3, 0xc0, 0xab,
    0x3a, 0x43, 0x97, 0xe9, 0xf9, 0x35, 0xe0, 0xa9,
    0xc2, 0xee, 0x70, 0xe2, 0xa9, 0x03, 0x32, 0x6a,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#3a7af0\"/><stop offset=\"1\" sto"
  "p-color=\"#1a2a6a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M42 30H58L84 84H16Z\" fill=\"#30333c\"/><p"
  "ath d=\"M50 34V42M50 50V60M50 68V82\" stroke=\"#fff\" stroke-width=\"4\""
  "/><rect x=\"38\" y=\"60\" width=\"24\" height=\"14\" rx=\"5\" fill=\"#ff5d4d\""
  "/><circle cx=\"50\" cy=\"24\" r=\"8\" fill=\"#ffd34d\"/></g><rect x=\".6\" y"
  "=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" strok"
  "e=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "rocks", "1.0", "Rocks",
  "games",
  "A small ship among large stones",
  "Turn with Left and Right, Up for the engine, Space to fire. There "
  "is no brake in space, only turning around. A large stone breaks in"
  "to two, and those into two again. What leaves on one side comes ba"
  "ck on the other. Shift, when it is hopeless, puts you somewhere el"
  "se.",
  0, 7323, {
    0xe0, 0x90, 0x45, 0xb5, 0x9f, 0xcc, 0xb3, 0x5f,
    0x98, 0x2e, 0xd0, 0x2a, 0x2d, 0x17, 0xd2, 0x9f,
    0xb6, 0xf0, 0x9f, 0x31, 0x70, 0xa7, 0x1d, 0x77,
    0x34, 0x1e, 0x75, 0x1f, 0xda, 0x62, 0xfc, 0x44,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#2c2f6e\"/><stop offset=\"1\" sto"
  "p-color=\"#0b0b24\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M50 24L66 70L50 61L34 70Z\" stroke=\"#fff"
  "\" stroke-width=\"6\" stroke-linejoin=\"round\" fill=\"none\"/><circle cx"
  "=\"76\" cy=\"30\" r=\"8\" stroke=\"#ffd34d\" stroke-width=\"5\" fill=\"none\"/"
  "><circle cx=\"24\" cy=\"38\" r=\"5\" stroke=\"#ffd34d\" stroke-width=\"4\" f"
  "ill=\"none\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\""
  " rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke"
  "-width=\"1.200\"/></svg>"
},
{ "rounds", "1.0", "Rounds",
  "apps",
  "Work, rest, and once more",
  "A clock for exercise: so many seconds of work, so many of rest, so"
  " many rounds. The whole window changes color, so you can see it fr"
  "om the other end of the room, and it beeps for the last three seco"
  "nds. It suggests what to do in each round, if you like.",
  9, 5300, {
    0x6c, 0x51, 0x34, 0x59, 0x0f, 0x4f, 0xf8, 0xa3,
    0x40, 0x58, 0xec, 0xe5, 0x76, 0xa4, 0x6a, 0x04,
    0x9f, 0x0d, 0x5a, 0xef, 0x97, 0xef, 0x6b, 0xb0,
    0x44, 0x69, 0x9c, 0xf6, 0x2e, 0xf9, 0x3f, 0x97,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#e0402f\"/><stop offset=\"1\" sto"
  "p-color=\"#2a2a34\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><circle cx=\"50\" cy=\"54\" r=\"27\" stroke=\"#fff\" str"
  "oke-width=\"7\" stroke-linecap=\"round\" stroke-linejoin=\"round\" fill="
  "\"none\"/><path d=\"M42 18H58M50 18V27M70 32L75 27\" stroke=\"#fff\" str"
  "oke-width=\"7\" stroke-linecap=\"round\" stroke-linejoin=\"round\" fill="
  "\"none\"/><path d=\"M42 43L62 54L42 65Z\" fill=\"#ffd34d\"/></g><rect x="
  "\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\""
  " stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "rules", "1.0", "Rules",
  "apps",
  "One line, eight answers, 256 worlds",
  "A row of squares, and the next row follows from it: each square lo"
  "oks at itself and its two neighbors, and a rule of eight answers s"
  "ays what it becomes. There are 256 such rules. Try 30, 90, 110 or "
  "150. Click an answer above to change it.",
  3, 3626, {
    0x7d, 0xdc, 0xbb, 0x56, 0xea, 0xe7, 0x93, 0xfa,
    0x9c, 0x97, 0xfc, 0x33, 0x8d, 0x2d, 0x47, 0xfe,
    0x1b, 0x41, 0x6a, 0x4c, 0x41, 0xca, 0x87, 0xaa,
    0xf1, 0x1a, 0xda, 0x98, 0x38, 0x5e, 0x72, 0xf8,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#4a5a6a\"/><stop offset=\"1\" sto"
  "p-color=\"#10161e\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g fill=\"#fff\" ><rect x=\"46\" y=\"22\" width=\"9\" he"
  "ight=\"9\"/><rect x=\"37\" y=\"33\" width=\"9\" height=\"9\"/><rect x=\"46\" y"
  "=\"33\" width=\"9\" height=\"9\"/><rect x=\"55\" y=\"33\" width=\"9\" height=\""
  "9\"/><rect x=\"28\" y=\"44\" width=\"9\" height=\"9\"/><rect x=\"37\" y=\"44\" "
  "width=\"9\" height=\"9\"/><rect x=\"19\" y=\"55\" width=\"9\" height=\"9\"/><r"
  "ect x=\"28\" y=\"55\" width=\"9\" height=\"9\"/><rect x=\"46\" y=\"55\" width="
  "\"9\" height=\"9\"/><rect x=\"55\" y=\"55\" width=\"9\" height=\"9\"/><rect x="
  "\"64\" y=\"55\" width=\"9\" height=\"9\"/><rect x=\"73\" y=\"55\" width=\"9\" he"
  "ight=\"9\"/></g></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.80"
  "0\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stro"
  "ke-width=\"1.200\"/></svg>"
},
{ "sandbox", "1.0", "Sandbox",
  "apps",
  "Sand, water, fire, and what they do",
  "Paint with sand, water, stone, wood, oil, plants, fire and acid, a"
  "nd see what comes of it. Sand sinks in water, oil swims on it, pla"
  "nts drink it, fire likes wood and oil. The keys 1 to 9 choose, the"
  " wheel makes the brush larger, N empties the box.",
  3, 6115, {
    0x28, 0x53, 0xb2, 0xea, 0xfa, 0x6a, 0xd3, 0x72,
    0x57, 0xb4, 0x94, 0xc6, 0xe1, 0xaa, 0xb7, 0x51,
    0x21, 0x90, 0xfd, 0x14, 0x6a, 0x08, 0x6b, 0x11,
    0x92, 0xe9, 0x0a, 0x7d, 0x1d, 0x24, 0x4c, 0x5c,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#e8b84a\"/><stop offset=\"1\" sto"
  "p-color=\"#a86a1f\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M20 78Q34 52 46 62T80 78Z\" fill=\"#ffe8a"
  "8\"/><path d=\"M50 20V48\" stroke=\"#ffe8a8\" stroke-width=\"7\" stroke-l"
  "inecap=\"round\" stroke-dasharray=\"2 10\"/><path d=\"M62 66Q70 58 80 6"
  "6V78H62Z\" fill=\"#4aa8f0\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" h"
  "eight=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacit"
  "y=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "score", "1.0", "Score",
  "apps",
  "Keeps count, so you do not argue",
  "For two to six players or teams. Click a side for a point, or type"
  " a number first to give more at once. Click a name to change it. U"
  "ndo takes the last ones back, and the small line below each number"
  " shows how it went.",
  9, 4895, {
    0x88, 0x34, 0x7b, 0xf2, 0x80, 0x4c, 0x00, 0xc5,
    0x7a, 0x12, 0xfe, 0xcc, 0x12, 0xd0, 0x29, 0xe5,
    0xfc, 0x1a, 0x3c, 0x85, 0x05, 0x5a, 0x04, 0xa5,
    0x9f, 0xcd, 0x19, 0x1a, 0xcd, 0x06, 0x25, 0xdd,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#f0703a\"/><stop offset=\"1\" sto"
  "p-color=\"#8a2a4a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><rect x=\"18\" y=\"26\" width=\"30\" height=\"48\" rx=\"6"
  "\" fill=\"#fff\" /><rect x=\"52\" y=\"26\" width=\"30\" height=\"48\" rx=\"6\" "
  "fill=\"#ffd34d\"/><path d=\"M30 40L35 36V64\" stroke=\"#f0703a\" stroke-"
  "width=\"6\" fill=\"none\" stroke-linecap=\"round\" stroke-linejoin=\"roun"
  "d\"/><path d=\"M61 42C61 34 74 34 74 42C74 50 61 56 61 64H74\" stroke"
  "=\"#8a2a4a\" stroke-width=\"6\" fill=\"none\" stroke-linecap=\"round\" str"
  "oke-linejoin=\"round\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" heigh"
  "t=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\"."
  "22\" stroke-width=\"1.200\"/></svg>"
},
{ "shadows", "1.0", "Shadows",
  "apps",
  "Soft ones, in layers, as CSS",
  "A box-shadow is best made of several thin ones. Choose how high th"
  "e box floats, how soft and how dark its shadow is, how many layers"
  " it has and how round the corners are. The CSS is below, and Save "
  "writes it into Files.",
  6, 4803, {
    0xb1, 0xa9, 0xb1, 0x41, 0x36, 0x45, 0x85, 0x0c,
    0x29, 0xbd, 0x1a, 0x6d, 0xea, 0xd7, 0x14, 0xd5,
    0x0b, 0x66, 0x3c, 0x98, 0xc7, 0x7c, 0x07, 0xf2,
    0x91, 0x20, 0x85, 0x19, 0x9e, 0x6a, 0x2e, 0xf0,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#b8c0d8\"/><stop offset=\"1\" sto"
  "p-color=\"#6a7490\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><rect x=\"30\" y=\"34\" width=\"46\" height=\"46\" rx=\"1"
  "2\" fill=\"#1a2038\" fill-opacity=\".45\"/><rect x=\"24\" y=\"22\" width=\"4"
  "6\" height=\"46\" rx=\"12\" fill=\"#fff\" /></g><rect x=\".6\" y=\".6\" width"
  "=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" st"
  "roke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "shield", "1.0", "Shield",
  "games",
  "Six towns, and something falling on them",
  "Something falls on your six towns. Click where you want a shield t"
  "o open: it takes a moment to get there and grows for a second, and"
  " whatever flies into it is gone. Every wave you have a number of s"
  "hots; what is left over is worth points, and so are the towns.",
  0, 5947, {
    0x43, 0x78, 0x71, 0x8c, 0xcd, 0xa4, 0xa2, 0xbc,
    0xfc, 0x96, 0x4e, 0x9d, 0x3a, 0x22, 0x5b, 0x98,
    0x02, 0xc1, 0x19, 0xde, 0xf4, 0x5d, 0x93, 0xfa,
    0x99, 0x67, 0xb4, 0xad, 0xd0, 0xb1, 0x67, 0x6d,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#b0306a\"/><stop offset=\"1\" sto"
  "p-color=\"#2a0f3a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M18 24L42 60M82 20L58 52\" stroke=\"#ff8a"
  "5a\" stroke-width=\"5\" stroke-linecap=\"round\"/><circle cx=\"50\" cy=\"5"
  "6\" r=\"14\" fill=\"#ffd34d\" fill-opacity=\".85\"/><circle cx=\"50\" cy=\"5"
  "6\" r=\"7\" fill=\"#fff\" /><path d=\"M16 82H30V74H40V82H60V70H70V82H84\""
  " stroke=\"#fff\" stroke-width=\"7\" stroke-linecap=\"round\" stroke-line"
  "join=\"round\" fill=\"none\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" h"
  "eight=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacit"
  "y=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "solids", "1.0", "Solids",
  "apps",
  "Turn a cube, a gem or a ring in your hand",
  "Eleven bodies, from the five that Plato knew to a ring and a ball."
  " Drag to turn one, the wheel makes it larger, and it goes on turni"
  "ng when you let go. Show it solid, as wire or as points, with a li"
  "ght that comes from the upper left.",
  4, 8437, {
    0x21, 0x00, 0xb8, 0x73, 0x47, 0xf4, 0xc4, 0x21,
    0xe8, 0x63, 0x4a, 0x84, 0x62, 0xf7, 0x7b, 0x5a,
    0xe7, 0xfc, 0x99, 0xe8, 0xe4, 0xf6, 0xc8, 0x70,
    0xd1, 0x76, 0x29, 0x4a, 0x07, 0xd9, 0x45, 0x49,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#5a7af0\"/><stop offset=\"1\" sto"
  "p-color=\"#2a1f8a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M50 20L76 35V65L50 80L24 65V35Z\" fill=\""
  "#fff\" fill-opacity=\".9\"/><path d=\"M50 20L76 35L50 50L24 35Z\" fill="
  "\"#fff\" /><path d=\"M50 50V80L24 65V35Z\" fill=\"#c8d4ff\"/><path d=\"M5"
  "0 50V80L76 65V35Z\" fill=\"#8a9cf0\"/></g><rect x=\".6\" y=\".6\" width=\""
  "98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stro"
  "ke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "solitaire", "1.0", "Solitaire",
  "games",
  "The one everybody means",
  "Klondike. Build down in turning colors, and up from the ace by sui"
  "t in the corner. Click a card and then where it goes, or click it "
  "twice to send it up. D draws, U takes a move back, A sends up all "
  "that can go, T draws three at a time, N deals again.",
  2, 7921, {
    0x3e, 0x7a, 0x7d, 0x81, 0xff, 0xe6, 0xf1, 0xf0,
    0x36, 0x63, 0x37, 0x68, 0x32, 0x2c, 0x55, 0x5b,
    0x51, 0x6c, 0x82, 0x04, 0x90, 0x31, 0x69, 0xcd,
    0xbe, 0x75, 0xb7, 0x0b, 0xec, 0xe2, 0x9d, 0x95,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#2f9e6e\"/><stop offset=\"1\" sto"
  "p-color=\"#0e4a37\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><rect x=\"24\" y=\"28\" width=\"34\" height=\"48\" rx=\"6"
  "\" fill=\"#d8efe4\" transform=\"rotate(-10 41 52)\"/><rect x=\"42\" y=\"26"
  "\" width=\"34\" height=\"48\" rx=\"6\" fill=\"#fff\" /><path d=\"M59 38C63 4"
  "5 69 48 69 53C69 57 64 59 61 56L63 63H55L57 56C54 59 49 57 49 53C4"
  "9 48 55 45 59 38Z\" fill=\"#1c1c24\"/></g><rect x=\".6\" y=\".6\" width=\""
  "98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stro"
  "ke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "spiro", "1.0", "Spiro",
  "apps",
  "Wheels in wheels, and a pen in one",
  "A small wheel rolls inside a big one, with a pen in it, and draws "
  "a rosette. Change the size of the wheels and where the pen is, wit"
  "h the buttons or the arrow keys, and N picks something by itself. "
  "The colors go round with it.",
  3, 5424, {
    0x5e, 0x88, 0xda, 0x41, 0xef, 0xde, 0xd9, 0x5c,
    0x10, 0xf7, 0x79, 0xf3, 0x83, 0xad, 0xef, 0xf8,
    0xd9, 0xed, 0x0a, 0xdd, 0xa4, 0xf4, 0x92, 0x4a,
    0x18, 0x07, 0x82, 0xf3, 0xe7, 0x04, 0x6e, 0x38,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#f05a8a\"/><stop offset=\"1\" sto"
  "p-color=\"#7a2fc0\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g stroke=\"#fff\" stroke-width=\"3.500\" fill=\"none"
  "\"><ellipse cx=\"50\" cy=\"50\" rx=\"30\" ry=\"12\"/><ellipse cx=\"50\" cy=\"5"
  "0\" rx=\"30\" ry=\"12\" transform=\"rotate(45 50 50)\"/><ellipse cx=\"50\" "
  "cy=\"50\" rx=\"30\" ry=\"12\" transform=\"rotate(90 50 50)\"/><ellipse cx="
  "\"50\" cy=\"50\" rx=\"30\" ry=\"12\" transform=\"rotate(135 50 50)\"/></g><c"
  "ircle cx=\"50\" cy=\"50\" r=\"5\" fill=\"#ffd34d\"/></g><rect x=\".6\" y=\".6"
  "\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#"
  "fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "split", "1.0", "Split",
  "apps",
  "One bill, many people, and a tip",
  "Type what the bill says, choose the tip and how many you are, and "
  "it tells what everybody pays. Round it up to a whole one if nobody"
  " has coins, and see what that makes of the tip. Shares lets some o"
  "f you pay for two.",
  7, 6939, {
    0xb1, 0x93, 0x61, 0x88, 0xf6, 0x8c, 0x10, 0x7c,
    0xa9, 0xc3, 0x4e, 0xf7, 0x9b, 0xf8, 0x7f, 0xca,
    0xd2, 0xdc, 0x12, 0x19, 0xcf, 0x4c, 0x53, 0x06,
    0x95, 0xc1, 0x51, 0x29, 0x74, 0xfb, 0x86, 0x60,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#f0a03a\"/><stop offset=\"1\" sto"
  "p-color=\"#a84a1f\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M28 18H72V82L64 76L57 82L50 76L43 82L36"
  " 76L28 82Z\" fill=\"#fff\" /><path d=\"M36 32H64M36 42H56\" stroke=\"#f0"
  "a03a\" stroke-width=\"5\" stroke-linecap=\"round\"/><path d=\"M50 50V72\""
  " stroke=\"#a84a1f\" stroke-width=\"4\" stroke-dasharray=\"4 4\"/></g><re"
  "ct x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\""
  "none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></s"
  "vg>"
},
{ "stack", "1.0", "Stack",
  "games",
  "One block on another, and mind the edge",
  "A block slides to and fro, and Space or a click drops it on the to"
  "wer. What hangs over the edge is cut off, so the next one is small"
  "er. Drop it exactly, and it stays as wide; do that three times in "
  "a row, and it grows again.",
  0, 5953, {
    0x37, 0xbc, 0x6c, 0x85, 0x1c, 0xe2, 0x27, 0xb4,
    0x3a, 0x4a, 0xe6, 0x4e, 0x60, 0x20, 0x97, 0x13,
    0xec, 0xbb, 0xc6, 0x93, 0x51, 0x78, 0xdc, 0x2c,
    0x13, 0x7d, 0xd3, 0x1a, 0xa8, 0xdd, 0x69, 0x20,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#f2689a\"/><stop offset=\"1\" sto"
  "p-color=\"#5a3fd0\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g fill=\"#fff\" ><rect x=\"30\" y=\"66\" width=\"40\" h"
  "eight=\"11\" rx=\"3\"/><rect x=\"32\" y=\"53\" width=\"36\" height=\"11\" rx=\""
  "3\" fill-opacity=\".85\"/><rect x=\"35\" y=\"40\" width=\"33\" height=\"11\" "
  "rx=\"3\" fill-opacity=\".7\"/></g><rect x=\"46\" y=\"22\" width=\"30\" heigh"
  "t=\"11\" rx=\"3\" fill=\"#ffd34d\"/></g><rect x=\".6\" y=\".6\" width=\"98.80"
  "0\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-op"
  "acity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "starfield", "1.0", "Starfield",
  "apps",
  "Sit back, and off you go",
  "Stars that come towards you, for the moments in between. Up and Do"
  "wn change how fast you go, all the way to very fast; the mouse, wi"
  "th the button down, steers. T shows the time in the middle, so tha"
  "t it is good for something.",
  3, 3575, {
    0xb6, 0x52, 0xad, 0x17, 0x9c, 0x1d, 0xcd, 0x17,
    0x54, 0xce, 0x01, 0x4c, 0xc4, 0xc5, 0xf6, 0xbe,
    0x8b, 0x0c, 0x89, 0x33, 0x32, 0x09, 0xbc, 0x8c,
    0x81, 0xc8, 0x06, 0x77, 0x6a, 0x69, 0xbb, 0xdf,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#1a1a4a\"/><stop offset=\"1\" sto"
  "p-color=\"#05050f\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g stroke=\"#fff\" stroke-linecap=\"round\"><path d="
  "\"M50 44V24M50 56V76M44 50H24M56 50H76\" stroke-width=\"4\"/><path d=\""
  "M45 45L34 34M55 45L66 34M45 55L34 66M55 55L66 66\" stroke-width=\"3\""
  " stroke-opacity=\".6\"/></g><circle cx=\"50\" cy=\"50\" r=\"4\" fill=\"#8ad"
  "0ff\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"2"
  "8.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width"
  "=\"1.200\"/></svg>"
},
{ "sudoku", "1.0", "Sudoku",
  "games",
  "A new one every time, at three strengths",
  "Every row, every column and every box of nine has each digit once."
  " Click a square and type, or use the arrows. P makes small notes i"
  "nstead, H fills one in for you, and what cannot be right turns red"
  ". Each one is made on the spot and has just one answer.",
  1, 6101, {
    0x51, 0x48, 0xef, 0xfd, 0xd5, 0x37, 0x32, 0xbd,
    0xc3, 0x31, 0x1b, 0x7e, 0x52, 0x96, 0x84, 0x4e,
    0x08, 0xa0, 0xdf, 0x10, 0x16, 0x72, 0x80, 0x99,
    0x88, 0x2d, 0x75, 0xae, 0x0f, 0x1c, 0xe3, 0xc8,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#4f8ff0\"/><stop offset=\"1\" sto"
  "p-color=\"#1f47b0\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M40 22V78M60 22V78M22 40H78M22 60H78\" s"
  "troke=\"#fff\" stroke-width=\"4\" stroke-linecap=\"round\" stroke-opacit"
  "y=\".6\"/><rect x=\"42\" y=\"42\" width=\"16\" height=\"16\" rx=\"3\" fill=\"#f"
  "ff\" /><circle cx=\"31\" cy=\"31\" r=\"5\" fill=\"#ffd34d\"/><circle cx=\"69"
  "\" cy=\"69\" r=\"5\" fill=\"#ffd34d\"/></g><rect x=\".6\" y=\".6\" width=\"98."
  "800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-"
  "opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "sums", "1.0", "Sums",
  "games",
  "Sixty seconds of mental arithmetic",
  "How many can you do in a minute? Type the answer; as soon as it is"
  " right, the next one is there. Choose what to practice: plus, minu"
  "s, times, divided, or a bit of everything, and how hard. A mistake"
  " costs nothing but time.",
  8, 4838, {
    0x72, 0x35, 0x4f, 0x95, 0xe8, 0xab, 0x3e, 0x7e,
    0x85, 0x32, 0xf5, 0xd6, 0xd0, 0xd8, 0x7d, 0x8f,
    0xda, 0x8d, 0x22, 0xed, 0x5c, 0x1a, 0xc5, 0xcc,
    0x1e, 0x18, 0x4c, 0xb4, 0x6a, 0xef, 0x95, 0xc9,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#3ab06a\"/><stop offset=\"1\" sto"
  "p-color=\"#0f5a4a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g stroke=\"#fff\" stroke-width=\"7\" stroke-linecap"
  "=\"round\" stroke-linejoin=\"round\" fill=\"none\"><path d=\"M34 24V44M24"
  " 34H44\"/><path d=\"M58 34H76\"/><path d=\"M27 60L41 74M41 60L27 74\"/>"
  "<path d=\"M58 67H76\"/></g><g fill=\"#fff\" ><circle cx=\"67\" cy=\"58\" r"
  "=\"4\"/><circle cx=\"67\" cy=\"76\" r=\"4\"/></g></g><rect x=\".6\" y=\".6\" w"
  "idth=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff"
  "\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "tape", "1.0", "Tape",
  "apps",
  "A computer with eight instructions",
  "The smallest useful computer: a tape of numbers, and a head that c"
  "an go left and right, add one, take one away, print, and go around"
  " in a loop. Watch it at work, step by step or fast. Four programs "
  "are there, and you can write your own.",
  8, 5639, {
    0xe0, 0x43, 0x40, 0xfc, 0xb7, 0xc0, 0x1d, 0x7b,
    0x4e, 0x52, 0x58, 0xb7, 0x27, 0xbc, 0xa5, 0xa1,
    0x57, 0x9b, 0xdd, 0x17, 0x33, 0xe5, 0x7c, 0x25,
    0x43, 0xbc, 0xab, 0x8e, 0xe3, 0xdb, 0xa6, 0x1a,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#6a6a72\"/><stop offset=\"1\" sto"
  "p-color=\"#24242c\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><rect x=\"14\" y=\"36\" width=\"72\" height=\"28\" fill="
  "\"#fff\" /><path d=\"M32 36V64M50 36V64M68 36V64\" stroke=\"#6a6a72\" st"
  "roke-width=\"4\"/><path d=\"M50 32L42 20H58Z\" fill=\"#ffd34d\"/><g fill"
  "=\"#24242c\"><circle cx=\"59\" cy=\"50\" r=\"4\"/><circle cx=\"41\" cy=\"50\" "
  "r=\"4\"/></g></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" "
  "rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-"
  "width=\"1.200\"/></svg>"
},
{ "theremin", "1.0", "Theremin",
  "apps",
  "An instrument that you do not touch",
  "Hold the mouse button and move: from left to right it gets higher,"
  " from top to bottom quieter. It slides between the notes, as the r"
  "eal one does, or steps along a scale, if you find that easier on t"
  "he ears of the others. V makes it tremble.",
  5, 6034, {
    0xc8, 0xf3, 0xdf, 0xa1, 0x21, 0x74, 0xd6, 0xc5,
    0x2c, 0x57, 0x27, 0xad, 0x34, 0x1e, 0x1e, 0x8d,
    0x56, 0xf8, 0x58, 0x4a, 0x11, 0xc6, 0x79, 0x89,
    0x60, 0x66, 0x56, 0x14, 0xdf, 0x4a, 0x3e, 0x14,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#6a2fd0\"/><stop offset=\"1\" sto"
  "p-color=\"#1a0f4a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M70 22V74M20 64C20 54 38 54 38 64C38 72"
  " 24 72 24 64M38 66H70\" stroke=\"#fff\" stroke-width=\"7\" stroke-linec"
  "ap=\"round\" stroke-linejoin=\"round\" fill=\"none\"/><path d=\"M50 30Q56"
  " 24 62 30\" stroke=\"#7df9ff\" stroke-width=\"4\" fill=\"none\" stroke-li"
  "necap=\"round\"/><path d=\"M44 24Q56 12 66 22\" stroke=\"#7df9ff\" strok"
  "e-width=\"4\" fill=\"none\" stroke-linecap=\"round\"/></g><rect x=\".6\" y"
  "=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" strok"
  "e=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "trails", "1.0", "Trails",
  "games",
  "Leave a wall behind, and do not hit one",
  "Two riders, and each leaves a wall where it has been. Whoever runs"
  " into a wall has lost the round. Arrow keys turn; cut Orvix off be"
  "fore it does that to you. T is for two: W A S D for the one, the a"
  "rrow keys for the other. Five rounds win.",
  0, 4653, {
    0xc4, 0xdf, 0x26, 0xc2, 0x5a, 0xe6, 0x0c, 0x2c,
    0x45, 0x2f, 0x45, 0xe0, 0xbb, 0x3e, 0xbc, 0x2c,
    0x84, 0x22, 0xdc, 0x88, 0x8d, 0xba, 0x38, 0xeb,
    0xdf, 0xff, 0x0e, 0x44, 0xe1, 0x3e, 0x8a, 0x37,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#12c2c8\"/><stop offset=\"1\" sto"
  "p-color=\"#113a5c\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M20 70H46V36H80\" stroke=\"#7df9ff\" strok"
  "e-width=\"8\" fill=\"none\" stroke-linejoin=\"round\"/><path d=\"M80 66H6"
  "2V52\" stroke=\"#ff9a4a\" stroke-width=\"8\" fill=\"none\" stroke-linejoi"
  "n=\"round\"/><circle cx=\"80\" cy=\"36\" r=\"6\" fill=\"#fff\" /></g><rect x"
  "=\".6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none"
  "\" stroke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "turtle", "1.0", "Turtle",
  "apps",
  "Write a few words, and it draws",
  "A turtle with a pen. fd 50 goes forward, rt 90 turns right, lt tur"
  "ns left, pu and pd lift the pen and put it down, color 200 dips it"
  " into a color, and repeat 6 [fd 60 rt 60] does it six times. to st"
  "ar [...] teaches it a word. Four examples to begin with.",
  4, 6866, {
    0x30, 0xf6, 0x51, 0x90, 0x71, 0x7e, 0x2b, 0xb1,
    0x6b, 0x08, 0x5d, 0xc7, 0x8d, 0x5d, 0x4a, 0x19,
    0x6c, 0x0f, 0x4f, 0x1f, 0xfd, 0x34, 0x9b, 0x42,
    0x92, 0x79, 0x87, 0xf8, 0x58, 0x6a, 0x97, 0x02,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#3fb56b\"/><stop offset=\"1\" sto"
  "p-color=\"#1a5a5a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><ellipse cx=\"50\" cy=\"54\" rx=\"22\" ry=\"18\" fill=\"#"
  "fff\" /><circle cx=\"50\" cy=\"28\" r=\"8\" fill=\"#fff\" /><g fill=\"#fff\" "
  "><circle cx=\"28\" cy=\"42\" r=\"6\"/><circle cx=\"72\" cy=\"42\" r=\"6\"/><ci"
  "rcle cx=\"30\" cy=\"70\" r=\"6\"/><circle cx=\"70\" cy=\"70\" r=\"6\"/></g><pa"
  "th d=\"M50 42L60 50L56 62H44L40 50Z\" fill=\"#3fb56b\"/></g><rect x=\"."
  "6\" y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" s"
  "troke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "twentyone", "1.0", "Twenty-One",
  "games",
  "As near to 21 as you dare",
  "Get closer to 21 than Orvix without going over. H takes a card, S "
  "stays, D doubles the bet for one card more. An ace is 1 or 11, fac"
  "es are 10, and Orvix draws to 17. You begin with 500 chips that ar"
  "e worth nothing at all, and get new ones when they are gone.",
  2, 6871, {
    0x2a, 0xe9, 0x46, 0x11, 0x8c, 0xde, 0x0d, 0xec,
    0x60, 0x18, 0x52, 0x36, 0x67, 0x37, 0xf2, 0x69,
    0xe0, 0x1d, 0xb7, 0x55, 0xa8, 0x31, 0x33, 0xa8,
    0xe6, 0x6a, 0x84, 0x0a, 0x11, 0x84, 0xb8, 0xaf,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#1f7a54\"/><stop offset=\"1\" sto"
  "p-color=\"#093a2a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><rect x=\"22\" y=\"26\" width=\"34\" height=\"48\" rx=\"6"
  "\" fill=\"#fff\" transform=\"rotate(-8 39 50)\"/><rect x=\"44\" y=\"28\" wi"
  "dth=\"34\" height=\"48\" rx=\"6\" fill=\"#ffd34d\"/><path d=\"M61 40L70 52L"
  "61 64L52 52Z\" fill=\"#c8283c\"/></g><rect x=\".6\" y=\".6\" width=\"98.80"
  "0\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-op"
  "acity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "typescale", "1.0", "Type Scale",
  "apps",
  "Sizes that belong together",
  "Pick a base size and a ratio, from a minor second to the golden se"
  "ction, and see every step, in pixels and in rem, with the line hei"
  "ght that suits it. Up and Down change the base. Save writes the st"
  "eps as CSS variables into Files.",
  6, 4826, {
    0x4c, 0xf2, 0x78, 0xb4, 0xec, 0xa7, 0xee, 0x13,
    0xf8, 0x0d, 0xc4, 0x53, 0xdc, 0xcc, 0x6e, 0xfd,
    0x06, 0x5a, 0x4c, 0xfa, 0x22, 0xfa, 0xd2, 0xc0,
    0xf4, 0xb8, 0x28, 0x43, 0x33, 0x97, 0xd3, 0xf0,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#34344a\"/><stop offset=\"1\" sto"
  "p-color=\"#0f0f1a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><g fill=\"#fff\" ><path d=\"M20 70L31 38H37L48 70H4"
  "1L38.500 62H29.500L27 70Z\"/><path d=\"M52 70L68 24H76L92 70H83L79.5"
  "00 59H64.500L61 70ZM67 52H77L72 36Z\" transform=\"translate(-8 0)\"/>"
  "</g><path d=\"M18 78H82\" stroke=\"#ff8a5a\" stroke-width=\"5\" stroke-l"
  "inecap=\"round\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" height=\"98."
  "800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacity=\".22\" st"
  "roke-width=\"1.200\"/></svg>"
},
{ "typist", "1.0", "Typist",
  "apps",
  "How fast do you type?",
  "Words come, you type them, and after half a minute, a minute or tw"
  "o it says how many you typed a minute and how many of the letters "
  "were right. It also remembers which letters go wrong most often, a"
  "nd gives you more words with those in them.",
  8, 7282, {
    0xe1, 0xbe, 0x76, 0x9f, 0x59, 0xc2, 0x99, 0x39,
    0xad, 0x8c, 0xd6, 0xb2, 0xcd, 0x7c, 0x33, 0xb5,
    0xa0, 0xa8, 0xbe, 0x19, 0x37, 0xeb, 0x08, 0x3f,
    0xc7, 0xb1, 0x74, 0x9c, 0x5e, 0xbe, 0x7b, 0xb2,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#4a4a5a\"/><stop offset=\"1\" sto"
  "p-color=\"#1a1a2a\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><rect x=\"18\" y=\"32\" width=\"64\" height=\"38\" rx=\"8"
  "\" fill=\"#fff\" /><g fill=\"#4a4a5a\"><rect x=\"25\" y=\"39\" width=\"8\" he"
  "ight=\"7\" rx=\"2\"/><rect x=\"37\" y=\"39\" width=\"8\" height=\"7\" rx=\"2\"/>"
  "<rect x=\"49\" y=\"39\" width=\"8\" height=\"7\" rx=\"2\"/><rect x=\"25\" y=\"5"
  "0\" width=\"8\" height=\"7\" rx=\"2\"/><rect x=\"49\" y=\"50\" width=\"8\" heig"
  "ht=\"7\" rx=\"2\"/><rect x=\"61\" y=\"50\" width=\"8\" height=\"7\" rx=\"2\"/><r"
  "ect x=\"34\" y=\"60\" width=\"32\" height=\"5\" rx=\"2\"/></g><rect x=\"61\" y"
  "=\"39\" width=\"14\" height=\"7\" rx=\"2\" fill=\"#ff7a4a\"/><rect x=\"37\" y="
  "\"50\" width=\"8\" height=\"7\" rx=\"2\" fill=\"#ff7a4a\"/></g><rect x=\".6\" "
  "y=\".6\" width=\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stro"
  "ke=\"#fff\" stroke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "units", "1.0", "Units",
  "apps",
  "Inches to pixels, and the like",
  "Type a number and see it in every unit at once. Click a unit, or p"
  "ress Up and Down, to say which one it is in, and Tab for the next "
  "kind: length, weight, data, type and heat. Type is what the web us"
  "es: 96 pixels to the inch, and 16 to the rem.",
  7, 13036, {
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
{ "water", "1.0", "Water",
  "apps",
  "Have you had enough today?",
  "A glass that fills up as you drink. Click it for every glass; the "
  "week is next to it, and it says when it is time for the next one. "
  "Choose how many you want a day and how large yours is.",
  9, 6435, {
    0xed, 0x33, 0xa1, 0x67, 0x7a, 0x3c, 0x07, 0x70,
    0x8f, 0x6e, 0x68, 0xd7, 0x9d, 0x58, 0x37, 0x99,
    0x20, 0x38, 0x23, 0x0e, 0xbe, 0xc3, 0x22, 0x7f,
    0xbc, 0xcb, 0xfa, 0x72, 0x62, 0x38, 0xf2, 0x13,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#5ac8f0\"/><stop offset=\"1\" sto"
  "p-color=\"#1a6ad0\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M50 18C50 18 72 44 72 58A22 22 0 0 1 28"
  " 58C28 44 50 18 50 18Z\" fill=\"#fff\" /><path d=\"M34 60C38 55 44 55 "
  "50 60C56 65 62 65 66 60\" stroke=\"#1a6ad0\" stroke-width=\"5\" fill=\"n"
  "one\" stroke-linecap=\"round\"/></g><rect x=\".6\" y=\".6\" width=\"98.800"
  "\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opa"
  "city=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "wheel", "1.0", "Wheel",
  "apps",
  "Let it decide who washes up",
  "Write down who or what there is to choose from, separated by comma"
  "s, and spin. It slows down, clicks past the last ones, and stops a"
  "t somebody. Remove takes the one it chose out of the wheel, for wh"
  "en the next prize is to be given to someone else.",
  3, 6423, {
    0xe0, 0x22, 0x1d, 0xad, 0x13, 0x2c, 0x55, 0x21,
    0xe9, 0x0c, 0xc9, 0x95, 0x40, 0xd6, 0xd7, 0x18,
    0x0d, 0x06, 0x4c, 0xbf, 0xcb, 0x3d, 0xab, 0x0e,
    0x69, 0x26, 0xf0, 0x96, 0x85, 0xaa, 0xd2, 0x26,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#f0503a\"/><stop offset=\"1\" sto"
  "p-color=\"#f2b52e\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><circle cx=\"50\" cy=\"52\" r=\"29\" fill=\"#fff\" /><pa"
  "th d=\"M50 52V23A29 29 0 0 1 75 37.500Z\" fill=\"#ff8a3d\"/><path d=\"M"
  "50 52L75 66.500A29 29 0 0 1 50 81Z\" fill=\"#3fb56b\"/><path d=\"M50 5"
  "2L25 66.500A29 29 0 0 1 25 37.500Z\" fill=\"#3a83ee\"/><path d=\"M44 1"
  "4H56L50 26Z\" fill=\"#7a1f1f\"/></g><rect x=\".6\" y=\".6\" width=\"98.800"
  "\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opa"
  "city=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "wordsearch", "1.0", "Word Search",
  "games",
  "Ten words, hidden in all directions",
  "Ten words are hidden among the letters: across, down, aslant, and "
  "backwards too. Drag from the first letter of one to its last, or c"
  "lick the two. What you find is crossed off and colored in. N makes"
  " another.",
  1, 7622, {
    0x45, 0x6d, 0x9a, 0x10, 0xde, 0x4f, 0x0d, 0xb5,
    0xcf, 0x78, 0x4a, 0xe1, 0x41, 0x89, 0xe9, 0x0d,
    0x6f, 0x64, 0x5a, 0x51, 0xa9, 0x7b, 0xa9, 0xb8,
    0xb6, 0x31, 0x67, 0x96, 0x06, 0x82, 0x10, 0xd3,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#45a3c8\"/><stop offset=\"1\" sto"
  "p-color=\"#2a3f9e\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><path d=\"M26 34H50M26 50H42M26 66H46\" stroke=\"#f"
  "ff\" stroke-opacity=\".6\" stroke-width=\"6\" stroke-linecap=\"round\"/><"
  "circle cx=\"62\" cy=\"50\" r=\"14\" stroke=\"#ffd34d\" stroke-width=\"6\" fi"
  "ll=\"none\"/><path d=\"M72 61L82 73\" stroke=\"#ffd34d\" stroke-width=\"7"
  "\" stroke-linecap=\"round\"/></g><rect x=\".6\" y=\".6\" width=\"98.800\" h"
  "eight=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" stroke-opacit"
  "y=\".22\" stroke-width=\"1.200\"/></svg>"
},
{ "worldclock", "1.0", "World Clock",
  "apps",
  "What time is it over there?",
  "Thirty cities. Say which one you are in, and it shows the time in "
  "all those you have picked, whether it is day or night there, and i"
  "f it is already tomorrow. Drag the line of hours to find a time th"
  "at suits everybody. It knows about summer time.",
  9, 7594, {
    0x50, 0xf6, 0x82, 0x55, 0xce, 0x46, 0xeb, 0x42,
    0xec, 0xbd, 0x61, 0x5c, 0x28, 0x96, 0x0e, 0xb8,
    0xa2, 0xfc, 0x19, 0x9b, 0x47, 0x82, 0x4e, 0xe2,
    0x4a, 0x64, 0x05, 0x72, 0xc2, 0x3c, 0x25, 0xa9,
  },
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><cli"
  "pPath id=\"t\"><rect width=\"100\" height=\"100\" rx=\"29\"/></clipPath><g"
  " clip-path=\"url(#t)\"><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"0\" "
  "y2=\"1\"><stop offset=\"0\" stop-color=\"#1f3f8a\"/><stop offset=\"1\" sto"
  "p-color=\"#0a1530\"/></linearGradient><rect width=\"100\" height=\"100\""
  " fill=\"url(#bg)\"/><circle cx=\"50\" cy=\"50\" r=\"30\" fill=\"#fff\" /><pa"
  "th d=\"M50 30V50L63 58\" stroke=\"#1f3f8a\" stroke-width=\"6\" fill=\"non"
  "e\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/><path d=\"M50 20"
  "A30 30 0 0 1 50 80Z\" fill=\"#1f3f8a\" fill-opacity=\".22\"/><circle cx"
  "=\"50\" cy=\"50\" r=\"4\" fill=\"#ff7a4a\"/></g><rect x=\".6\" y=\".6\" width="
  "\"98.800\" height=\"98.800\" rx=\"28.400\" fill=\"none\" stroke=\"#fff\" str"
  "oke-opacity=\".22\" stroke-width=\"1.200\"/></svg>"
},
};
const int store_count = sizeof(store_apps) / sizeof(store_apps[0]);
