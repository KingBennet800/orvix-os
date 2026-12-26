/* Orvix OS - several desktops (desks.c), of which gui.c shows one */
#ifndef DESKS_H
#define DESKS_H

#define DESKS  4
#define MINI_W 72			/* a little screen */
#define MINI_H 45

/* gui.c */
int  gui_desk(void);			/* the one that is shown, from 0 */
void gui_desk_go(int n);
void gui_desk_send(struct window *w, int n);

void desks_draw(int x, int y, int lit);	/* all in a row; -1: none is lit */
int  desks_at(int x, int y, int mx, int my);
void desks_press(int x, int y, int mx, int my);
int  desks_drag(int mx, int my);	/* 1: a window is on the way */
void desks_release(int x, int y);
int  desks_in_use(void);		/* more than the first */

void desks_show(int from);		/* over the dock, for a moment */
void desks_hide(void);
void desks_rect(struct rect *r);
void desks_poll(void);
void desks_draw_hud(void);

#endif
