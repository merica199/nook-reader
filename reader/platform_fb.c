/*
 * Backend: the Nook itself, through plain Linux interfaces, so it
 * works the same under MyNook and under CyanogenMod with Android
 * paused (scripts/nook-run.sh):
 *
 *   screen    the framebuffer: /dev/graphics/fb0 (Android) or /dev/fb0
 *   input     evdev: /dev/input/event0 .. event15
 *   light     /sys/class/leds/lcd-backlight
 *   battery   /sys/class/power_supply/max17042-0 (the fuel gauge)
 *   sleep     /sys/power/state and wake_lock (Android's kernel)
 *   clock     settimeofday, and /dev/rtc0 for the hardware clock
 *   USB       /sys/class/android_usb/android0 (Android's USB gadget)
 *   updates   MyNook-update/ on the books drive, into the boot
 *             partition
 *
 * The panel is landscape (1024x600) and the reader is portrait
 * (600x1024), so frames turn a quarter turn on the way out and touches
 * turn back on the way in. If the picture comes out upside down, run
 * with MR_ROTATE=ccw to turn the other way.
 *
 * Buttons: n (KEY_HOME) is home; power is reported pressed and
 * released, so the reader can tell a press (sleep) from a hold (the
 * power-off menu). The volume buttons do nothing.
 *
 * MyNook's init sets MYNOOK=1. Without it (testing under Android),
 * sleep only turns the backlight off, "power off" just returns (the
 * reader then quits and the script restarts Android), and USB is
 * left to Android's own setup.
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <linux/netlink.h>
#include <linux/rtc.h>
#include <mupdf/fitz.h>
#include "platform.h"

static int native;	/* running as MyNook, not under Android */

/* Milliseconds on the monotonic clock, for the timing lines in the log. */
static long long mono_ms(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* When the last wake-up started; the first frame after it is timed. */
static long long woke_at = -1;

/* ---- screen ---- */

static int fb_fd = -1;
static uint8_t *fb_mem;
static size_t fb_len;
static struct fb_var_screeninfo var;
static struct fb_fix_screeninfo fix;

static int rotated;	/* panel is landscape, reader is portrait */
static int ccw;		/* turn the other way (MR_ROTATE=ccw) */
static int pw, ph;	/* the size the reader sees */

/*
 * One byte of red, green or blue to its bits in a screen pixel,
 * whatever the screen's format: three tables, OR'd together.
 */
static uint32_t lut_r[256], lut_g[256], lut_b[256];

static uint32_t pack(unsigned v, const struct fb_bitfield *f)
{
	return f->length ? (v >> (8 - f->length)) << f->offset : 0;
}

static int open_screen(void)
{
	const char *paths[] = { "/dev/graphics/fb0", "/dev/fb0" };
	for (size_t i = 0; i < 2 && fb_fd < 0; i++)
		fb_fd = open(paths[i], O_RDWR);
	if (fb_fd < 0) {
		perror("framebuffer");
		return -1;
	}
	if (ioctl(fb_fd, FBIOGET_VSCREENINFO, &var) != 0 ||
	    ioctl(fb_fd, FBIOGET_FSCREENINFO, &fix) != 0) {
		perror("framebuffer info");
		return -1;
	}
	if (var.bits_per_pixel != 16 && var.bits_per_pixel != 32) {
		fprintf(stderr, "framebuffer: %u bits per pixel, "
			"only 16 and 32 handled\n", var.bits_per_pixel);
		return -1;
	}

	fb_len = fix.smem_len;
	fb_mem = mmap(NULL, fb_len, PROT_READ | PROT_WRITE, MAP_SHARED,
		      fb_fd, 0);
	if (fb_mem == MAP_FAILED) {
		perror("framebuffer mmap");
		fb_mem = NULL;
		return -1;
	}

	/*
	 * RGB565 on the Nook: 5 bits red, 6 green, 5 blue. Each channel
	 * keeps its top bits. Opaque alpha (in the red table, so it's
	 * added once) if there is an alpha channel at all.
	 */
	for (unsigned v = 0; v < 256; v++) {
		lut_r[v] = pack(v, &var.red) | pack(255, &var.transp);
		lut_g[v] = pack(v, &var.green);
		lut_b[v] = pack(v, &var.blue);
	}

	rotated = var.xres > var.yres;
	pw = rotated ? var.yres : var.xres;
	ph = rotated ? var.xres : var.yres;
	const char *r = getenv("MR_ROTATE");
	ccw = r && strcmp(r, "ccw") == 0;

	fprintf(stderr, "screen: %ux%u, %u bpp, line %u bytes%s\n",
		var.xres, var.yres, var.bits_per_pixel, fix.line_length,
		rotated ? (ccw ? ", turned ccw" : ", turned cw") : "");
	return 0;
}

/*
 * Which portrait pixel (px, py) shows at panel pixel (lx, ly). Used
 * both ways: drawing walks the panel and asks which page pixel goes
 * there; a touch lands on the panel and asks which page pixel it hit.
 *
 * cw:  panel x runs down the page, panel y runs right to left
 *      (the top of the page is along the panel's left edge)
 * ccw: the opposite quarter turn
 */
static void from_panel(int lx, int ly, int *px, int *py)
{
	if (!rotated) {
		*px = lx;
		*py = ly;
	} else if (!ccw) {
		*px = pw - 1 - ly;
		*py = lx;
	} else {
		*px = ly;
		*py = ph - 1 - lx;
	}
}

static void fb_present(const unsigned char *rgb, int stride)
{
	int bpp = var.bits_per_pixel / 8;
	uint8_t *base = fb_mem + var.yoffset * fix.line_length +
			var.xoffset * bpp;

	/*
	 * Walk the panel row by row so writes to the framebuffer are
	 * sequential (it's uncached memory on many boards), and pick
	 * the matching portrait pixel for each.
	 */
	for (int ly = 0; ly < (int)var.yres; ly++) {
		uint8_t *row = base + ly * fix.line_length;
		for (int lx = 0; lx < (int)var.xres; lx++) {
			int px, py;
			from_panel(lx, ly, &px, &py);
			const unsigned char *p = rgb + py * stride + px * 3;
			uint32_t v = lut_r[p[0]] | lut_g[p[1]] | lut_b[p[2]];
			if (bpp == 2)
				((uint16_t *)row)[lx] = (uint16_t)v;
			else
				((uint32_t *)row)[lx] = v;
		}
	}
	/* some drivers only refresh on a pan; harmless elsewhere */
	ioctl(fb_fd, FBIOPAN_DISPLAY, &var);
	if (woke_at >= 0) {
		fprintf(stderr, "first frame after wake: %lld ms\n",
			mono_ms() - woke_at);
		woke_at = -1;
	}
}

/* ---- input ---- */

#define MAX_INPUTS 16

/*
 * The kernel's struct input_event, spelled out: two longs of
 * timestamp, then type, code, value. Using the C library's own struct
 * isn't safe here, because a 64-bit time_t (as in newer musl) would
 * make it bigger than what a 32-bit kernel writes.
 */
struct raw_event {
	unsigned long sec, usec;
	uint16_t type, code;
	int32_t value;
};

struct input {
	int fd;
	char name[64];		/* the driver's name, e.g. "cyttsp-i2c" */
	int logged;		/* raw events written to the log so far */
	int max_x, max_y;	/* touch ranges, to scale to the panel */
	/*
	 * Multitouch (protocol B) is like an array of per-finger slots:
	 * the driver says "now slot N", then that finger's fields. slot
	 * is the one being reported; finger is the slot of the finger
	 * being followed (-1: none). Whichever slot the first finger
	 * lands in is the one followed: the Nook's driver doesn't always
	 * use slot 0.
	 */
	int slot;
	int finger;
	int touching;
	int x, y;		/* raw position of the followed finger */
	int want_down, want_up, moved;
};

static struct input inputs[MAX_INPUTS];
/* the inputs, then one more: the kernel's uevents (see open_uevents) */
static struct pollfd polls[MAX_INPUTS + 1];
static int n_inputs;

static int abs_max(int fd, int code)
{
	struct input_absinfo info;
	if (ioctl(fd, EVIOCGABS(code), &info) != 0 || info.maximum <= 0)
		return 0;
	return info.maximum;
}

static void open_inputs(void)
{
	for (int i = 0; i < MAX_INPUTS; i++) {
		char path[32];
		snprintf(path, sizeof path, "/dev/input/event%d", i);
		int fd = open(path, O_RDONLY | O_NONBLOCK);
		if (fd < 0)
			continue;
		struct input *in = &inputs[n_inputs];
		memset(in, 0, sizeof *in);
		in->fd = fd;
		if (ioctl(fd, EVIOCGNAME(sizeof in->name - 1), in->name) < 0)
			snprintf(in->name, sizeof in->name, "?");
		/*
		 * The accelerometer isn't used, and outside Android it may
		 * stream readings nonstop: don't wake up for it.
		 */
		if (strstr(in->name, "accel")) {
			fprintf(stderr, "input: event%d %s: skipped\n", i,
				in->name);
			close(fd);
			continue;
		}
		/* the slot the driver is on now, not always 0 */
		struct input_absinfo slot;
		if (ioctl(fd, EVIOCGABS(ABS_MT_SLOT), &slot) == 0)
			in->slot = slot.value;
		in->finger = -1;
		/* the Nook's touchscreen is multitouch only */
		in->max_x = abs_max(fd, ABS_MT_POSITION_X);
		in->max_y = abs_max(fd, ABS_MT_POSITION_Y);
		if (!in->max_x)
			in->max_x = abs_max(fd, ABS_X);
		if (!in->max_y)
			in->max_y = abs_max(fd, ABS_Y);
		fprintf(stderr, "input: event%d %s, x 0-%d, y 0-%d\n", i,
			in->name, in->max_x, in->max_y);
		polls[n_inputs].fd = fd;
		polls[n_inputs].events = POLLIN;
		n_inputs++;
	}
	fprintf(stderr, "input: %d devices\n", n_inputs);
}

/* A small queue between the kernel's events and the reader's. */
#define QLEN 32
static mr_event queue[QLEN];
static int q_head, q_count;

static void push(mr_event_type type, int x, int y)
{
	mr_event e = { type, x, y };
	/* a newer move replaces an unread one: never fall behind */
	if (type == MR_EV_MOVE && q_count > 0) {
		mr_event *last = &queue[(q_head + q_count - 1) % QLEN];
		if (last->type == MR_EV_MOVE) {
			*last = e;
			return;
		}
	}
	if (q_count == QLEN)
		return;
	queue[(q_head + q_count++) % QLEN] = e;
}

/* Raw touch position to portrait screen pixels. */
static void touch_point(struct input *in, int *px, int *py)
{
	int lx = in->max_x ? in->x * ((int)var.xres - 1) / in->max_x
			   : in->x;
	int ly = in->max_y ? in->y * ((int)var.yres - 1) / in->max_y
			   : in->y;
	from_panel(lx, ly, px, py);
}

static void handle(struct input *in, const struct raw_event *ev)
{
	/*
	 * The first events from each device go in the log: the quickest
	 * way to tell "no touches arrive" from "touches are misread".
	 */
	if (in->logged < 40) {
		in->logged++;
		fprintf(stderr, "event %s: type %u code %u value %d\n",
			in->name, ev->type, ev->code, (int)ev->value);
	}
	switch (ev->type) {
	case EV_KEY:
		if (ev->code == KEY_POWER) {
			if (ev->value == 1)
				push(MR_EV_POWER, 0, 0);
			else if (ev->value == 0)
				push(MR_EV_POWER_UP, 0, 0);
			break;
		}
		if (ev->value != 1)	/* presses only, not repeats */
			break;
		switch (ev->code) {
		case KEY_HOME:
			push(MR_EV_HOME, 0, 0);
			break;
		/*
		 * Volume up and down do nothing yet: nothing makes a
		 * sound. (KEY_VOLUMEDOWN and KEY_VOLUMEUP, from the
		 * twl4030 keypad, are where to start if they ever should.)
		 */
		case BTN_TOUCH:
		case BTN_LEFT:
			in->want_down = 1;
			break;
		}
		if ((ev->code == BTN_TOUCH || ev->code == BTN_LEFT) &&
		    ev->value == 0)
			in->want_up = 1;
		break;

	case EV_ABS:
		switch (ev->code) {
		case ABS_MT_SLOT:
			in->slot = ev->value;
			break;
		case ABS_MT_TRACKING_ID:
			/*
			 * A finger lands (an id) or lifts (-1). Only the
			 * first finger down is followed; others are ignored
			 * until it lifts.
			 */
			if (ev->value >= 0 && in->finger < 0) {
				in->finger = in->slot;
				in->want_down = 1;
			} else if (ev->value < 0 && in->slot == in->finger) {
				in->finger = -1;
				in->want_up = 1;
			}
			break;
		case ABS_MT_POSITION_X:
			if (in->slot == in->finger) {
				in->x = ev->value;
				in->moved = 1;
			}
			break;
		case ABS_MT_POSITION_Y:
			if (in->slot == in->finger) {
				in->y = ev->value;
				in->moved = 1;
			}
			break;
		case ABS_X:	/* single-touch screens: one finger */
			in->x = ev->value;
			in->moved = 1;
			break;
		case ABS_Y:
			in->y = ev->value;
			in->moved = 1;
			break;
		}
		break;

	case EV_SYN:
		/*
		 * SYN_REPORT closes one snapshot of the finger: only now
		 * are x and y both current, so only now report.
		 */
		if (ev->code != SYN_REPORT)
			break;
		int px, py;
		touch_point(in, &px, &py);
		if (in->want_down && !in->touching) {
			push(MR_EV_DOWN, px, py);
			in->touching = 1;
		} else if (in->touching && in->moved) {
			push(MR_EV_MOVE, px, py);
		}
		if (in->want_up && in->touching) {
			push(MR_EV_UP, px, py);
			in->touching = 0;
		}
		in->want_down = in->want_up = in->moved = 0;
		break;
	}
}

/*
 * Plugging in: the kernel announces every change to a power supply
 * as a "uevent", a message on a netlink socket (a channel from the
 * kernel to programs). The battery's level changes all the time, so
 * only a change in charging or not counts, as MR_EV_CHARGER.
 */
static int uevent_fd = -1;
static int was_charging = -1;
static int fb_battery(int *charging);

/* the battery log (below): a line every 10 minutes while awake */
#define BATTERY_EVERY_MS (10 * 60 * 1000)
static long long battery_logged_at = -1;
static void log_battery(const char *why);

static void open_uevents(void)
{
	int fd = socket(AF_NETLINK, SOCK_DGRAM | SOCK_CLOEXEC,
			NETLINK_KOBJECT_UEVENT);
	struct sockaddr_nl sa = { .nl_family = AF_NETLINK, .nl_groups = 1 };
	if (fd < 0 || bind(fd, (struct sockaddr *)&sa, sizeof sa) != 0) {
		perror("uevents");
		if (fd >= 0)
			close(fd);
		return;
	}
	uevent_fd = fd;
	fb_battery(&was_charging);
}

static void read_uevents(void)
{
	char buf[4096];
	ssize_t n = recv(uevent_fd, buf, sizeof buf - 1, MSG_DONTWAIT);
	if (n <= 0)
		return;
	buf[n] = '\0';
	/* the message is NUL-separated KEY=value lines */
	int power = 0;
	for (char *p = buf; p < buf + n; p += strlen(p) + 1)
		if (strcmp(p, "SUBSYSTEM=power_supply") == 0)
			power = 1;
	if (!power)
		return;
	int charging = 0;
	fb_battery(&charging);
	/* in the log, to tell "no uevent" from "no change" */
	fprintf(stderr, "power supply changed at %lld ms: %s%s\n",
		mono_ms(), charging ? "plugged in" : "on battery",
		charging != was_charging ? "" : " (no change)");
	if (charging != was_charging) {
		was_charging = charging;
		log_battery(charging ? "plugged in" : "unplugged");
		push(MR_EV_CHARGER, 0, 0);
	}
}

static void fb_next_event(mr_event *ev, int timeout_ms)
{
	while (q_count == 0) {
		int n = n_inputs;
		if (uevent_fd >= 0) {
			polls[n].fd = uevent_fd;
			polls[n].events = POLLIN;
			n++;
		}
		int r = n ? poll(polls, n, timeout_ms) : -1;
		if (r < 0) {
			ev->type = MR_EV_QUIT;
			return;
		}
		/*
		 * Awake for a while: plugged in, the fuel gauge's
		 * uevents come every 30 seconds, so this runs often
		 * enough for a line every 10 minutes.
		 */
		if (mono_ms() - battery_logged_at >= BATTERY_EVERY_MS)
			log_battery("awake");
		/*
		 * Timed out. (Input that queues nothing, like a finger
		 * resting still, can stretch the wait a little past
		 * timeout_ms; the reader keeps its own deadline.)
		 */
		if (r == 0) {
			ev->type = MR_EV_TIMEOUT;
			return;
		}
		if (uevent_fd >= 0 && (polls[n_inputs].revents & POLLIN))
			read_uevents();
		for (int i = 0; i < n_inputs; i++) {
			if (!(polls[i].revents & POLLIN))
				continue;
			struct raw_event buf[64];
			ssize_t n = read(inputs[i].fd, buf, sizeof buf);
			for (ssize_t k = 0; k < n / (ssize_t)sizeof *buf;
			     k++)
				handle(&inputs[i], &buf[k]);
		}
	}
	*ev = queue[q_head];
	q_head = (q_head + 1) % QLEN;
	q_count--;
}

/* ---- sysfs files ---- */

static int read_int(const char *path)
{
	FILE *f = fopen(path, "r");
	int v = -1;
	if (f) {
		if (fscanf(f, "%d", &v) != 1)
			v = -1;
		fclose(f);
	}
	return v;
}

/* The file's first line, without its newline. "" if unreadable. */
static void read_line(const char *path, char *buf, size_t n)
{
	FILE *f = fopen(path, "r");
	buf[0] = '\0';
	if (f) {
		if (!fgets(buf, (int)n, f))
			buf[0] = '\0';
		fclose(f);
	}
	buf[strcspn(buf, "\n")] = '\0';
}

static int write_str(const char *path, const char *s)
{
	int fd = open(path, O_WRONLY);
	if (fd < 0)
		return -1;
	ssize_t n = write(fd, s, strlen(s));
	close(fd);
	return n == (ssize_t)strlen(s) ? 0 : -1;
}

/* ---- backlight ---- */

/* The LED-class backlight (checked on the Nook 2026-11-24: max 255). */
#define LIGHT_DIR "/sys/class/leds/lcd-backlight/"

static int light_raw(int level)
{
	char buf[16];
	snprintf(buf, sizeof buf, "%d\n", level);
	return write_str(LIGHT_DIR "brightness", buf);
}

static int fb_light(int percent)
{
	int max = read_int(LIGHT_DIR "max_brightness");
	if (max <= 0)
		return -1;
	if (percent >= 0) {
		/* never fully dark: 5% keeps the screen findable */
		if (percent < 5)
			percent = 5;
		if (percent > 100)
			percent = 100;
		if (light_raw(max * percent / 100) != 0)
			return -1;
	}
	int now = read_int(LIGHT_DIR "brightness");
	return now < 0 ? -1 : (now * 100 + max / 2) / max;
}

/* ---- battery ---- */

/* The MAX17042 fuel gauge (checked on the Nook 2026-11-24). */
#define BATTERY "/sys/class/power_supply/max17042-0/"

/*
 * "Charging" means plugged in, to a wall charger (ac) or a computer
 * (usb). Those two flags flip the moment power comes or goes; the fuel
 * gauge's own status line catches up seconds later, too late to tell
 * a plug-in from the uevent it causes.
 */
#define SUPPLY "/sys/class/power_supply/"

static int fb_battery(int *charging)
{
	int ac = read_int(SUPPLY "ac/online");
	int usb = read_int(SUPPLY "usb/online");
	if (ac >= 0 || usb >= 0) {
		*charging = ac > 0 || usb > 0;
	} else {
		char status[32];
		read_line(BATTERY "status", status, sizeof status);
		*charging = strcmp(status, "Charging") == 0 ||
			    strcmp(status, "Full") == 0;
	}
	return read_int(BATTERY "capacity");
}

/*
 * The battery log: a line at every sleep, wake and plug-in, and every
 * 10 minutes in between while awake, so the log shows how fast the
 * battery drains or charges, and on what:
 *
 *   battery 2026-11-29 07:52:55 wake: 54%, 3.856 V, -7 mA,
 *     2104.5 mAh, avg -9 mA, computer, limit 500 mA
 *
 * The current is the fuel gauge's, positive into the battery. The
 * charge left and the averaged current come only with MyNook's own
 * kernel (os/kernel/patches/0001-max17042-charge-and-average-
 * current.patch); the charge counts in 0.5 mAh steps, where the
 * percentage moves 40 mAh at a time. The
 * limit is the one the charger driver chose: 500 mA for a computer
 * or an ordinary cable, 1900 mA only when power also reaches the
 * charger's second ("DC") input (checked in the kernel's
 * max8903_charger.c, 2026-11-29).
 */
static void log_battery(const char *why)
{
	int pct = read_int(BATTERY "capacity");
	int uv = read_int(BATTERY "voltage_now");
	int ua = read_int(BATTERY "current_now");
	int ac = read_int(SUPPLY "ac/online");
	int usb = read_int(SUPPLY "usb/online");

	char when[32] = "?";
	time_t now = time(NULL);
	struct tm tm;
	if (localtime_r(&now, &tm))
		strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", &tm);

	/* MyNook's own kernel also gives the charge left, in 0.5 mAh
	 * steps, and the gauge's averaged current; CyanogenMod's kernel
	 * has neither, and the line goes without them. */
	char gauge[48] = "";
	int uah = read_int(BATTERY "charge_now");
	if (uah >= 0) {
		int avg = read_int(BATTERY "current_avg");
		snprintf(gauge, sizeof gauge, ", %d.%d mAh, avg %d mA",
			 uah / 1000, uah / 100 % 10, avg / 1000);
	}

	char source[48] = "on battery";
	if (ac > 0 || usb > 0) {
		int limit = read_int(ac > 0 ? SUPPLY "ac/current_avg"
					    : SUPPLY "usb/current_avg");
		snprintf(source, sizeof source, "%s, limit %d mA",
			 ac > 0 ? "wall charger" : "computer", limit);
	}
	fprintf(stderr, "battery %s %s: %d%%, %d.%03d V, %d mA%s, %s\n",
		when, why, pct, uv / 1000000, uv / 1000 % 1000,
		ua / 1000, gauge, source);
	battery_logged_at = mono_ms();
}

/* ---- sleep ---- */

/*
 * Android's kernel sleeps in two steps. Writing "mem" to
 * /sys/power/state runs the "early suspend" handlers (display and
 * backlight off) at once; the device then really suspends as soon as
 * no wake lock is held. MyNook's init takes the wake lock "mynook" at
 * boot, so letting go of it is what lets the device sleep. A button
 * wakes it; evdev holds its own wake lock until the reader has read
 * that press, and the reader takes "mynook" back before saying "on".
 *
 * It asks to suspend whether plugged in or not. 0.2.3 to 0.2.9 only
 * turned the backlight off while plugged in, the display kept
 * running, and the awake Nook used most of what a 500 mA charger
 * gives: 25% to 54% overnight (2026-11-28). Plugged in, the display
 * now powers down, but the kernel itself stays awake: twl4030-usb.c
 * holds "twl4030_musb_wake_lock" whenever USB power is present, a
 * wall charger included (B&N's 2011 code; checked 2026-11-29). What
 * the old design worked around:
 *
 *   - unplugging doesn't wake a suspended Nook (the uevent arrives at
 *     the next wake-up, checked 2026-11-24), so the charging icon is
 *     stale until then, when the reader reads it again;
 *   - USB was dead after a suspend while plugged in: the gadget is
 *     re-armed on waking (usb_rearm), and the reader never sleeps
 *     while its drive is shared (system.c).
 */
static int early;	/* "mem" written: the display is powered down */
static int deep;	/* really suspended: USB needs re-arming */
static int blanked;	/* the panel powered down (FBIOBLANK) */
static void usb_rearm(void);

static void on_alarm(int sig)
{
	(void)sig;
}

/*
 * Read one of Android's display-state files, which block until the
 * state they name. 0 once it's reached; -1 if the file isn't there or
 * ms milliseconds pass first (a timer signal interrupts the read), so
 * the reader never hangs on one.
 */
static int wait_sysfs(const char *path, int ms)
{
	char buf[16];
	int fd = open(path, O_RDONLY);
	if (fd < 0)
		return -1;
	struct sigaction sa = { .sa_handler = on_alarm }, old;
	struct itimerval it = { .it_value = {
		.tv_sec = ms / 1000, .tv_usec = ms % 1000 * 1000 } };
	struct itimerval off = { { 0, 0 }, { 0, 0 } };
	sigaction(SIGALRM, &sa, &old);	/* no SA_RESTART */
	setitimer(ITIMER_REAL, &it, NULL);
	ssize_t n = read(fd, buf, sizeof buf);
	setitimer(ITIMER_REAL, &off, NULL);
	sigaction(SIGALRM, &old, NULL);
	close(fd);
	return n > 0 ? 0 : -1;
}

/*
 * The screen off and on again, the way Android does it. "mem" starts
 * the early-suspend handlers; the touch controller's goes first (it
 * sends the chip to low power). When they reach "stop drawing",
 * wait_for_fb_sleep returns, and the reader powers the panel down
 * (FBIOBLANK, what Android's display service does at that moment).
 * That stops the display controller and switches off vdd_lcdtp
 * (GPIO 36), the 3.3 V supply the LCD and the touch controller share
 * (panel-boxer.c, board-encore-peripherals.c). Without it, the kernel
 * only puts an empty picture up (dsscomp_early_suspend) and the panel
 * and display controller run on, which is what 0.2.17 and earlier did
 * whenever the screen was off but the Nook awake: plugged in, or the
 * power test's "screen off" step (2026-11-30).
 *
 * Then the reader says it has stopped drawing, as Android's display
 * service does: reading wait_for_fb_wake marks it (fbearlysuspend.c),
 * and the timer cuts the read short, since that file otherwise blocks
 * until the next wake-up. Without the answer the kernel waits a full
 * second ("timeout waiting for userspace to stop drawing") before its
 * last step, dsscomp_early_suspend, which blanks the picture. A wake
 * inside that second let the blanking land after the screen was back:
 * it switched off the picture layer (overlay0, "gfx"), nothing turned
 * it on again, and the screen stayed lit but empty until a restart.
 * Seen on 2026-11-28 and twice on 2026-11-30, reproduced with a sleep
 * and a wake in the same second; overlay0/enabled read 0. So
 * screen_off also waits out that last step (it gives up after 500 ms,
 * gralloc.c) before it returns: a press meanwhile waits its turn.
 *
 * Waking, the panel comes back first, before "on": the touch driver's
 * wake-up (cyttsp_enable) restarts the chip, which needs the power
 * back. Powering the panel up takes about 300 ms (its reset and start
 * delays). Last, the picture layer is checked, and switched back on
 * if anything still left it off.
 */
#define BLANK_STEP_MS 600
#define GFX "/sys/devices/platform/omapdss/overlay0/enabled"

static void screen_off(void)
{
	long long t = mono_ms();
	write_str("/sys/power/state", "mem");
	if (wait_sysfs("/sys/power/wait_for_fb_sleep", 3000) != 0) {
		fprintf(stderr, "screen off: no stop-drawing signal\n");
		return;
	}
	if (ioctl(fb_fd, FBIOBLANK, FB_BLANK_POWERDOWN) != 0)
		perror("screen off: panel power down");
	else
		blanked = 1;
	long long down = mono_ms() - t;
	wait_sysfs("/sys/power/wait_for_fb_wake", 50);
	usleep(BLANK_STEP_MS * 1000);
	fprintf(stderr, "screen off: panel powered down after %lld ms\n",
		down);
}

static void screen_on(void)
{
	if (blanked) {
		long long t = mono_ms();
		if (ioctl(fb_fd, FBIOBLANK, FB_BLANK_UNBLANK) != 0)
			perror("screen on: panel power up");
		else
			fprintf(stderr, "screen on: panel powered up in "
				"%lld ms\n", mono_ms() - t);
		blanked = 0;
	}
	write_str("/sys/power/state", "on");
	/*
	 * Android's own signal that the display is really back (what its
	 * SurfaceFlinger waits for).
	 */
	wait_sysfs("/sys/power/wait_for_fb_wake", 5000);
	if (read_int(GFX) == 0) {
		int r = write_str(GFX, "1");
		fprintf(stderr, "screen on: the picture layer was off; "
			"switching it on %s\n", r == 0 ? "worked" : "failed");
	}
}

static void fb_sleep(int on)
{
	if (!on) {
		log_battery("sleep");
		light_raw(0);
		if (native) {
			screen_off();
			write_str("/sys/power/wake_unlock", "mynook");
			early = deep = 1;
		}
		return;
	}
	woke_at = mono_ms();
	if (!native || !early) {
		fprintf(stderr, "wake at %lld ms: backlight only\n",
			woke_at);
		log_battery("wake");
		return;
	}
	write_str("/sys/power/wake_lock", "mynook");
	screen_on();
	fprintf(stderr, "wake at %lld ms: display awake after %lld ms\n",
		woke_at, mono_ms() - woke_at);
	log_battery("wake");
	early = 0;
	if (deep) {
		deep = 0;
		usb_rearm();
	}
}

/* ---- power ---- */

/*
 * BusyBox init is process 1 under MyNook: SIGUSR2 asks it to power
 * off, SIGTERM to reboot, after unmounting everything (os/inittab).
 * A reboot lands in CyanogenMod, the bootloader's default.
 */
static void fb_power(int how)
{
	if (!native)
		return;
	sync();
	kill(1, how == MR_POWER_RESTART ? SIGTERM : SIGUSR2);
	for (;;)
		pause();	/* init stops us on its way down */
}

/* ---- clock ---- */

/*
 * The system clock, then the hardware clock (the TWL4030's RTC, kept
 * running by the battery). The RTC holds UTC, as Android left it;
 * the time zone is only for showing the time (TZ, from init).
 */
static int fb_set_time(time_t t)
{
	struct timeval tv = { .tv_sec = t };
	if (settimeofday(&tv, NULL) != 0)
		return -1;

	struct tm tm;
	gmtime_r(&t, &tm);
	struct rtc_time rt = {
		.tm_sec = tm.tm_sec, .tm_min = tm.tm_min,
		.tm_hour = tm.tm_hour, .tm_mday = tm.tm_mday,
		.tm_mon = tm.tm_mon, .tm_year = tm.tm_year,
	};
	int fd = open("/dev/rtc0", O_WRONLY);
	if (fd < 0)
		fd = open("/dev/rtc", O_WRONLY);
	if (fd < 0)
		return 0;	/* the system clock is set; RTC unknown */
	int r = ioctl(fd, RTC_SET_TIME, &rt);
	close(fd);
	return r == 0 ? 0 : -1;
}

/* ---- USB ---- */

/*
 * Android's USB gadget. MyNook's start-up (os/overlay/etc/init.d/rcS)
 * sets it up once as "mass_storage,adb", the way CyanogenMod's own
 * init.encore.usb.rc does, with the drive (lun0) empty: to a computer
 * it's a card reader with no card in it. Sharing the books is putting
 * the books partition in the slot; ejecting on the computer takes it
 * out again. Nothing re-enumerates, so adb stays connected throughout.
 */
#define USB "/sys/class/android_usb/android0/"
#define LUN USB "f_mass_storage/lun0/file"

static int sharing;

/*
 * After a real suspend the USB link may not come back by itself (it
 * didn't on 2026-11-24): switch the gadget off and on, as rcS set it
 * up, so plugging in afterwards connects again.
 */
static void usb_rearm(void)
{
	write_str(USB "enable", "0");
	write_str(USB "enable", "1");
}

/*
 * Sharing the books makes the gadget drop off the computer and come
 * back as a drive, within a second. On 2026-12-28 it didn't come back
 * (the controller logged "SetupEnd came in a wrong ep0stage"), and
 * the reader took that for an eject: it took the books back and
 * went to sleep, and the computer lost the Nook. A drop while the
 * computer's power is still on the cable and the drive was never
 * ejected is a glitch, not an eject: wait USB_RETRY_MS for it to come
 * back, then switch the gadget off and on (usb_rearm) and wait again,
 * up to USB_RETRIES times, before giving up the old way.
 */
#define USB_RETRY_MS 5000
#define USB_RETRIES 3
static long long usb_lost_at = -1;	/* when the drive dropped off */
static int usb_retries;

static int usb_hold_sharing(void)
{
	char s[256];
	long long now = mono_ms();
	if (usb_lost_at < 0) {
		usb_lost_at = now;
		fprintf(stderr, "usb: the drive dropped off the computer; "
			"waiting for it to come back\n");
		return 1;
	}
	if (now - usb_lost_at < USB_RETRY_MS)
		return 1;
	if (usb_retries >= USB_RETRIES) {
		fprintf(stderr, "usb: the drive didn't come back after %d "
			"tries; taking the books back\n", usb_retries);
		usb_lost_at = -1;
		usb_retries = 0;
		return 0;
	}
	usb_retries++;
	fprintf(stderr, "usb: the drive didn't come back; reconnecting "
		"(try %d of %d)\n", usb_retries, USB_RETRIES);
	usb_rearm();
	/* the drive should survive the switch; put it back if not */
	read_line(LUN, s, sizeof s);
	const char *dev = getenv("MYNOOK_BOOKS_DEV");
	if (!s[0] && dev && write_str(LUN, dev) != 0)
		perror("share books again");
	usb_lost_at = now;
	return 1;
}

static int fb_usb_state(void)
{
	char s[32];
	if (!native)
		return MR_USB_NONE;
	read_line(USB "state", s, sizeof s);
	/* CONFIGURED: a computer, not just a charger, set the port up */
	if (strcmp(s, "CONFIGURED") != 0) {
		/* still on the computer's power, and never ejected */
		char lun[256];
		read_line(LUN, lun, sizeof lun);
		if (sharing && lun[0] &&
		    read_int(SUPPLY "usb/online") > 0 &&
		    usb_hold_sharing())
			return MR_USB_SHARING;
		usb_lost_at = -1;
		usb_retries = 0;
		return MR_USB_NONE;
	}
	if (usb_lost_at >= 0) {
		fprintf(stderr, "usb: the drive is back\n");
		usb_lost_at = -1;
		usb_retries = 0;
	}
	if (sharing) {
		/* ejecting on the computer empties the drive */
		read_line(LUN, s, sizeof s);
		if (s[0])
			return MR_USB_SHARING;
	}
	return MR_USB_COMPUTER;
}

static int fb_usb_share(int on)
{
	const char *dev = getenv("MYNOOK_BOOKS_DEV");
	const char *dir = getenv("MYNOOK_BOOKS_DIR");
	if (!native || !dev || !dir)
		return -1;
	if (on) {
		/* the books can't be mounted here and there at once */
		sync();
		if (umount(dir) != 0 && errno != EINVAL) {
			perror("unmount books");
			return -1;
		}
		if (write_str(LUN, dev) != 0) {
			perror("share books");
			mount(dev, dir, "vfat", MS_NOATIME,
			      "utf8,shortname=mixed");
			return -1;
		}
		sharing = 1;
		return 0;
	}
	write_str(LUN, "\n");
	sharing = 0;
	if (mount(dev, dir, "vfat", MS_NOATIME, "utf8,shortname=mixed")
	    != 0) {
		perror("mount books");
		return -1;
	}
	return 0;
}

/* ---- updates ---- */

/*
 * A new MyNook arrives in MyNook-update/ at the top of the books drive
 * (scripts/nook-update.sh puts it there), as one image or both, each
 * with its SHA-256 as shasum prints it:
 *
 *   uAltRam, uAltRam.sha256   the system, from scripts/build-os.sh
 *   uAltImg, uAltImg.sha256   the kernel, from scripts/build-kernel.sh
 *
 * Each is checked (a U-Boot header of the right type, then the hash),
 * written to the boot partition under a new name, read back and
 * checked again, and only once every one has passed are they swapped
 * in. Each version replaced stays as .old (the one before that is
 * deleted first, for room). The update files are deleted before the
 * restart, so nothing installs twice.
 */
#define UPDATE_DIR "MyNook-update"
#define BOOT_DEV "/dev/mmcblk0p1"
#define BOOT_DIR "/mnt/boot"

/* The images an update can carry, with their U-Boot image types. */
static const struct {
	const char *name;
	unsigned char type;	/* the header's byte 30 */
} images[] = {
	{ "uAltRam", 3 },	/* ramdisk: the system */
	{ "uAltImg", 2 },	/* kernel */
};
#define N_IMAGES (int)(sizeof images / sizeof images[0])

/* The SHA-256 of a file as 64 hex digits; -1 if unreadable. */
static int file_sha256(const char *path, char hex[65])
{
	FILE *f = fopen(path, "rb");
	if (!f)
		return -1;
	fz_sha256 sha;
	unsigned char buf[65536], d[32];
	size_t n;
	fz_sha256_init(&sha);
	while ((n = fread(buf, 1, sizeof buf, f)) > 0)
		fz_sha256_update(&sha, buf, n);
	int bad = ferror(f);
	fclose(f);
	if (bad)
		return -1;
	fz_sha256_final(&sha, d);
	for (int i = 0; i < 32; i++)
		snprintf(hex + 2 * i, 3, "%02x", d[i]);
	return 0;
}

/* Copy src to dst and push it to the disk. 0 on success. */
static int copy_file(const char *src, const char *dst)
{
	FILE *in = fopen(src, "rb");
	FILE *out = in ? fopen(dst, "wb") : NULL;
	int ok = in && out;
	unsigned char buf[65536];
	size_t n;
	while (ok && (n = fread(buf, 1, sizeof buf, in)) > 0)
		ok = fwrite(buf, 1, n, out) == n;
	ok = ok && !ferror(in) && fflush(out) == 0 &&
	     fsync(fileno(out)) == 0;
	if (in)
		fclose(in);
	if (out && fclose(out) != 0)
		ok = 0;
	return ok ? 0 : -1;
}

/* Path of one file: dir/name plus suffix ("" for none). */
static void upd_path(char *p, size_t n, const char *dir,
		     const char *name, const char *suffix)
{
	snprintf(p, n, "%s/%s%s", dir, name, suffix);
}

/*
 * One image on the drive, checked: a U-Boot header (27 05 19 56) of
 * the type given, matching its .sha256. 0 if good, with its hash in
 * want; otherwise the reason in msg.
 */
static int check_image(const char *img, const char *sum,
		       unsigned char type, char want[80],
		       char *msg, size_t n)
{
	char got[65];

	/* the expected hash: the first 64 characters of the .sha256 */
	want[0] = '\0';
	read_line(sum, want, 80);
	want[64] = '\0';
	if (strlen(want) != 64) {
		snprintf(msg, n, "Update refused: no checksum file");
		return -1;
	}

	unsigned char head[32] = { 0 };
	FILE *f = fopen(img, "rb");
	if (f) {
		if (fread(head, 1, sizeof head, f) != sizeof head)
			head[0] = 0;
		fclose(f);
	}
	if (memcmp(head, "\x27\x05\x19\x56", 4) != 0 || head[30] != type) {
		snprintf(msg, n, "Update refused: not a MyNook image");
		return -1;
	}
	if (file_sha256(img, got) != 0 || strcasecmp(got, want) != 0) {
		snprintf(msg, n, "Update refused: the file is damaged. "
			 "Copy it again.");
		return -1;
	}
	return 0;
}

static int fb_update(int install, char *msg, size_t n)
{
	const char *drive = getenv("MYNOOK_BOOKS_DIR");
	char dir[512], img[N_IMAGES][600], sum[N_IMAGES][600];
	char want[N_IMAGES][80], p[600], q[600], got[65];
	int have[N_IMAGES] = { 0 }, any = 0;
	if (!native || !drive)
		return 0;
	snprintf(dir, sizeof dir, "%s/" UPDATE_DIR, drive);
	for (int i = 0; i < N_IMAGES; i++) {
		upd_path(img[i], sizeof img[i], dir, images[i].name, "");
		upd_path(sum[i], sizeof sum[i], dir, images[i].name,
			 ".sha256");
		have[i] = access(img[i], F_OK) == 0;
		any |= have[i];
	}
	if (!any)
		return 0;
	if (!install)
		return 1;

	/* everything is checked before anything is written */
	off_t need = 1 << 20;	/* a megabyte to spare */
	for (int i = 0; i < N_IMAGES; i++) {
		struct stat st;
		if (!have[i])
			continue;
		if (check_image(img[i], sum[i], images[i].type, want[i],
				msg, n) != 0)
			return -1;
		if (stat(img[i], &st) == 0)
			need += st.st_size;
	}

	mkdir(BOOT_DIR, 0755);
	if (mount(BOOT_DEV, BOOT_DIR, "vfat", 0, NULL) != 0) {
		snprintf(msg, n, "Update failed: no boot partition (%s)",
			 strerror(errno));
		return -1;
	}
	/* room: the versions two back go, then there must be space */
	for (int i = 0; i < N_IMAGES; i++) {
		if (!have[i])
			continue;
		upd_path(p, sizeof p, BOOT_DIR, images[i].name, ".old");
		unlink(p);
	}
	struct statvfs fs;
	int room = statvfs(BOOT_DIR, &fs) == 0 &&
		   (off_t)fs.f_bavail * (off_t)fs.f_frsize >= need;
	int ok = room, swapped = 0;

	/* each written as .new, read back and checked */
	for (int i = 0; ok && i < N_IMAGES; i++) {
		if (!have[i])
			continue;
		upd_path(p, sizeof p, BOOT_DIR, images[i].name, ".new");
		ok = copy_file(img[i], p) == 0 &&
		     file_sha256(p, got) == 0 &&
		     strcasecmp(got, want[i]) == 0;
	}
	/* then swapped in, the current one kept as .old */
	for (int i = 0; i < N_IMAGES; i++) {
		if (!have[i])
			continue;
		upd_path(p, sizeof p, BOOT_DIR, images[i].name, ".new");
		upd_path(q, sizeof q, BOOT_DIR, images[i].name, "");
		if (!ok) {
			unlink(p);
			continue;
		}
		char old[600];
		upd_path(old, sizeof old, BOOT_DIR, images[i].name, ".old");
		rename(q, old);
		if (rename(p, q) != 0) {
			/* put the current one back */
			rename(old, q);
			ok = 0;
		} else {
			swapped++;
		}
		fprintf(stderr, "update: %s %s\n", images[i].name,
			ok ? "installed" : "failed");
	}
	sync();
	umount(BOOT_DIR);
	if (!room) {
		snprintf(msg, n, "Update failed: no room on the boot "
			 "partition; the current version is unchanged");
		return -1;
	}
	if (!ok) {
		snprintf(msg, n, swapped ?
			 "Update only partly installed; restart, and if "
			 "MyNook won't start, see the user guide" :
			 "Update failed writing the boot partition; "
			 "the current version is unchanged");
		return -1;
	}

	/* never install the same update twice */
	for (int i = 0; i < N_IMAGES; i++) {
		if (!have[i])
			continue;
		unlink(img[i]);
		unlink(sum[i]);
	}
	sync();
	snprintf(msg, n, "MyNook updated. Restarting...");
	return 1;
}

/* ---- USB debugging ---- */

/* MyNook's helper does it: os/overlay/usr/bin/mynook-adb. */
static int fb_adb(int on)
{
	if (!native)
		return -1;
	return system(on ? "/usr/bin/mynook-adb on"
			 : "/usr/bin/mynook-adb off") == 0 ? 0 : -1;
}

/* ---- measuring power ---- */

/*
 * Where the power goes while reading: the battery's current with the
 * picture as it is, with the backlight off and at full, with the
 * display powered down while the Nook stays awake (screen_off, as in
 * sleep, while the reader keeps its wake lock; the touch controller
 * is off too, on the panel's supply), and with the panel refreshed
 * less often. The differences split the total into backlight,
 * display and everything else. It ends as it started, so drift over
 * the seven minutes shows.
 *
 * The current is the fuel gauge's AverageCurrent (current_avg, MyNook's
 * kernel only), read live. The gauge averages over several seconds,
 * so each step waits SETTLE_S before taking SAMPLES readings a second
 * apart. (current_now won't do: the driver refreshes it only every 30
 * seconds, max17042_battery.c MONITOR_PERIOD.)
 *
 * The refresh rate: the panel's timings (TIMINGS) are a 72 MHz pixel
 * clock over a 1250 x 640 frame, blanking included, so 90 frames a
 * second (checked 2026-11-30). Each frame, the display controller
 * reads the whole picture from memory and the panel redraws it. 48 and
 * 36 MHz are 60 and 45 frames a second, and the display clock (144
 * MHz) divided by 3 and 4, so the controller can make them exactly.
 * The driver checks new timings and applies them to the running
 * display (dpi_set_timings); each step puts the old ones back.
 */
#define SETTLE_S 40
#define SAMPLES 20
#define TIMINGS "/sys/devices/platform/omapdss/display0/timings"

static const struct {
	const char *name;
	int light;	/* -1: as it was, -2: full, else this level */
	int display;	/* 0: powered down, the Nook awake */
	int khz;	/* pixel clock; 0: as it was */
} power_steps[] = {
	{ "as you read", -1, 1, 0 },
	{ "light off", 0, 1, 0 },
	{ "light full", -2, 1, 0 },
	{ "screen off", 0, 0, 0 },
	{ "60 Hz", -1, 1, 48000 },
	{ "45 Hz", -1, 1, 36000 },
	{ "as you read again", -1, 1, 0 },
};
#define N_POWER_STEPS (int)(sizeof power_steps / sizeof *power_steps)
#define NOT_MEASURED (-100000)

static int plugged(void)
{
	return read_int(SUPPLY "ac/online") > 0 ||
	       read_int(SUPPLY "usb/online") > 0;
}

/* Throw away input that came during the test: no stray taps after. */
static void drop_input(void)
{
	struct raw_event buf[64];
	for (int i = 0; i < n_inputs; i++)
		while (read(inputs[i].fd, buf, sizeof buf) > 0)
			;
}

/*
 * The panel's timings with another pixel clock: "72000,1024/..."
 * becomes "48000,1024/...". 0 if written.
 */
static int set_pixel_clock(const char *timings, int khz)
{
	const char *rest = strchr(timings, ',');
	char buf[96];
	if (!rest)
		return -1;
	snprintf(buf, sizeof buf, "%d%s\n", khz, rest);
	return write_str(TIMINGS, buf);
}

/* One result for the box: the number, or "n/a". */
static const char *ma_text(int v, char *buf, size_t n)
{
	if (v == NOT_MEASURED)
		snprintf(buf, n, "n/a");
	else
		snprintf(buf, n, "%d", v);
	return buf;
}

static int fb_power_test(char *res, size_t n)
{
	if (!native || access(BATTERY "current_avg", R_OK) != 0) {
		snprintf(res, n, "This system can't read the battery's "
			 "current. It needs MyNook's own kernel.");
		return -1;
	}
	if (plugged()) {
		snprintf(res, n, "Unplug it first: the test measures what "
			 "the battery gives.");
		return -1;
	}

	int was = read_int(LIGHT_DIR "brightness");
	int max = read_int(LIGHT_DIR "max_brightness");
	char timings[96];
	read_line(TIMINGS, timings, sizeof timings);
	int ma[N_POWER_STEPS];
	int ok = 1;
	log_battery("power test start");
	fprintf(stderr, "power test: panel timings %s\n", timings);
	for (int s = 0; s < N_POWER_STEPS && ok; s++) {
		int lv = power_steps[s].light;
		int khz = power_steps[s].khz;
		ma[s] = NOT_MEASURED;
		if (khz && set_pixel_clock(timings, khz) != 0) {
			fprintf(stderr, "power test: %s: couldn't set the "
				"timings\n", power_steps[s].name);
			continue;
		}
		light_raw(lv == -1 ? was : lv == -2 ? max : lv);
		if (!power_steps[s].display)
			screen_off();
		sleep(SETTLE_S);
		long long sum = 0;
		for (int k = 0; k < SAMPLES; k++) {
			sum += read_int(BATTERY "current_avg");
			sleep(1);
		}
		if (!power_steps[s].display)
			screen_on();
		if (khz)
			write_str(TIMINGS, timings);
		/* the gauge counts current into the battery as positive */
		ma[s] = (int)(-sum / SAMPLES / 1000);
		fprintf(stderr, "power test: %s: %d mA\n",
			power_steps[s].name, ma[s]);
		ok = !plugged();
	}
	light_raw(was);
	log_battery("power test end");
	drop_input();

	if (!ok) {
		snprintf(res, n, "Plugged in during the test, so the "
			 "numbers are off. Unplug and try again.");
		return -1;
	}
	char t[N_POWER_STEPS][12];
	for (int s = 0; s < N_POWER_STEPS; s++)
		ma_text(ma[s], t[s], sizeof t[s]);
	snprintf(res, n, "As you read: %s mA. Light off: %s, light "
		 "full: %s. Screen off: %s. At 60 Hz: %s, at 45 Hz: %s. "
		 "Again as you read: %s.",
		 t[0], t[1], t[2], t[3], t[4], t[5], t[6]);
	return 0;
}

/*
 * The refresh rate as a setting: 90 Hz, the panel's own (72 MHz), or
 * 60 Hz (48 MHz), which the power test measured at 48 mA less while
 * reading (2026-11-30). The driver keeps new timings through sleep
 * (panel-boxer.c starts the panel with the timings it was last given)
 * but not through a restart, so the reader sets them at every start.
 */
static int fb_refresh(int hz)
{
	char timings[96];
	if (!native || (hz != 90 && hz != 60))
		return -1;
	read_line(TIMINGS, timings, sizeof timings);
	int r = set_pixel_clock(timings, hz == 60 ? 48000 : 72000);
	fprintf(stderr, "refresh: %d Hz%s\n", hz, r == 0 ? "" : " failed");
	return r;
}

static int fb_init(int *width, int *height)
{
	native = getenv("MYNOOK") != NULL;
	if (open_screen() != 0)
		return -1;
	open_inputs();
	open_uevents();
	log_battery("start");
	*width = pw;
	*height = ph;
	return 0;
}

static void fb_shutdown(void)
{
	for (int i = 0; i < n_inputs; i++)
		close(inputs[i].fd);
	if (fb_mem)
		munmap(fb_mem, fb_len);
	if (fb_fd >= 0)
		close(fb_fd);
}

const mr_platform mr_platform_fb = {
	.name = "fb",
	.init = fb_init,
	.present = fb_present,
	.next_event = fb_next_event,
	.shutdown = fb_shutdown,
	.light = fb_light,
	.battery = fb_battery,
	.sleep = fb_sleep,
	.power = fb_power,
	.set_time = fb_set_time,
	.usb_state = fb_usb_state,
	.usb_share = fb_usb_share,
	.update = fb_update,
	.adb = fb_adb,
	.power_test = fb_power_test,
	.refresh = fb_refresh,
};
