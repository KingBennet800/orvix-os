/* Orvix OS - the Start menu (start.c) */
#ifndef START_H
#define START_H

int  start_is_open(void);
void start_show(void);
void start_hide(void);
void start_rect(struct rect *r);	/* all of it, for repainting */
void start_draw(void);
void start_poll(void);			/* while it unfolds */
void start_key(int key);
void start_hover(int mx, int my);
int  start_press(int mx, int my, int right);	/* 0: not on it */
void start_wheel(int notches);

/* What it needs of the dock (gui.c) */
int  dock_keeps(int i);			/* entry i of the rail */
void dock_keep(int i, int on);
void dock_stroke(int k, struct rect *r);	/* of the mark */
int  rail_group(int i);
void rail_tile(int i, int cx, int cy, int size, int locked);
void gui_tidy(void);

#endif
