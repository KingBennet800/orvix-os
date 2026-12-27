/* Orvix OS - notices, and those there have been (notes.c) */
#ifndef NOTES_H
#define NOTES_H

/* Something has happened. It comes up in the top corner, and is kept to be
 * read later unless it only was of use right then. `opens` is what a click
 * on it brings up: a file, or ":" and what the Start menu calls it. */
enum { NOTE_PLAIN, NOTE_RINGS, NOTE_PASSING };
void gui_notice(const char *head, const char *body, int how,
		const char *opens);

int  notes_unread(void);
void notes_poll(void);			/* often */
void notes_watch(void);			/* once a second: what else is new */
void notes_print(void);			/* for the shell */

/* The one that has just come up */
int  notice_shown(void);
void notice_off(void);			/* at once */
void notice_rect(struct rect *r);
int  notice_press(int mx, int my);	/* 0: not on it */
void notice_draw(void);

/* The list of them, over the quick settings */
void notes_open(int yes);
void notes_rect(struct rect *r);	/* empty if it is not there */
void notes_draw(void);
int  notes_hover(int mx, int my);
int  notes_press(int mx, int my);	/* 0: not on it */
void notes_wheel(int by);
int  notes_key(int key);		/* 0: back to what is below it */
int  notes_enter(void);			/* by the keys; 0: nothing there */

/* pills.c */
void pill_bell(int struck, int x, int y, u32 ink);

#endif
