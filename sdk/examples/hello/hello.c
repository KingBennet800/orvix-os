#include "orvix.h"

static const struct ox_api *ox;
static int clicks;

static void draw(void)
{
	char s[40];
	int w, h;

	ox->size(&w, &h);
	ox->text(24, 24, "Hello", OX_FONT_TITLE, ox->color(OX_TEXT));
	ox->format(s, sizeof(s), "Clicked %d time%s", clicks,
		   clicks == 1 ? "" : "s");
	ox->text(24, 62, s, OX_FONT, ox->color(OX_TEXT_2));
	ox->button(24, h - 54, 100, 30, "Click me", OX_BTN_PRIMARY, 1);
}

static void click(int x, int y, int down, int twice)
{
	int w, h;

	(void)twice;
	ox->size(&w, &h);
	if (down && x >= 24 && x < 124 && y >= h - 54 && y < h - 24) {
		clicks++;
		ox->redraw();
	}
}

void ox_main(const struct ox_api *api)
{
	static struct ox_app app;

	ox = api;
	app.title = "Hello";
	app.w = 320;
	app.h = 200;
	app.draw = draw;
	app.click = click;
	ox->open(&app);
}
