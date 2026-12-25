/* Orvix OS - what goes between a store application and the kernel
 *
 * Applications have sdk/orvix.h; this is what is underneath it. The kernel
 * runs an application by starting it with one thing that happened, and the
 * application says when it is done with that. In between it can ask for
 * things with int 0x80: the number in EAX, and in EDX where the arguments
 * are. Everything else on the machine is out of its reach.
 */
#ifndef ORVIX_CALL_H
#define ORVIX_CALL_H

/* What happened: ox_event(what, a, b, c). */
enum { EV_INIT,				/* a: spare memory, b: how much */
       EV_DRAW, EV_KEY, EV_CLICK, EV_DRAG, EV_WHEEL, EV_TICK, EV_CLOSED,
       EV_PRESS,			/* a: key, b: down. Key 0: let go of all */
       EV_COUNT };

/* What can be asked for. Pointers have to be to its own memory. */
enum {
	SYS_DONE,			/* () wait for the next thing */
	SYS_OPEN,			/* title w h min_w min_h tick_ms has */
	SYS_CLOSE,			/* () */
	SYS_SIZE,			/* () w << 16 | h */
	SYS_REDRAW,			/* () */
	SYS_TICK,			/* ms */
	SYS_SHOW,			/* list bytes: what draw() drew */
	SYS_TEXT_W,			/* text font */
	SYS_TEXT_H,			/* font */
	SYS_COLOR,			/* which */
	SYS_READ,			/* name to size */
	SYS_WRITE,			/* name from size */
	SYS_REMOVE,			/* name */
	SYS_MS,				/* () */
	SYS_CLOCK,			/* struct ox_time * */
	SYS_RANDOM,			/* () */
	SYS_BEEP,			/* hz ms */
	SYS_LOG,			/* text */
	SYS_NOTICE,			/* text */
	SYS_KEYS,			/* () EV_PRESS from now on, not EV_KEY */
	SYS_SOUND,			/* pcm frames rate: how many wait */
	SYS_COUNT
};

/* A drawing is a list of these, each `op | words << 8` and then that many
 * words. The kernel looks it over once, keeps it, and paints it whenever
 * the window has to be painted, without the application. */
enum {
	OP_FILL,			/* x y w h color */
	OP_ROUND,			/* x y w h r color alpha */
	OP_FRAME,			/* x y w h r color thick */
	OP_LINE,			/* x0 y0 x1 y1 thick color */
	OP_CIRCLE,			/* x y r color */
	OP_TEXT,			/* x y font color text... */
	OP_BUTTON,			/* x y w h style enabled text... */
	OP_IMAGE,			/* x y w h sw sh pixels... */
	OP_SCREEN,			/* x y w h sw sh, 256 colors, bytes */
	OP_COUNT
};
#define OX_LIST_MAX (640u * 1024)	/* bytes */
#define OX_OPS_MAX  12000

#endif
