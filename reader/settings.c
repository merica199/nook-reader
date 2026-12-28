/*
 * Settings, on three pages:
 *
 *   Reading  text size, font, line spacing, margins, and a paragraph
 *            laid out by the same engine with the same settings, so
 *            it shows exactly what a book will look like. These are
 *            the defaults every book follows; with a book open,
 *            "For: This book" gives that book its own instead, kept
 *            with it in the state file
 *
 *   Device   dark mode, brightness, sleep after (the screen dims
 *            10 seconds before), 12 or 24 hour clock, setting the
 *            date and time, the passcode
 *
 *   Advanced USB debugging, the screen's refresh rate (90 or 60
 *            times a second), and a seven-minute test of where the
 *            power goes
 *
 * Rows the device can't do (no backlight, no clock to set) are left
 * off. Every setting is an index into a list of choices here, so the
 * state file never holds a value the code can't use.
 */
#include <stdio.h>
#include <string.h>
#include "app.h"

#ifndef MR_VERSION
#define MR_VERSION "unknown"
#endif

/* ---- the choices ---- */

/*
 * The state file saves an index into this list, so new sizes go on
 * the end: an old index must keep meaning the same size.
 */
static const float sizes_pt[] = {
	7, 8, 9, 10, 11, 12, 14, 16, 18, 20, 24, 28
};
#define N_SIZES (int)(sizeof sizes_pt / sizeof *sizes_pt)
/*
 * The page margins, in screen pixels, so they stay put at every text
 * size. MuPDF's own page margins are switched off (page_css): they're
 * in em, so they grew with the text, to 124 px a side at 28 pt.
 */
static const int margins_px[] = { 32, 48, 72 };
static const char page_css[] = "@page { margin: 0 !important; }";

/*
 * A word wider than the whole line (a password hash, words joined by
 * underscores) had nowhere to break, so it ran off the right edge of
 * the screen. overflow-wrap: break-word lets MuPDF break it at the
 * last letter that fits, the way browsers do. It only acts on a word
 * that can't fit on a line of its own, so ordinary text lays out the
 * same as before. (docs/notes.md, text off the page.)
 */
static const char wrap_css[] =
	"* { overflow-wrap: break-word !important; }";

static const char *font_css[] = {
	"", "* { font-family: serif !important; }",
	"* { font-family: sans-serif !important; }",
};
static const char *spacing_css[] = {
	"", "* { line-height: 1.45 !important; }",
	"* { line-height: 1.75 !important; }",
};

/*
 * Sleep after this long untouched, the way Android (and so the Nook's
 * own software) does it: one setting, and the screen dims DIM_WARN_MS
 * before, as a warning a touch cancels.
 */
static const int sleep_s[] = { 30, 60, 120, 180, 300 };
static const char *sleep_names[] = {
	"30 seconds", "1 minute", "2 minutes", "3 minutes", "5 minutes",
};
#define DIM_WARN_MS 10000
static const char sleep_body[] =
	"The screen dims 10 seconds before. A touch keeps it awake.";
#define COUNT(a) (int)(sizeof a / sizeof *a)

static int clamp(int v, int lo, int hi)
{
	return v < lo ? lo : v > hi ? hi : v;
}

/* The book whose settings are in force, if it has its own. */
static mr_book *styled_book(struct app *a)
{
	if (!a->style_path)
		return NULL;
	for (int i = 0; i < a->lib.count; i++)
		if (a->lib.items[i].path == a->style_path)
			return a->lib.items[i].custom ? &a->lib.items[i]
						      : NULL;
	return NULL;
}

enum style_field { ST_SIZE, ST_FONT, ST_SPACING, ST_MARGIN };

/* One reading setting as it stands: the book's own, or the default. */
static int *style(struct app *a, enum style_field f)
{
	mr_book *b = styled_book(a);
	switch (f) {
	case ST_SIZE:
		return b ? &b->style.size : &a->lib.set.size;
	case ST_FONT:
		return b ? &b->style.font : &a->lib.set.font;
	case ST_SPACING:
		return b ? &b->style.spacing : &a->lib.set.spacing;
	default:
		return b ? &b->style.margin : &a->lib.set.margin;
	}
}

float setting_font_pt(struct app *a)
{
	return sizes_pt[clamp(*style(a, ST_SIZE), 0, N_SIZES - 1)];
}

int setting_margin_px(struct app *a)
{
	return margins_px[clamp(*style(a, ST_MARGIN), 0, 2)];
}

static int sleep_index(const struct app *a)
{
	return clamp(a->lib.set.sleep_after, 0, COUNT(sleep_s) - 1);
}

long long setting_sleep_ms(const struct app *a)
{
	return sleep_s[sleep_index(a)] * 1000LL;
}

long long setting_dim_ms(const struct app *a)
{
	return setting_sleep_ms(a) - DIM_WARN_MS;
}

/*
 * Hand MuPDF the user stylesheet for font and spacing. It's read when
 * a document's text is laid out, which is why leaving Settings
 * re-opens the book (ui_go).
 */
void apply_settings(struct app *a)
{
	char css[256];
	snprintf(css, sizeof css, "%s %s %s %s", page_css, wrap_css,
		 font_css[clamp(*style(a, ST_FONT), 0, 2)],
		 spacing_css[clamp(*style(a, ST_SPACING), 0, 2)]);
	fz_set_user_css(a->ctx, css);
}

/* ---- the rows ---- */

enum kind {
	STEP,	/* "-  value  +" */
	SEG,	/* one of a few choices, side by side */
	BUTTON,	/* opens another screen */
	PASS,	/* "Set", or "Change" and "Turn off" */
	PICK,	/* the choice now; tap for a box of them all */
};

enum row_id {
	R_FOR, R_SIZE, R_FONT, R_SPACING, R_MARGIN,
	R_DARK, R_LIGHT, R_SLEEP, R_CLOCK24, R_SETTIME, R_PASS, R_ADB,
	R_REFRESH, R_POWER,
};

struct row {
	enum row_id id;
	enum kind kind;
	const char *label;
	const char *seg[5];
};

static const struct row reading_rows[] = {
	{ R_FOR, SEG, "For", { "All books", "This book" } },
	{ R_SIZE, STEP, "Text size", { 0 } },
	{ R_FONT, SEG, "Font", { "Book", "Serif", "Sans" } },
	{ R_SPACING, SEG, "Line spacing", { "Book", "Wider", "Widest" } },
	{ R_MARGIN, SEG, "Margins", { "Narrow", "Medium", "Wide" } },
};

static const struct row device_rows[] = {
	{ R_DARK, SEG, "Dark mode", { "Off", "On" } },
	{ R_LIGHT, STEP, "Brightness", { 0 } },
	{ R_SLEEP, PICK, "Sleep after", { 0 } },
	{ R_CLOCK24, SEG, "Clock", { "2:05 PM", "14:05" } },
	{ R_SETTIME, BUTTON, "Date & time", { "Set" } },
	{ R_PASS, PASS, "Passcode", { 0 } },
};

static const struct row advanced_rows[] = {
	{ R_ADB, SEG, "USB debugging", { "Off", "On" } },
	{ R_REFRESH, SEG, "Refresh", { "90 Hz", "60 Hz" } },
	{ R_POWER, BUTTON, "Power use", { "Measure" } },
};

static const char power_body[] =
	"About 7 minutes. The screen goes dark and bright by itself; "
	"leave it until this box changes.";
static const char *power_ok[] = { "OK" };

static int has_light(struct app *a)
{
	return a->plat->light && a->plat->light(-1) >= 0;
}

/* The rows on the page showing, minus what this device can't do. */
static int page_rows(struct app *a, const struct row **out)
{
	const struct row *src = a->settings_page == 2 ? advanced_rows :
				a->settings_page == 1 ? device_rows :
				reading_rows;
	int n = a->settings_page == 2 ? COUNT(advanced_rows) :
		a->settings_page == 1 ? COUNT(device_rows) :
		COUNT(reading_rows);
	int k = 0;
	for (int i = 0; i < n; i++) {
		if (src[i].id == R_LIGHT && !has_light(a))
			continue;
		if (src[i].id == R_SETTIME && !a->plat->set_time)
			continue;
		if (src[i].id == R_ADB && !a->plat->adb)
			continue;
		if (src[i].id == R_POWER && !a->plat->power_test)
			continue;
		if (src[i].id == R_REFRESH && !a->plat->refresh)
			continue;
		/* "For: this book" only with a book open */
		if (src[i].id == R_FOR && !a->doc)
			continue;
		out[k++] = &src[i];
	}
	return k;
}

static int custom_now;	/* R_FOR's value, read from the open book */

static int *row_value(struct app *a, enum row_id id)
{
	switch (id) {
	case R_FOR:
		custom_now = styled_book(a) != NULL;
		return &custom_now;
	case R_SIZE:
		return style(a, ST_SIZE);
	case R_FONT:
		return style(a, ST_FONT);
	case R_SPACING:
		return style(a, ST_SPACING);
	case R_MARGIN:
		return style(a, ST_MARGIN);
	case R_DARK:
		return &a->lib.set.dark;
	case R_SLEEP:
		return &a->lib.set.sleep_after;
	case R_ADB:
		return &a->lib.set.adb;
	case R_REFRESH:
		return &a->lib.set.refresh;
	case R_CLOCK24:
		return &a->lib.set.clock24;
	default:
		return &a->lib.set.light;
	}
}

/* ---- layout ---- */

#define PAGES_Y (HEAD_H + 14)	/* the Reading / Device switch */
#define PAGES_H 56
#define ROW_TOP (PAGES_Y + PAGES_H + 10)
#define ROW_H 92
#define LABEL_W 180
#define CTRL_X (MARGIN + LABEL_W)
#define BTN_H 56

static int seg_count(const struct row *r)
{
	int n = 0;
	while (n < 5 && r->seg[n])
		n++;
	return n;
}

/*
 * Button i of row k: a segment, or for STEP rows 0 = minus and
 * 1 = plus, or the one BUTTON.
 */
static void btn_box(struct app *a, const struct row *r, int k, int i,
		    int *x, int *y, int *w)
{
	int ctrl_w = a->w - MARGIN - CTRL_X;
	*y = ROW_TOP + k * ROW_H + (ROW_H - BTN_H) / 2;
	if (r->kind == STEP) {
		*w = 72;
		*x = i == 0 ? CTRL_X : CTRL_X + ctrl_w - 72;
	} else if (r->kind == BUTTON) {
		*w = 140;
		*x = CTRL_X + ctrl_w - 140;
	} else if (r->kind == PICK) {
		*w = ctrl_w;
		*x = CTRL_X;
	} else if (r->kind == PASS) {
		/* two buttons at the right end, or one if no passcode */
		*w = 140;
		*x = CTRL_X + ctrl_w - (i == 0 ? 2 * 140 + 8 : 140);
	} else {
		int n = seg_count(r), gap = 8;
		*w = (ctrl_w - (n - 1) * gap) / n;
		*x = CTRL_X + i * (*w + gap);
	}
}

#define N_PAGES 3

static void page_box(struct app *a, int i, int *x, int *w)
{
	*w = (a->w - 2 * MARGIN - (N_PAGES - 1) * 8) / N_PAGES;
	*x = MARGIN + i * (*w + 8);
}

/* "Done" in the header, when a book is open: back to the page. */
static int done_hit(struct app *a, int x, int y)
{
	return a->doc && y < HEAD_H && x > a->w - 160;
}

/* ---- the preview ---- */

static const char preview_html[] =
	"<html><body><p>This is how your books will look. Change the "
	"size, font, spacing and margins above, and this paragraph "
	"follows along, set by the same engine that lays out the "
	"books.</p><p>The quick brown fox jumps over the lazy dog.</p>"
	"</body></html>";

static void draw_preview(struct app *a, int top, int bottom)
{
	fz_context *ctx = a->ctx;
	fz_buffer *buf = NULL;
	fz_document *doc = NULL;
	fz_page *page = NULL;
	fz_device *dev = NULL;
	fz_var(buf);
	fz_var(doc);
	fz_var(page);
	fz_var(dev);

	int m = setting_margin_px(a);
	int x = m, w = a->w - 2 * m, h = bottom - top - 16;
	if (h < 40)
		return;
	mr_fill(ctx, a->pix, 0, top, a->w, 1, MR_LIGHT);

	fz_try(ctx) {
		buf = fz_new_buffer_from_copied_data(ctx,
			(const unsigned char *)preview_html,
			strlen(preview_html));
		doc = fz_open_document_with_buffer(ctx, "text/html", buf);
		fz_layout_document(ctx, doc, w * 72.0f / SCREEN_DPI,
				   h * 72.0f / SCREEN_DPI,
				   setting_font_pt(a));
		page = fz_load_page(ctx, doc, 0);
		fz_matrix ctm = fz_concat(fz_scale(SCREEN_DPI / 72.0f,
						   SCREEN_DPI / 72.0f),
					  fz_translate(x, top + 8));
		dev = fz_new_draw_device(ctx, fz_identity, a->pix);
		fz_run_page(ctx, page, dev, ctm, NULL);
		fz_close_device(ctx, dev);
	}
	fz_always(ctx) {
		fz_drop_device(ctx, dev);
		fz_drop_page(ctx, page);
		fz_drop_document(ctx, doc);
		fz_drop_buffer(ctx, buf);
	}
	fz_catch(ctx)
		fprintf(stderr, "preview: %s\n", fz_caught_message(ctx));
}

/* ---- the screen ---- */

static void step_value(struct app *a, enum row_id id, char *buf,
		       size_t n)
{
	if (id == R_SIZE)
		snprintf(buf, n, "%g pt", setting_font_pt(a));
	else
		snprintf(buf, n, "%d%%", a->plat->light(-1));
}

void draw_settings(struct app *a)
{
	fz_context *ctx = a->ctx;
	const struct row *rows[10];
	char buf[32];

	fz_clear_pixmap_with_value(ctx, a->pix, MR_WHITE);
	ui_header_to(a, "Settings",
		     a->doc ? a->w - MARGIN - 126 : a->w - MARGIN);
	if (a->doc)
		ui_button(a, a->w - MARGIN - 110, 22, 110, 52, "Done", 0);

	static const char *pages[N_PAGES] = {
		"Reading", "Device", "Advanced"
	};
	for (int i = 0; i < N_PAGES; i++) {
		int x, w;
		page_box(a, i, &x, &w);
		ui_button(a, x, PAGES_Y, w, PAGES_H, pages[i],
			  i == a->settings_page);
	}

	int n = page_rows(a, rows);
	for (int k = 0; k < n; k++) {
		const struct row *r = rows[k];
		int y = ROW_TOP + k * ROW_H;
		mr_text(ctx, a->pix, MARGIN, y + ROW_H / 2 + 8, r->label,
			MR_BOLD, 22, MR_BLACK, LABEL_W - 8, MR_LEFT);

		int bx, by, bw;
		if (r->kind == STEP) {
			step_value(a, r->id, buf, sizeof buf);
			btn_box(a, r, k, 0, &bx, &by, &bw);
			ui_button(a, bx, by, bw, BTN_H, "-", 0);
			int mid = (CTRL_X + a->w - MARGIN) / 2;
			mr_text(ctx, a->pix, mid, by + BTN_H / 2 + 8, buf,
				MR_BOLD, 24, MR_BLACK, 0, MR_CENTER);
			btn_box(a, r, k, 1, &bx, &by, &bw);
			ui_button(a, bx, by, bw, BTN_H, "+", 0);
		} else if (r->kind == PICK) {
			btn_box(a, r, k, 0, &bx, &by, &bw);
			ui_button(a, bx, by, bw, BTN_H,
				  sleep_names[sleep_index(a)], 0);
		} else if (r->kind == PASS) {
			int on = a->lib.set.pass != 0;
			mr_text(ctx, a->pix, CTRL_X, ROW_TOP + k * ROW_H +
				ROW_H / 2 + 8, on ? "On" : "Off", MR_REGULAR,
				20, MR_GRAY, 60, MR_LEFT);
			if (on) {
				btn_box(a, r, k, 0, &bx, &by, &bw);
				ui_button(a, bx, by, bw, BTN_H, "Change", 0);
				btn_box(a, r, k, 1, &bx, &by, &bw);
				ui_button(a, bx, by, bw, BTN_H, "Turn off", 0);
			} else {
				btn_box(a, r, k, 1, &bx, &by, &bw);
				ui_button(a, bx, by, bw, BTN_H, "Set", 0);
			}
		} else if (r->kind == BUTTON) {
			/* the date and time now, then "Set"; or how long */
			char now[64];
			btn_box(a, r, k, 0, &bx, &by, &bw);
			if (r->id == R_SETTIME)
				ui_date_time(a, time(NULL), now, sizeof now);
			else
				snprintf(now, sizeof now, "7 minutes");
			mr_text(ctx, a->pix, CTRL_X, by + BTN_H / 2 + 8, now,
				MR_REGULAR, 20, MR_GRAY,
				bx - CTRL_X - 8, MR_LEFT);
			ui_button(a, bx, by, bw, BTN_H, r->seg[0], 0);
		} else {
			int cur = *row_value(a, r->id);
			for (int i = 0; i < seg_count(r); i++) {
				btn_box(a, r, k, i, &bx, &by, &bw);
				ui_button(a, bx, by, bw, BTN_H, r->seg[i],
					  i == cur);
			}
		}
		mr_fill(ctx, a->pix, MARGIN, y + ROW_H - 1,
			a->w - 2 * MARGIN, 1, MR_LIGHT);
	}

	if (a->settings_page == 0) {
		draw_preview(a, ROW_TOP + n * ROW_H + 8, a->h - TAB_H);
	} else {
		/* which build this is, so an update can be checked */
		snprintf(buf, sizeof buf, "Version %s", MR_VERSION);
		mr_text(ctx, a->pix, a->w / 2, a->h - TAB_H - 24, buf,
			MR_REGULAR, 18, MR_GRAY, 0, MR_CENTER);
	}
	ui_tabs(a);
	if (a->picking)
		ui_dialog(a, "Sleep after", sleep_body, sleep_names,
			  COUNT(sleep_s), sleep_index(a));
	if (a->power_box == 1)
		ui_dialog(a, "Measuring power", power_body, NULL, 0, -1);
	else if (a->power_box == 2)
		ui_dialog(a, "Power use", a->power_msg, power_ok, 1, 0);
}

/*
 * The power test (platform power_test): show that it's running, then
 * wait the seven minutes it takes, then show what it found. The idle
 * clock starts again afterwards, or the Nook would dim and sleep at
 * once.
 */
static void measure_power(struct app *a)
{
	int charging = 0;
	if (a->plat->battery && a->plat->battery(&charging) >= 0 &&
	    charging) {
		snprintf(a->status, sizeof a->status,
			 "Unplug it first: the test measures the battery");
		return;
	}
	a->power_box = 1;
	render_frame(a);
	a->plat->power_test(a->power_msg, sizeof a->power_msg);
	a->power_box = 2;
	a->last_input = app_now(a);
}

int on_settings(struct app *a, const struct action *act)
{
	const struct row *rows[10];
	if (act->type != ACT_TAP)
		return 0;
	int x = act->x, y = act->y;

	if (a->power_box) {
		/* the results: any tap closes them */
		a->power_box = 0;
		return 1;
	}
	if (a->picking) {
		/* a choice, or a tap outside to leave it as it was */
		int i = ui_dialog_hit(a, sleep_body, COUNT(sleep_s), x,
				      y);
		a->picking = 0;
		if (i >= 0) {
			a->lib.set.sleep_after = i;
			mr_library_save(&a->lib);
		}
		return 1;
	}

	enum mode to;
	if (ui_tab_hit(a, x, y, &to)) {
		if (to == MODE_SETTINGS)
			return 0;
		ui_go(a, to);
		return 1;
	}
	if (done_hit(a, x, y)) {
		ui_go(a, MODE_BOOK);
		return 1;
	}
	if (y >= PAGES_Y && y < PAGES_Y + PAGES_H) {
		int page = 0;
		for (int i = 1; i < N_PAGES; i++) {
			int px, pw;
			page_box(a, i, &px, &pw);
			if (x >= px)
				page = i;
		}
		if (page == a->settings_page)
			return 0;
		a->settings_page = page;
		return 1;
	}

	int n = page_rows(a, rows);
	int k = (y - ROW_TOP) / ROW_H;
	if (y < ROW_TOP || k >= n)
		return 0;
	const struct row *r = rows[k];

	int count = r->kind == SEG ? seg_count(r) :
		    r->kind == STEP || r->kind == PASS ? 2 : 1;
	if (r->kind == PICK) {
		int bx, by, bw;
		btn_box(a, r, k, 0, &bx, &by, &bw);
		if (y >= by && y < by + BTN_H) {
			a->picking = 1;
			return 1;
		}
		return 0;
	}
	for (int i = 0; i < count; i++) {
		int bx, by, bw;
		/* no passcode: only "Set" (button 1) is there to tap */
		if (r->kind == PASS && i == 0 && !a->lib.set.pass)
			continue;
		btn_box(a, r, k, i, &bx, &by, &bw);
		if (x < bx || x >= bx + bw || y < by || y >= by + BTN_H)
			continue;

		int *v = row_value(a, r->id);
		if (r->id == R_FOR) {
			mr_book *b = cur_book(a);
			if (!b || i == b->custom)
				return 0;
			if (i == 1) {
				/* start from what it looks like now */
				b->style.size = a->lib.set.size;
				b->style.font = a->lib.set.font;
				b->style.spacing = a->lib.set.spacing;
				b->style.margin = a->lib.set.margin;
				snprintf(a->status, sizeof a->status,
					 "Changes now apply to this book only");
			} else {
				snprintf(a->status, sizeof a->status,
					 "This book follows the defaults again");
			}
			b->custom = i;
			a->relayout = 1;
			apply_settings(a);
			mr_library_save(&a->lib);
			return 1;
		} else if (r->id == R_REFRESH) {
			if (i == *v)
				return 0;
			if (a->plat->refresh(i ? 60 : 90) != 0) {
				snprintf(a->status, sizeof a->status,
					 "Couldn't change the refresh rate");
				return 1;
			}
			*v = i;
			mr_library_save(&a->lib);
			return 1;
		} else if (r->id == R_ADB) {
			if (i == *v)
				return 0;
			if (a->plat->adb(i) != 0) {
				snprintf(a->status, sizeof a->status,
					 "Couldn't change USB debugging");
				return 1;
			}
			*v = i;
			mr_library_save(&a->lib);
			return 1;
		} else if (r->id == R_PASS) {
			if (!a->lib.set.pass)
				pass_settings(a, PASS_NEW);
			else
				pass_settings(a, i == 0 ? PASS_CHANGE
						        : PASS_OFF);
			return 1;
		} else if (r->id == R_SETTIME) {
			open_clock(a);
			return 1;
		} else if (r->id == R_POWER) {
			measure_power(a);
			return 1;
		} else if (r->id == R_LIGHT) {
			int now = a->plat->light(-1);
			*v = a->plat->light(now + (i ? 10 : -10));
		} else if (r->id == R_SIZE) {
			*v = clamp(*v + (i ? 1 : -1), 0, N_SIZES - 1);
		} else {
			*v = i;
		}

		/* only the Reading page changes how the text is laid out */
		if (a->settings_page == 0)
			a->relayout = 1;
		apply_settings(a);
		mr_library_save(&a->lib);
		return 1;
	}
	return 0;
}
