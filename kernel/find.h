/* Orvix OS - finding things (search.c)
 *
 * What Search and the Start menu have in common: a few letters in, a list
 * of what they could mean out, and what to do about the one chosen. */
#ifndef FIND_H
#define FIND_H

#define SE_MAX   24
#define SE_ROW   40
#define SE_WORDS 48

enum { SE_APP, SE_SUM, SE_PKG, SE_STORE, SE_FILE, SE_SETTING, SE_WEB };

struct hit {
	int  kind, id;
	char name[FS_NAME_MAX];		/* of a file, all of it */
	char note[64];
};

struct search {
	char text[SE_WORDS];
	struct hit hit[SE_MAX];
	int  n, sel, top;
};

void se_find(struct search *s);		/* what there is for s->text */
int  se_type(struct search *s, int key);	/* 1 if that changed it */
void se_step(struct search *s, int by, int rows);
void se_draw_row(const struct hit *h, int x, int y, int w, int sel);
void se_open(const struct hit *h, const char *words);

#endif
