/* Orvix OS - the lock screen (lock.c) */
#ifndef LOCK_H
#define LOCK_H

void lock_init(void);			/* reads what is kept: locked, if so */
int  lock_has(void);			/* there is a password */
int  lock_on(void);			/* and it is wanted now */
void lock_now(void);			/* or asks for a password to be made */
void lock_text(void);			/* the same without a desktop */

/* While it is locked, all of these instead of the desktop's own */
void lock_draw(void);
void lock_rect(struct rect *r);		/* its frosted part */
void lock_key(int key);
void lock_press(int mx, int my);
void lock_touch(void);			/* somebody is there */
void lock_poll(void);

void app_password(void);		/* to make, change or remove it */

/* gui.c */
void gui_put_down(void);		/* menus, and what is being dragged */

#endif
