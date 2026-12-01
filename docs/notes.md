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
  never reaches retention without the DSP bridge.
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

## Not yet verified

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
  and on a wall charger (minutes only so far, at 400 to 450 mA).
- **Speed** on the Nook: opening books, the dictionary lookup, drawing covers, and color frames (three table lookups a pixel instead of one).
- **Color** on the Nook's own screen (RGB565 packing of real colors; only gray had been shown on it).

## Known issues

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
  so stock very likely behaved the same.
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
  mode (see off mode in idle, below). The DSP firmware isn't loaded
  yet.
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
- **Off mode in idle broke touch and the picture; cause not known
  yet.** With the trap cut and both `enable_off_mode` and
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

- **Unplugging doesn't wake a suspended Nook; plugging in does.** The power-supply uevent for an unplug only reached the reader at the next wake-up (the log shows them arriving late). And after a suspend while plugged in, USB stayed dead until a restart. MyNook re-arms the USB gadget after a real suspend. From 0.2.3 to 0.2.9 it also stayed awake while plugged in; since 0.2.10 it asks to suspend anyway, which is safe because the kernel's USB driver keeps a plugged-in Nook from fully suspending (the wall-charger Lesson above), so the unplug still arrives at once.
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
