/* Orvix OS - what applications ask Files for (files.c) */
#ifndef _ORVIX_FILES_H
#define _ORVIX_FILES_H

#include "gui.h"
#include "icon.h"

#define MARK(i) (1u << ((i) - I_FOLDER))	/* for file_open() */

/* A window to choose with. `done` hears of a choice; if there is none, or
 * `owner` closes, it hears nothing. */
void file_open(struct window *owner, const char *dir, u32 marks,
	       void (*done)(struct window *owner, const char *path));
void file_save_as(struct window *owner, const char *like, const char *ext,
		  void (*done)(struct window *owner, const char *path));
void file_new_name(const char *dir, const char *stem, const char *ext,
		   char *out);
int  file_mark(const struct fs_file *f);	/* its picture, one of I_* */
void files_forget(struct window *owner);

#endif
