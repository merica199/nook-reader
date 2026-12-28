# Development notes

What's been checked, what hasn't, and what was learned on the way.

## Verified on the Nook

Nook Color, CyanogenMod 10.2.1 (Android 4.3.1), kernel 3.0.8.

- **2026-11-23, read over adb:**
  - framebuffer: RGB565, 1024x600, stride 2048;
  - touch: `event2`, multitouch protocol B;
  - buttons: `event0`, `event1`;
  - adb runs as root.
- **2026-11-24, the reader under Android (`make run`):**
  - the picture is the right way up (`cw`);
  - touch lands where the finger is;
  - the books load;
  - the backlight works (`lcd-backlight`, max 255);
  - the dictionary panel works;
  - text sizes up to 28 pt.
- **2026-11-24, read over adb, for MyNook:**
  - fuel gauge (`max17042-0`) and real-time clock (`twl_rtc`, UTC) present;
  - `/sys/power/state` takes `mem`, with wake locks;
  - the USB gadget has two drive slots;
  - the boot partition holds `MLO`, `u-boot.bin`, `uImage`, `uRamdisk`, `uRecImg`, `uRecRam`;
  - the bootloader's script has the `altboot` slot (`uAltImg` + `uAltRam`) and the boot counter (section 2 of how-it-works.md);
  - `/rom/devconf/BootCnt` reads 0.
- **2026-11-24, MyNook installed:**
  - boot partition backed up first;
  - `uAltRam` on the Nook matches the build by SHA-256;
  - `uAltImg` is identical to `uImage`.

- **2026-11-24, MyNook on the Nook:**
  - n opens the boot menu; "Internal eMMC Alternate" boots MyNook;
  - the reader starts into the book, in color; touch works after the slot fix (below), and the buttons;
  - USB shows up on the Mac, with adb, after the `android_adb` fix (below);
  - sleep and wake: the power button sleeps and wakes, the screen dims 10 seconds before "Sleep after", and the lock screen goes dark after 5 seconds;
  - with `/rom/u-boot.altboot` set to `1`, a plain power-on starts MyNook;
  - the boot menu's "Internal eMMC Normal" still starts CyanogenMod with the default switched;
  - **the self-update**: 0.1.0 copied over the shared drive, installed, and restarted into (Settings showed the new version);
  - sharing the books over USB under MyNook: the drive appeared on the Mac;
  - `adb shell` under MyNook (0.2.0), as the `shell` user, after `/etc/mdev.conf` opened `/dev/ptmx`;
  - Connect to computer, then eject on the Mac: MyNook takes the books back (0.2.1);
  - plugging in while asleep lights the lock screen, from the Mac's port or a wall charger (0.2.2, once "plugged in" came from `ac/online` and `usb/online`); the lock screen goes dark after 5 seconds;
  - holding power shows Power off, Restart, Cancel; Power off turns the Nook off cleanly (0.2.6), and Restart comes back into MyNook (the default);
  - charging from the Mac's USB port: about 12 mA net into the battery at 98% with the screen on (`current_now`), so a computer port barely charges an awake Nook.

- **2026-11-29, charging from a wall charger** (kernel log): the
  driver sees a wall charger ("AC") but charges at **500 mA** on an
  ordinary micro-USB cable (overnight, and a one-minute test the next
  morning). See Lessons.
- **2026-11-29, 0.2.9's logging:** battery lines in `log`, the
  kernel's log in `kernel.log` in Eastern time (from 0.2.10), and both
  intact after holding power to force off 0.2.13 (they ran to the
  last second).
- **2026-11-29, MyNook's own kernel build** (`scripts/build-kernel.sh`,
  p3's source and config, GCC 4.7.3 in Ubuntu 14.04 under Docker):
  boots as `3.0.8-mynook`, config identical to p3's but for the version
  tag, image within 0.25% of p3's size; on the Nook with 0.2.14,
  picture, touch and sleep fine, and the same idle pattern as p3
  (camera domain in retention, 93% of idle in C5, core on with the
  screen on and USB in use). CyanogenMod's own kernel untouched.
- **2026-11-29, 0.2.10's sleep on any power source:** the charging
  icon corrects itself after an unplug in sleep, and "Connect to
  computer" works after a sleep on the Mac. Charge rates: see deep
  idle, below.
- **2026-11-29, the fuel gauge's charge** (kernel patch 0001,
  `charge_now` and `current_avg`; 0.2.16 logs them): 3415 mAh at 83%,
  so the full battery holds about 4100 mAh and 1% is about 41 mAh.
- **2026-11-30, the baseline** (gauge kernel, 0.2.16, brightness 15
  of 255):
  - **asleep on battery: 13.9 mA** (141.0 mAh over 10.2 hours,
    9:32 PM to 7:43 AM; 14.0 mA over the 1.6 hours before). About 8%
    a day. A real suspend each time: the core domain reached
    retention once per sleep on battery, and never on the Mac.
  - **reading: 418 mA** (309.5 mAh in 44 minutes; the gauge's own
    average held 414 to 420). About 10 hours a charge.
- **2026-11-30, the trimmed kernel** (all five trims in
  `os/kernel/mynook.config`): boots, the trims are in its config,
  picture, touch and sleep fine through 0.2.17 to 0.2.21. Its sleep
  drain: see 2026-12-01, below. The DSP's domain (`iva2_pwrdm`) still
  never reaches retention without the DSP bridge (until 0.2.23,
  below).
- **2026-11-30, where reading's power goes** (Settings, Device, Power
  use; 0.2.18 and 0.2.19, trimmed kernel, brightness 15 of 255, each
  step a minute, the gauge's average current over its last 20 s):

  | Step | 0.2.18 | 0.2.19 |
  |---|---|---|
  | As you read (90 Hz) | 402 mA | 410 mA |
  | Backlight off | 326 | 331 |
  | Backlight full | 762 | 766 |
  | Screen off, awake | 23 | 26 |
  | 60 Hz | | 362 |
  | 45 Hz | | 348 |
  | As you read again | 401 | 411 |

  So of about 405 mA: the display (panel, display controller, touch)
  about 300 (75%), the backlight at this level about 77 (19%), the
  rest of an awake Nook about 25 (6%). Each run checked against the
  charge counter: 389 mA averaged over the run against the steps'
  383 (0.2.18), 380 against 379 (0.2.19). 60 Hz saves 48 mA (12% of
  reading); 45 Hz only 14 more.
  0.2.17's run gave "screen off" as 314 mA: the panel was still
  powered (see Lessons, a screen off isn't a panel off).
- **2026-11-30, 0.2.20's sleep and wake:** 13 sleeps and wakes a
  second or two apart, plugged in and not, and 5 real suspends (core
  domain in retention), all with picture and touch back, no touch
  errors, no "picture layer was off" line, and no "timeout waiting
  for userspace" in the kernel's log. The display domain now reaches
  retention whenever the screen is off. Asleep on the Mac it charged
  at about 400 to 450 mA (0.2.17: 140 to 170), over a few minutes
  only.
- **2026-12-01, the trimmed kernel asleep: 11.6 mA** (0.2.21, 126.5
  mAh over 10.9 hours, 8:49 PM to 7:44 AM), against the baseline's
  13.9: about 16% less, about 7% a day. One real suspend the whole
  night (the kernel's log: "Suspended for 39255.737 seconds"; its
  "Could not enter target state" is `iva2_pwrdm`, above). One night
  against one night. Shorter sleeps the day before came to 12 to 15
  mA: the first minutes after the screen goes off cost more, and the
  gauge counts in half-mAh steps.
- **2026-12-01, 60 Hz for reading** (0.2.21, Settings, Advanced,
  Refresh): no flicker against 90 over an afternoon and a morning of
  reading. 60 Hz held through about 15 sleeps and the night
  (`display0/timings` still 48000). Reading drew 364 to 393 mA, the
  current rising as the battery's voltage fell; at the voltage of the
  baseline's 418 mA (about 3.9 V) it drew about 370, the power test's
  48 mA. About 11 hours a charge. Brightness not checked against the
  baseline's 15 of 255.
- **2026-12-01, the DSP's domain in retention** (0.2.23): `iva2_pwrdm`
  reads RET (`PM_PWSTST_IVA2` 0x555), and suspends logged
  "Successfully put all powerdomains to target state" for the first
  time. 0.2.22 set the target alone and the domain stayed inactive
  (see Lessons, the DSP's domain). Awake, the power test didn't move
  beyond its noise (screen off 25 mA, against 23 to 26). Asleep: not
  measured yet; the night after was spoiled by the wall charger
  (Lessons, the USB controller out of standby).
- **2026-12-02, the Wi-Fi chip off** (0.2.24): wrong, see Known
  issues (2026-12-03). The WL1271 had been powered all along with no
  driver (`vwl1271`, GPIO 22, high). `rcS` logs "Wi-Fi chip:
  disabled" and GPIO 22 read low at boot, but its unbind of
  `omap_hsmmc.2` never ran, and the chip was back on by the next
  morning.
- **2026-12-02, updates carry the kernel** (0.2.24,
  `scripts/nook-update.sh --kernel-only`): three kernels installed
  over the drive, each logged "update: uAltImg installed" and
  restarted into the new kernel (`/proc/version`). 0.2.24 itself was
  installed by 0.2.23's reader, which doesn't log the install.
- **2026-12-02, MyNook's kernel with patches 0001 to 0006** (0.2.24):
  picture, touch and sleep fine. The camera's ties are cut by the
  kernel now (`rcS` finds them at 0 and 0, under p3 at 2 and 6). On a
  wall charger: charging on 2 seconds after a plug-in while asleep,
  then asleep while charging (19 minutes, 158 mAh, about 500 mA); an
  unplug while asleep handled 2 seconds later; the sleeps on the
  charger and after it reached every target (one try).
- **2026-12-02, off mode, first try** (0.2.24, patches 0001 to 0006,
  one start with `rcS`'s flag): picture and touch through 6 sleeps of
  up to 49 seconds and the wakes between them, no touch errors, GPIO
  36 "out hi". Fully off: the core domain 7 times, PER 89, the
  processor 570, the display 539. Only `iva2_pwrdm` missed its target
  (`rcS` asks for retention, suspend for off).
- **2026-12-03, off mode asleep overnight: 7.6 mA** (0.2.24, the same
  start as the first try, 12:48 PM 2026-12-02; 74.0 mAh over 9.8
  hours, 9:00 PM to 6:47 AM), against retention's 11.6 on 0.2.21.
  One real suspend all night ("Suspended for 35194.446 seconds"), 15
  since the start, the core domain fully off 16 times, no hang, the
  picture and touch fine on waking. `iva2_pwrdm` sat in retention
  (its first and only sleep since the start) and missed off at each
  suspend, as before. The Wi-Fi chip was powered in the morning
  (GPIO 22 "out hi"), so probably all night. Two changes at once
  against 11.6 (off mode, and the DSP in retention), so this doesn't
  say how much each saved.
- **2026-12-04, retention asleep overnight: 13.1 mA** (0.2.24, the
  same build and the same powered Wi-Fi chip as off mode's night;
  160.0 mAh over 12.2 hours, 8:34 PM to 8:46 AM). One suspend all
  night, and every domain reached its target ("Successfully put all
  powerdomains", the DSP's included, for the first time). Retention's
  daytime sleeps the same day: 12.0 to 14.8 mA. So off mode (7.6)
  takes about 40% off retention, one night against one night. The
  DSP in retention saved nothing measurable (13.1 against 0.2.21's
  11.6, within the night-to-night spread). Waking takes the same
  either way (display 388 ms, first frame about 480 ms).
- **2026-12-03, a wall charger asleep:** 481 mA net into the battery
  (1836 to 3337 mAh, 7:11 to 10:18 AM, 62% to 98%), against about
  150 on the Mac with the screen on.
- **2026-12-04, 0.2.25 starts** (patches 0001 to 0007): off mode on
  by default ("off mode: on"), the DSP's target off and the domain
  already off at boot (`PM_PWSTST_IVA2` 0), GPIO 22 "out lo" with no
  `omap_hsmmc.2`, the system and the books mounted as before.
  Retention for one start: `adb shell touch
  /data/local/tmp/mynook-retention`, then restart.
- **2026-12-05, 0.2.25 asleep overnight: 7.5 mA** (the 9:03 AM
  2026-12-04 start; 68.0 mAh over 9.1 hours, 10:31 PM to 7:37 AM),
  the same as 0.2.24's 7.6. One suspend all night, every domain at
  its target. The DSP hasn't missed its target once since the start
  (it missed at every suspend before), and GPIO 22 still read "out
  lo" in the morning, after a day of sleeps. A 4.9-hour daytime
  sleep the same day: 5.9 mA. No hang.
- **2026-12-04, a wall charger asleep with the USB controller in
  standby: 505 mA net** (2046 to 3031 mAh, 1:50 to 3:47 PM, 61% to
  91%), every domain at its target: the 500 mA limit, all of it
  into the battery. Stuck out of standby the same morning: 489.

## Not yet verified

- **0.2.27, sharing survives a dropped connection** (Known issues,
  the drive dropping off the Mac): when the drive drops off while the
  computer's power is still on the cable and it was never ejected,
  the reader waits 5 seconds, then switches the gadget off and on and
  waits again, up to 3 times, instead of taking the books back
  (platform_fb.c, usb_hold_sharing). Built only; the Nook backend
  can't run on the Mac. In the log: "usb: the drive dropped off the
  computer", "reconnecting (try N of 3)", "the drive is back".
  First run, 2026-12-28 14:42 (Nook clock), still through the hub:
  the three tries ran and none reconnected. Worse, that day no soft
  reconnect worked at all: the wake-up rearm at 14:42:00 didn't
  reconnect either, while every unplug and replug did. So the cause
  sits below the reader; the retry only helps a one-off glitch.
- **0.2.26, long words wrap** (text off the page, Known issues):
  built and checked on the Mac only. On the Nook: *We Are Anonymous*,
  the Hashkiller page (the hash ends on a second line instead of
  running off) and the PayPal page.
- **A wall charger** under MyNook: that it never asks about connecting (it charges, and plugging it in lights the lock screen).
- **Deep idle (C2 and up) under MyNook:** still 0 on 0.2.12
  (2026-11-29). 0.2.11 alone: settings applied, touch fine, still
  only C1; asleep on the wall charger the battery netted 190 to 204
  mA, 59% to 64% in 65 minutes, up from ~150 mA. 0.2.12's camera
  driver unbind runs (one harmless "already-free IRQ 24" warning) but
  changes nothing: see Lessons, the C1 trap. 0.2.13 cut the camera
  domain's ties to the processor with `devmem` in `rcS` (the writes
  took) and kept off mode on: the reader ran and drew, but the screen
  stayed blank and touch failed (see Lessons, off mode in idle).
  0.2.14 keeps the cut and turns off mode off. Checked 2026-11-29, 6
  minutes after boot, screen on, on the Mac: picture and touch after
  several sleeps, no new `cyttsp_early_suspend` errors, `cam_pwrdm`
  RET, the processor in retention 3133 times, and 335 of 353 seconds
  idle spent in C5 (C2 1484 times, C3 2074). The core domain itself
  stayed ON (display on, USB in use). Asleep on the wall charger
  (12:25 to 13:02): 213 to 218 mA net, 70% to 73%; idle 98% in C5,
  but the core domain only clock-gated (INA 4989 times, RET once).
  So retention gains about 15 mA over 0.2.11 on the charger. Still
  to check: a long run for stability.
- **Charging asleep since 0.2.18** over a long stretch, on the Mac
  and on a wall charger (minutes only so far, at 400 to 450 mA; on a
  wall charger, really suspended, about 500 mA for 19 minutes since
  patch 0002).
- **2026-12-05 and 06, 0006's third version, first run:** it found
  the controller stuck once, at the first suspend after unplugging
  from the Mac (8:46 AM; no charger yet): "event 0, otg state 1,
  devctl 80, power e0" (POWER's SOFTCONN still set, no session).
  The reset parked it at once ("reset done after 10 us, then in
  standby after 0 ms"), and no suspend since was stuck: 505 mA on
  the wall charger (8:46 to 10:44 AM), then 6.9 and 7.1 mA asleep on
  battery (the second over 19.9 hours). But the next computer
  connection, 25 hours later, failed: the gadget enumerated ("high
  speed config #1", CONFIGURED), then dropped and came back 20 times
  in 4 minutes (adb_release, adb_open, DISCONNECTED, CONNECTED), adb
  on the Mac "offline" with no serial number, and the reader stuck
  on the connected screen through unplugs and power presses. A
  forced restart fixed it. One reset, one broken connection: the
  reset is the suspect, not proven. Also seen: the reader missed the
  wall charger's plug-in at 8:46 (it went to sleep the same second)
  and logged it only at the 10:44 unplug.
- **2026-12-07, 0006's fifth version, first day:** one hold-off,
  at the quick check ("out of standby 54 ms after a USB event: sleep
  held off"); after the 10 seconds the controller was in standby on
  its own, so no reset. No stuck suspend all day or night, no core
  domain misses. So being out of standby just after an unplug is
  normal settling, and v3's reset 2 seconds after an unplug
  (2026-12-05) probably hit a controller still settling. Overnight
  6.5 mA (63 mAh over 9.7 hours, 8:54 PM to 6:34 AM), the best yet.
  GPIO 22 still low.
- **2026-12-08 and 09, 0006's fifth version, days 2 and 3:** no
  "usb otg:" lines at all, so every suspend started with the
  controller in standby; that includes the wall charger (plugged in
  12:11 PM, asleep 6 seconds later, charging asleep until about 1:46
  PM). Overnight 5.1 mA (11.8 hours, 2026-12-07 9:07 PM to 8:53 AM)
  and 4.1 mA (39.5 mAh over 9.5 hours, 2026-12-08 9:09 PM to 6:41 AM),
  the best yet. A real stuck case still not met.
- **2026-12-06, 0006's fourth version, the test reset:** armed over
  adb, then unplugged (9:42 AM). The first suspend waited 9984 ms
  from the unplug, found the core and the glue both suspended, and
  reset ("test reset: event 0, otg state 1, devctl 80, power e0";
  "reset done after 0 us, then in standby after 0 ms"). One off-mode
  suspend after (every domain at its target, 86 seconds), then the
  computer connection worked first time: one CONNECTED and
  CONFIGURED, no drops, adb fine. So a reset with both drivers
  asleep doesn't break the next connection. Whether v3's reset
  found the core awake isn't known (v3 didn't log it). The cost
  found: the 10-second wait sleeps inside the suspend, on the same
  work queue that turns the screen back on, so for those seconds
  the Nook ignored the unplug and the power button, then lit up on
  its own.
- **Kernel patch 0008** (2026-12-22, the blank screen): that a real
  underflow now heals at the next wake. Look for `GFX_FIFO_UNDERFLOW,
  disabling GFX` in `kernel.log`, then "the picture layer was off;
  switching it on worked" in the reader's `log` at the next wake. The
  recovery itself is checked (crash-log.md, Fix).
- **Patch 0006, sixth version** (2026-12-22, on the Nook from 6:12 AM,
  kernel built 11:08 UTC, saved as
  `os/out/kernels/uAltImg-0006v6-otg-wait-standby`): the stuck
  controller is asked for standby and waited on with its clocks
  running, before they go; no reset. Installed and
  started, USB and adb fine, no `usb otg:` line while on the Mac (it
  never fully suspends there). To check, at the next stuck case
  (after a computer connection, as on 2026-12-20): a line "in standby
  with the clocks on, N us after: asked" (or "soft connect dropped",
  or "standby mode forced", the step that worked), then "clocks off:
  in standby", and the sleep's drain back to 4 to 7 mA. Then the next
  computer connection must work (the third version's reset broke
  one).
- **Patch 0006, fifth version** (`0006-usb-otg-unstick.patch`,
  2026-12-06, kernel only): as each suspend starts, if the USB
  controller is out of standby: within 10 seconds of a USB event,
  the suspend is called off and a wake lock (`mynook_otg_settle`)
  holds the next until then ("sleep held off"); with a computer
  attached, or either driver awake, no reset ("not reset: ...");
  otherwise "stuck out of standby: ...", a soft reset, and "reset
  done ..., then in standby/still out". The suspend itself logs "out
  of standby going to sleep" if it didn't hold. The power button
  answered at once after an unplug (2026-12-06, by hand; whether the
  hold-off ran then isn't read yet). To check: real stuck cases
  after the wall charger; the morning computer connection after a
  reset.
- **That patch 0004 is what made off mode work:** off mode wasn't
  tried on MyNook's kernel without it.
- **Speed** on the Nook: opening books, the dictionary lookup, drawing covers, and color frames (three table lookups a pixel instead of one).
- **Color** on the Nook's own screen (RGB565 packing of real colors; only gray had been shown on it).

## Known issues

- **The drive dropping off the Mac, 2026-12-28** (new: sharing had
  always stayed up). Twice in 7 minutes, Nook clock: at 14:29:21,
  the moment "Connect to computer" was tapped, the usual
  drop-and-reconnect never reconnected; at 14:36:13, two minutes into
  sharing, it dropped and the Mac's retries failed once a second
  until the Nook slept. Each time the kernel logged `musb_g_ep0_irq:
  SetupEnd came in a wrong ep0stage` (the Mac's setup messages
  failing on the Nook's USB controller), which appears nowhere from
  12-01 to 12-27. The reader then took the drop for an eject, took
  the books back and slept on charge only (0.2.27 now holds on
  instead). Not kernel patch 0006 (no `usb otg` lines; the Nook was
  awake). The Nook was plugged in through a USB hub shared with a
  wireless receiver; a marginal hub or cable is the leading suspect,
  not checked (it's the hub he has always used; the Mac hadn't
  changed either: up 44 days, no system update since November). Then
  moved to another hub slot (port 3, was port 4) with adb stopped:
  shared at 14:44:04 (Mac clock) and held, past where the drops had
  come, until ejected by hand at 14:46:44. One good share: a worn
  slot is the lead, not proven. Also new that day: adb's helper
  running on the Mac
  from 14:22 (stopped at about 14:36). Logs kept on the Mac (not in
  git) in `os/out/logs/2026-12-28/`.

- **A kernel panic while awake, in idle** (2026-12-06, 7:44 PM,
  under a second after a wake from sleep; the Nook restarted). In
  full in `docs/crash-log.md` (crash 1), with what to compare at the
  next one. Happened once. Nothing is changed for it until it has
  happened at least 3 times (2026-12-07). The suspect, not proven: off
  mode in idle. Separate from the blank screen below (that was thought
  to maybe be the same; it isn't).

- **Blank screen after a wake: GFX FIFO underflow** (2026-12-09,
  -19, -21; crashes 2, 3, 4 in `docs/crash-log.md`). CAUSE FOUND
  2026-12-21, caught alive over adb. The screen lights (backlit,
  panel powered) but shows nothing. The kernel logs it each time, at
  the screen-off before the blank wake:
  `omapdss DISPC error: GFX_FIFO_UNDERFLOW, disabling GFX`. The
  display controller's fetch buffer starves mid-scan, the hardware
  raises an underflow, and the driver disables the graphics overlay;
  nothing re-enables it, so the next wake is blank. The DSS functional
  clock then gates off (CM_FCLKEN_DSS 0, IDLEST 3) because DISPC isn't
  streaming; a working screen reads FCLKEN 1, IDLEST 0. The reader's
  screen_on() guard (platform_fb.c) misses it: it re-applies the
  picture layer only when overlay0/enabled reads 0, but the underflow
  disables GFX inside DISPC while that flag still reads 1. Fires at the
  power transition with off mode on (the suspect). **Fixed by kernel
  patch 0008 (2026-12-22):** the handler now clears the flag too, so
  the next wake finds it at 0 and turns the picture layer back on.
  The recovery is checked on the Nook; the patched line itself waits
  for a real underflow (crash-log.md, Fix).

- **Text runs off the page now and then** (reported 2026-12-19,
  photos 2026-12-20, kept on the Mac in `os/out/photos/`). Both
  photos are from *We Are Anonymous* (Parmy Olson), and both off the
  right side: a 32-character hex hash on a line of its own
  ("4036d5fe575fb46f48ffcd5d7aeeb5a..."), and
  "Good_night_Paypal_Sweet_dreams_from_...", words joined by
  underscores. Each is one long run with no space in it, wider than
  the line, and the rest of each page lays out normally. A guess, not
  checked: the layout breaks lines only at spaces (and hyphens), so a
  run wider than the line is drawn past the margin and cut off at the
  screen's edge. **Fixed in 0.2.26** (2026-12-28): the guess was
  right. MuPDF breaks lines only at spaces, hyphens and soft hyphens
  unless the CSS says `overflow-wrap: break-word`; the reader's user
  CSS now does (settings.c, wrap_css), and MuPDF then breaks a word
  that can't fit on a line of its own at the last letter that fits.
  Checked on the Mac, in the reader's script mode and with
  `mutool draw` (both MuPDF 1.27.2, as on the Nook): the hash and the
  PayPal line wrap, and laying out all of *We Are Anonymous* and
  *The Art of Intrusion* both ways changes only lines like these (a
  Windows password hash in the second book also ran off) and the
  text after them on the same chapter. Not chosen: preferring a break
  after an underscore or slash, which needs a change inside MuPDF.

- **A faint, rhythmic flicker with the screen off, plugged into the
  Mac** (reported 2026-12-22, not sharing the books; whether it always
  did this isn't known). Not found yet. Read the same morning, asleep
  on the Mac: the panel's supply off (GPIO 36 low), the backlight 0
  and its enable off (GPIO 47 high; it reads low with the backlight
  on, since the board code writes the opposite of on), the kernel's
  log silent between the sleep and the next press. The one thing on a
  rhythm: plugged in, the fuel gauge's uevent wakes the reader every
  30 seconds ("power supply changed ... (no change)"), which draws
  nothing. About once a second, he says. Watched live the same
  morning: switching the USB gadget to adb only stopped the Mac's
  polling of the empty drive slots (the USB interrupt, 10 a second,
  went to 0), and it still flickered, so that's not it. Timer stats
  over 10 seconds: only rcu_kthread runs at exactly 1 a second; the
  reader set no timers. Idle states: nothing enters or leaves at a
  clean once a second. Test started but not read: hold
  /dev/cpu_dma_latency at 0 (the processor stays in C1, its shallowest
  idle) for 10 minutes and watch. Run twice, both times it expired
  before an answer. Next: that test while he watches (flicker stops =
  the chip's power management, MyNook's own work; still there = the
  charger or the backlight hardware), then the wall charger and
  battery alone.

- **The USB controller stuck out of standby again, 2026-12-20 to 21,
  after the Mac** (0006's fifth version, a fail). About 20.5 mA asleep
  from 12-20 7:58 PM until a restart. The controller's POWER read f0:
  soft connect and high-speed mode on, so it stuck after the
  computer, not only after a wall charger (one stuck case that
  morning, 8:53 AM, was a charger, event 3). The fifth version's reset
  ran nine times and never parked it ("reset done after 10 us, then
  still out after 20 ms"). The cause, read in the source
  (`omap2430_runtime_suspend`): the glue asks for standby and at once
  suspends the PHY, which stops the clock the controller runs on, and
  nothing waits for it to get there; the reset only sent it through
  the same sequence again. The sixth version (2026-12-22) waits for
  standby with the clocks running (Not yet verified).
- **The USB controller sticks out of standby, and the core domain
  with it** (2026-12-04, 0.2.25's reworked 0006, a fail; its check
  works, its fix never runs). Reproduced by unplugging from the Mac
  and plugging into a wall charger 3 seconds later (9:11 AM). Every
  suspend after that logged "usb otg: out of standby going to sleep:
  hwmod 5, glue usage 0, children 0, suspended" and missed the core
  domain's off: once on the charger, then four times on battery
  over 4 hours (21.5 to 22.6 mA, three times the usual drain). So
  nothing in runtime power management holds it: the glue is
  suspended and the hwmod idle (5), meaning both standby requests
  (the glue's `OTG_FORCESTDBY` and the hwmod's MIDLEMODE) are
  already set and its clocks are off, and the controller still
  doesn't go. 0006 forces standby only for an enabled hwmod (4), so
  it did nothing. Plugging the charger in while asleep (1:50 PM)
  cleared it; every sleep since reached its targets, the charger's
  included. 0006's third version (2026-12-05) soft-resets it: see
  Not yet verified.
- **2026-12-03, the same** (patch 0006's second try, a fail). The
  charger was plugged in as the Nook
  started (`max8903`: "Charger detected at boot"), so 0006's plug-in
  step never ran. At the unplug it ran and logged "musb: wall charger
  out: standby 0, then 0": cycling the controller didn't park it. The
  next two sleeps missed the core domain's retention (about 22 mA
  for 1.8 hours) until a computer connection at 12:58 PM parked it.
  0006 has one pass and one fail; what takes the controller out of
  standby is still unknown.
- **The Wi-Fi chip is powered after all** (found 2026-12-03; fixed in
  0.2.25 by patch 0007, which leaves the slot out): the
  SD controllers' driver (`omap_hsmmc`) has no `unbind` file under
  this kernel, so `rcS`'s unbind fails at every start ("can't create
  .../omap_hsmmc/unbind: nonexistent directory"). GPIO 22 reads low
  at boot and high later; when it comes back on (perhaps the SD
  controller powering the card up again at each wake) isn't checked.
- **0.2.6 and earlier skipped the passcode on a cold start** (found 2026-11-24 by powering off and on): the reader started straight into the book. 0.2.7 starts at the lock screen. Also fixed in 0.2.8: adb was on whenever plugged in, even locked, and its shell could delete the state file and with it the passcode; adb is now off unless turned on, and the state file is root's alone.
- **Plugging in or unplugging while asleep lights the screen after about 3 seconds** (2026-11-24, 0.2.4 and 0.2.5). Parked: it works, and it doesn't affect reading. What's known: the charger driver takes about 1 second to report a plug-in (the log shows a first power-supply uevent, then "plugged in" ~0.95 s later); once MyNook hears of it, it asks for the display within ~50 ms. 0.2.5 makes plugged-in sleep backlight-only and logs how long the display really takes to wake (`wait_for_fb_wake`); that log hasn't been read yet, and is the place to start.

- **Blank, lit screen on waking** (2026-11-28, about 10:20 PM, at
  25%; twice more on 2026-11-30): the backlight came on with no
  picture; holding power was the only way out. **Found and fixed in
  0.2.20:** a wake within a second of a sleep. See Lessons, answer
  "stop drawing". The 11-28 case left no kernel log to confirm it,
  but it fits: 0.2.17 and earlier had the same one-second window.
- **Faster drain** reported the same day: no battery levels were
  logged then. 0.2.9 logs them (`battery ...` lines). What's known
  since: before 0.2.14, every awake moment idled in C1 only (the C1
  trap, Lessons), so reading cost more than it should; the 11-28 drop
  itself is still unmeasured. Also seen: every real suspend reports
  `Powerdomain (iva2_pwrdm) didn't enter target state`, so the
  video/DSP block stays powered in sleep; its cost isn't measured.
  (In retention since 0.2.23: Lessons, the DSP's domain.)
- **A hang going to sleep** (2026-12-02, 10:15 AM, MyNook's kernel
  with patches 0001 to 0005 and 0002's first version): unplugged from
  the Mac and locked, the log stops at the screen going off. 28
  minutes later the Nook didn't answer the power button and had used
  46.5 mAh (about 98 mA), not charging; holding power started it
  again. Cause unknown: the log ends before any clue, and the copy the
  kernel keeps in memory across a restart (`/proc/last_kmsg`) was
  overwritten by two later starts. If it happens again: turn it on,
  plug it in, and read `/proc/last_kmsg` before anything restarts it.
  No softlockup or hung-task panic fired (both are set to restart the
  Nook). Not seen since.

## Lessons

- **A wall charger needs the Nook's own cable for full speed.** The
  charger chip (MAX8903) has two inputs. Its USB input is capped at
  500 mA in the chip itself (datasheet); 1900 mA comes only through
  its DC input. The kernel (`max8903_charger.c`) picks 1900 mA only
  when the charger looks like a wall charger *and* power reaches the
  DC input; an ordinary micro-USB cable doesn't reach it, so the
  driver logs "AC Charging at 500 mA". No kernel change can raise
  it. Up to 0.2.9, MyNook stayed awake while plugged in (backlight
  off), which used much of that 500 mA: 25% to 54% in about 9 hours
  on 2026-11-28. 0.2.10 asks to suspend on any power source, so the
  display powers down; but the kernel's USB driver (`twl4030-usb.c`)
  holds `twl4030_musb_wake_lock` whenever USB power is present, wall
  charger included, so a plugged-in Nook never fully suspends (seen
  2026-11-29: suspended only after unplugging). B&N's own 2011 code,
  so stock very likely behaved the same. Since patch 0002
  (2026-12-02), a Nook on a wall charger suspends: see the charger
  driver's wake lock, below.
  Forum reports (2010-2012, anecdotal): the B&N cable's plug is 1-2
  mm longer and reaches extra contacts in the Nook's port.
- **MyNook must switch on the chip's power management itself.**
  CyanogenMod's `init.encore.rc` mounts debugfs and sets
  `pm_debug/sleep_while_idle`, `voltage_off_while_idle`,
  `enable_off_mode` and SmartReflex `autocomp`, and loads the DSP's
  firmware. MyNook 0.1.0 to 0.2.10 did none of it: the processor
  only ever idled in C1 (2026-11-29, `cpuidle/state*/usage`), and
  asleep on a wall charger the battery netted only about 150 mA of
  the 500 (55% to 58% in 38 minutes). 0.2.11 set them all; since
  0.2.14 MyNook sets SmartReflex and `sleep_while_idle` but not off
  mode (see off mode in idle, below). The DSP firmware isn't loaded;
  since 0.2.23 MyNook sets the DSP's domain itself (the DSP's domain,
  below).
- **The C1 trap: this kernel can't leave C1 while awake.** Traced
  2026-11-29 in CyanogenMod's tree (cm-11.0 branch), and the same code
  confirmed in the source the Nook really runs (p3, below):
  1. `omap3_enter_idle_bm` (`cpuidle34xx.c`) allows only C1 while the
     camera power domain (`cam_pwrdm`) is ON.
  2. At boot, `_setup` in `omap_hwmod.c` calls `clk_enable` on every
     interface clock not marked `OCPIF_SWSUP_IDLE` (an "XXX allow
     idle" placeholder), the camera memory unit's `cam_ick` among
     them, and never disables it. Not the camera driver: unbinding it
     (0.2.12) leaves `cam_ick` at 1.
  3. A clock domain in use gets "autodeps": `CM_SLEEPDEP_CAM` = 2
     (the camera domain may sleep only while the processor's domain
     sleeps) and `PM_WKDEP_CAM` = 6 (it wakes whenever the processor
     wakes).
  4. C1 itself forces the processor's clock domain awake during its
     wait (`_cpuidle_deny_idle` in `omap3_enter_idle`).
  So the camera domain waits on the processor, and the processor
  (in C1) waits on the camera domain. Registers read 2026-11-29:
  `CM_CLKSTCTRL_CAM` = 3 (automatic), `CM_IDLEST_CAM` = 1 (module
  idle), `CM_CLKSTST_CAM` = 1 (clock still active), `PM_PWSTST_CAM`
  = 3 (ON). Real suspend escapes it; awake and plugged-in idle never
  do, under CyanogenMod too, since it's the same kernel.
- **Off mode in idle broke touch and the picture; a likely cause
  found.** With the trap cut and both `enable_off_mode` and
  `voltage_off_while_idle` on (0.2.13, 2026-11-29), the reader ran
  and drew frames to a blank screen, and the touch controller failed
  at every sleep (`cyttsp_early_suspend: Early suspend failed with
  error code -5`). CyanogenMod sets off mode too but never left C1,
  so it never hit this. MyNook leaves off mode off: idle goes as deep
  as retention, which keeps every register.
  - **Corrected 2026-11-29:** the first explanation (0.2.14's notes,
    `rcS` comment and commit message) was that `omap_i2c_unidle`
    doesn't restore the I2C interrupt-enable register. That came from
    CyanogenMod's cm-11.0 tree. The p3 kernel the Nook runs does
    restore it (`i2c-omap.c`, lines 303 to 305).
  - **Not the supplies** (0.2.15, 2026-11-29): off mode on with
    `voltage_off_while_idle` off failed the same way. After about 7
    minutes asleep on the Mac (deep idle), the first wake was blank,
    every touch-controller suspend after it failed, and a real
    suspend then logged `Powerdomain (core_pwrdm) didn't enter target
    state`. Something in the core domain doesn't come back from a full
    power-off on this kernel. Next: our own build, with logging
    (kernel plan, Phase 3). 0.2.14 went back on.
  - **A likely cause** (2026-12-01, from p3's `pm34xx.c`):
    `omap3_enter_idle_bm` keeps PER (the peripheral domain, with the
    GPIO banks) out of off whenever the chosen idle state leaves the
    core domain on. But `omap_sram_idle` then keeps the core domain
    on by itself whenever the display, USB, the GPU or DMA is busy,
    and left PER's target at off; the GPIO banks' state is saved only
    when both go down. So PER could power off unsaved and come back
    with every GPIO an input, GPIO 36 (the supply of the panel and
    the touch controller) among them. Patch 0004 holds PER in
    retention for any idle in which the core domain stays on. Off
    mode's first try with it passed (Verified, 2026-12-02); that this
    was the cause isn't confirmed.
- **The DSP's domain needs its target set by hand.** The kernel sets
  every domain's target to "on" when it registers them, and later to
  retention, but `omap_set_pwrdm_state` (`pm.c`) returns early for
  `iva2_pwrdm`: the DSP's driver was to see to it, and that driver
  needs firmware MyNook doesn't load. So the DSP's domain kept "on" as
  its target and never reached retention, awake or asleep: the
  "Could not enter target state" at every suspend. A new target
  counts only from the domain's next sleep, and it had gone to sleep
  at boot (0.2.22 set the target alone, and nothing changed). So
  `rcS` does what the kernel's own "sleep switch" does for every
  other domain: wakes the DSP's clock domain (`CM_CLKSTCTRL_IVA2` =
  2), sets `PM_PWSTCTRL_IVA2` to retention, and lets the clock domain
  sleep again (3). The DSP is held in reset with its clocks off, so
  nothing in it is lost.
- **A wall charger can leave the USB controller out of standby**
  (2026-12-02). After a wall charger, the core domain missed its
  target on every suspend until a restart or a computer connection,
  and the Nook slept at about 26 mA instead of about 12: the night of
  2026-12-01, 251 mAh over 9.5 hours. Seen 3 times in 4 tries.
  adb couldn't show why, since connecting it is itself a computer
  connection, so patch 0005 keeps the registers from each suspend
  (`pm_debug/registers/1` going in, `2` coming out). Going into a
  failed sleep, `CM_IDLEST1_CORE` bit 4 (`ST_HSOTGUSB_STDBY`) read 0:
  the USB controller out of standby with nothing using it, which
  holds the core domain up; in a clean sleep it reads 1. A computer
  connection wakes the controller and puts it back to sleep, which
  parks it in standby again; a wall charger never did either. Patch
  0006 does that at a wall charger's plug-in and unplug, and logs the
  bit before and after ("musb: wall charger in: standby 1, then 0").
  What takes the controller out of standby isn't known.
- **The charger driver needs the Nook awake for 2 seconds.** The
  wake lock that kept a Nook on a wall charger from suspending (the
  wall charger, above) was also, by accident, what let the charger
  driver (`max8903_charger.c`) act: it switches charging on or off 2
  seconds after it hears of a plug or unplug, on a timer an idle
  processor may put off. Without the wake lock, a charger plugged
  into a sleeping Nook might never start charging. Patch 0002 gives
  the charger driver its own wake lock, held until charging is
  switched, on an ordinary timer. Its first version, without that,
  was on the Nook during the hang (Known issues); not shown to be the
  cause.
- **Build with `make os`, not `scripts/build-os.sh` alone.** The
  script packs whatever reader binary is there; `make os` compiles it
  first. 0.2.22 and 0.2.23 went to the Nook with their new `rcS` but
  0.2.21's reader (2026-12-01).
- **A screen off isn't a panel off.** Android's early suspend on
  this kernel only puts an empty picture up (`dsscomp_early_suspend`);
  the panel itself is powered down by Android's display service,
  with `FBIOBLANK`, when the kernel signals "stop drawing". MyNook
  never did that until 0.2.18, so whenever the screen was off but the
  Nook awake (plugged in, and the power test's screen-off step), the
  panel, its 3.3 V supply (`vdd_lcdtp`, GPIO 36) and the display
  controller's 144 MHz clock ran on: read 2026-11-30, GPIO 36 high,
  `dss1_alwon_fck` in use, `dss_pwrdm` never in retention. That was
  about 290 mA (the power test's screen-off step: 314 mA in 0.2.17,
  23 in 0.2.18), taken out of the 500 mA charging current. A real
  suspend powers the panel down anyway, so the drain on battery
  asleep wasn't affected. The supply also feeds the touch controller
  (`board-encore-peripherals.c` lists "vtp" and "vlcd"; only the
  panel driver switches it), so the order matters: the touch chip to
  low power first (its early-suspend handler runs before "stop
  drawing"), the panel off after; waking, the panel back first, then
  `on`, whose touch handler (`cyttsp_enable`) resets and restarts the
  chip. Powering the panel up takes about 340 ms (100 and 200 ms
  delays in `panel-boxer.c`).
- **Answer "stop drawing".** The kernel's "stop drawing" step
  (`fbearlysuspend.c`) waits up to a second for the display's owner
  to say it has stopped (by reading `wait_for_fb_wake`), and logged
  "timeout waiting for userspace to stop drawing" at every MyNook
  sleep. Only then does it run its last step, which blanks the
  picture. A wake inside that second (a sleep and a press in the same
  second, reproduced on 2026-11-30) let the blanking land after the
  screen was back: it switched off the picture layer (`overlay0`,
  "gfx"; read 0 while the screen was blank, `display0` still
  enabled), and nothing turns it on again. 0.2.20 answers at once (a
  read of `wait_for_fb_wake`, cut short by a timer), waits out the
  blanking (it gives up after 500 ms), and after every wake turns the
  picture layer back on if it's off (writing 1 to its `enabled`
  file), logging it if that ever happens.
- **The panel refreshes 90 times a second.** Its timings
  (`display0/timings`): `72000,1024/48/130/48,600/8/12/20`, a 72 MHz
  pixel clock over a 1250 x 640 frame with blanking. The driver
  accepts new timings on the running display (`dpi_set_timings`);
  48 MHz is 60 Hz and 36 MHz 45 Hz, the 144 MHz display clock divided
  by 3 and 4.
- **The battery driver caches its readings.** `capacity`,
  `voltage_now` and `current_now` come from a copy the driver
  refreshes every 30 seconds (`max17042_battery.c`, `MONITOR_PERIOD`),
  and not during suspend: the first line after a wake repeats the
  last one before the sleep, and the percentage catches up later.
  Patch 0001's `charge_now` and `current_avg` are read from the chip
  each time.
- **Read the source the Nook really runs.** Its kernel isn't
  CyanogenMod's branch but the "p3" kernel update
  (`Nook_Color/downloads/cm-10.2.1-encore-kernel-p3-v3.0.8-4152-
  gbf1603b.zip`): `3.0.8-04152-gbf1603b`, built by steven676 with GCC
  4.7.2 on 2014-06-05, from github.com/steven676/ti-omap-encore-kernel3
  at commit bf1603b. Its full config is inside the image (IKCONFIG).
- **Writes can take 30 seconds to reach storage.** A forced power-off
  lost the end of the reader's log. MyNook mounts `/data` with
  `commit=1` and has the kernel write file contents out after 1
  second.

- **Unplugging doesn't wake a suspended Nook; plugging in does.** The power-supply uevent for an unplug only reached the reader at the next wake-up (the log shows them arriving late). And after a suspend while plugged in, USB stayed dead until a restart. MyNook re-arms the USB gadget after a real suspend. From 0.2.3 to 0.2.9 it also stayed awake while plugged in; since 0.2.10 it asks to suspend anyway, which is safe because the kernel's USB driver keeps a plugged-in Nook from fully suspending (the wall-charger Lesson above), so the unplug still arrives at once. Since patch 0002 a Nook on a wall charger does suspend, and the unplug wakes it (2026-12-02: the charger driver handled it 2 seconds later).
- **Read "plugged in" from `ac/online` and `usb/online`,** not the fuel gauge's status line: the status updates seconds after the uevent, so a plug-in looked like no change.

- **Multitouch slots aren't always 0.** Under MyNook the Nook's touch driver put the first finger in slot 1; the reader only followed slot 0 and dropped every touch. It now follows whichever slot the first finger lands in, and reads the driver's current slot when it opens the device.
- **Android's USB gadget waits for adbd.** With `adb` among its functions, this kernel keeps the whole USB connection off until adbd opens `/dev/android_adb`. Without Android's settings service, adbd drops to the `shell` user, and `mdev` makes that file root-only, so the computer saw nothing at all. MyNook opens the file to it, and lists adb only when adbd is installed.
- **adbd lives in CyanogenMod's startup archive** (`/sbin/adbd`, statically linked), not on `/system`. The installer copies it to `/data/mynook`.
- **If adb stops seeing the Nook** while it's plugged in under CyanogenMod, restart the Nook. On 2026-11-24 the USB connection got stuck half set up; replugging and toggling USB debugging didn't help, and a restart did.

- **Lay out one chapter at a time.**
  - Drawing a page takes 0.3 to 0.5 ms (median), 20 to 50 ms at worst (pictures).
  - Laying out a whole book takes 67 to 648 ms, so books open by chapter: about 5 ms.
  - `fz_count_pages` forces the whole layout and is never called.
- **MuPDF bookmarks can't be saved:** on an EPUB, `fz_make_bookmark` returns a memory address. Places are saved as chapter, page and chapter length instead.
- **`fz_clear_pixmap_rect_with_value` does nothing on a gray pixmap** in 1.27.2 (tested). `draw.c` fills rectangles itself.
- **MuPDF's default stylesheet has `@page { margin: 3em 2em }`.** Those margins grow with the text, to 124 px a side at 28 pt. The reader's own CSS turns them off with `!important` and sets fixed margins.
- **GCC's `-Wclobbered` finds what clang can't.** After `fz_try`'s `longjmp`, a local changed since the `setjmp` is undefined (C11 7.13.2.1). Every `fz_try` with other locals near it now sits in its own small function, so the build stays warning-free and a real one would show.
- **Missing letters can be the book's fault:** one EPUB's text dropped its "fi" ligatures at the source (checked in the raw file).
- **CSS warnings:** MuPDF's CSS parser reports EPUB 3 namespace selectors once per chapter. The reader silences warnings and still reports real errors through `fz_catch`.

## Tests

- **Scripted runs on the Mac**, frame by frame:
  - every screen, end to end;
  - the lock screen, sliding to unlock, the power menu, auto-sleep;
  - setting the clock;
  - USB sharing and ejecting;
  - setting a passcode, a wrong one, the right one;
  - three Library sort orders (recently read, published, author);
  - the Home grid, and covers in color.
- **0 leaks** under `leaks --atExit` (2026-11-24, a scripted session through every screen: sorting, a dictionary lookup, setting a passcode, sleep, unlocking with it, USB sharing, the power menu).
- **All 72 test books' chapters** line up with the progress weighting.
- **The ARM binary under QEMU**: frames identical to the Mac's, except at most 6 gray levels where pictures are scaled.
- **`python3 -I scripts/dict/respell.py`** checks the respelling against 33 known words.
