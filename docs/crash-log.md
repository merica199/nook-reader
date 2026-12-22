# Crash log

Every kernel crash on the Nook, in full, so the next one can be put
next to the last.

**The rule (2026-12-07):** nothing is changed for a crash until it
has happened at least 3 times. One crash shows a path, not a rate:
a fix built on one can't be judged, because a week without a crash
proves nothing about something that might come once a month. Each
crash is logged here, and compared with the ones before it.

**Catching one:** the kernel keeps its last run's messages in
`/proc/last_kmsg` until the next restart. A panic restarts the Nook
once by itself, which leaves the crash there; any restart after that
(the power button, an update) overwrites it. So when the Nook turns
up off or restarted: turn it on, don't restart it or install
anything, and plug it into the Mac first. Then:

    adb shell cat /proc/last_kmsg > last_kmsg-<date>.txt

and turn the addresses into names with the `System.map` of the
kernel that crashed: a copy sits beside each saved kernel in
`os/out/kernels/` (on the Mac, not in git), and the last build's is
in the `mynook-kernel` Docker volume at `/k/linux/System.map`.

That copy survives only a warm restart, where the memory stays
powered. If the Nook went fully off, the memory is lost and
`/proc/last_kmsg` doesn't exist. `dmesg.boot` tells which:
`ram_console: found existing buffer` was warm; `uncorrectable error
in header ... no valid data in buffer` was cold. After a cold one,
all that's left is what syslogd wrote to `kernel.log` before the
end, which misses the last second or so, and the reader's own `log`.
Copy all of `/data/mynook` that adb can read (`boot.log`, `log`,
`kernel.log`, `kernel.log.0`, `dmesg.boot`, `dmesg.30s`) before the
next 1 MB of kernel messages rotates it away.

## What to compare

For each crash:

- **When:** the time, and what came just before it (a wake from
  sleep, reading, charging, a plug or unplug).
- **The path:** the backtrace, top to bottom. Crash 1's went through
  the idle code (`omap_sram_idle`) after a power transition.
- **PC and LR:** where the processor was and where it came from.
- **Whether the registers make sense** for the code at LR.
- **The kernel:** its build time (`Linux version` line) and the
  MyNook version.
- **The settings:** off mode on or off (`boot.log`, "off mode:").
- **Warm or cold:** whether the restart kept the memory (above).

## Crash 1: 2026-12-06 (Sunday), 7:44 PM

- **Build:** MyNook 0.2.25, kernel built 2026-12-06 14:50:39 UTC
  (patches 0001 to 0007, 0006 the fifth version), started that day
  at 9:52 AM. Off mode on (in sleep and in idle).
- **Before it:** reading until about 7:28 PM, then asleep 16
  minutes ("Suspended for 928.582 seconds", every power domain at
  its target), woken by the power button at 7:44:05 PM.
- **The crash:** under a second after that wake, with the screen
  coming on: `Unable to handle kernel NULL pointer dereference at
  virtual address 00000000`, `Internal error: Oops: 80000007 [#1]
  PREEMPT` (a prefetch abort: the processor tried to run code at
  address 0), in the idle task (`swapper`, pid 0), so `Kernel panic
  - not syncing: Attempted to kill the idle task!` and `Rebooting in
  1 seconds..`.
- **After:** found off at about 7:45 PM; MyNook's start is logged at
  7:45:03 PM, 58 seconds after the panic (whether that was the
  panic's own restart or the power button isn't known). Everything
  worked after; nothing lost.
- **The path** (from the backtrace and the addresses on the stack,
  named with that build's `System.map`):

      cpu_idle
       omap3_enter_idle_bm
        omap3_enter_idle
         omap_sram_idle (+0x41c, after the chip's low-power state)
          pwrdm_post_transition
           _pwrdm_post_transition_cb (for each power domain)
            pm debug's time accounting: sched_clock
             omap34xx_32k_read (the 32 kHz timer)
              omap_readl

- **Registers:** `PC is at 0x0`, `LR is at omap34xx_32k_read+0xc`
  (c005e89c, just after its call to `omap_readl`). r4 dpll5_pwrdm,
  r5 pwrdm_list, r6 _pwrdm_post_transition_cb (the loop over the
  power domains). psr 880000d3: IRQs and FIQs off, SVC mode.
- **Why it doesn't add up:** `omap_readl` is three instructions
  (`add`, `ldr`, `bx lr`) and can't branch to 0; its return would go
  to c005e89c, not 0. r0 is 0, where `omap_readl` would have left the
  timer's count. The stack at sp (`fa200000 00000003 ...`) doesn't
  hold the frame `omap34xx_32k_read` pushes, and the unwinder read a
  return address of 3. So the processor's state looks corrupted,
  not a bad pointer in the code it was running.
- **Off mode in idle, for scale:** in the 11 hours after (the next
  start, 7:45 PM to 6:50 AM), the processor's power domain went fully
  off 11,574 times (`mpu_pwrdm` OFF in `pm_debug/count`), the core
  domain 7 times (its sleeps). Each of those comes back through a
  restore of the processor's state.
- **Ideas, not findings:**
  - Off mode in idle: one bad restore in many thousands would look
    like this. If so, a fix would be idle capped at retention
    (`next_valid_state` in `cpuidle34xx.c`) with sleep keeping off
    mode.
  - Right after a wake from sleep: it came under a second after
    one. The sleep's length (16 minutes) is unlikely to matter by
    itself (the idle code doesn't know it), but "the first moments
    after a wake" is worth checking at each crash.
  - The 2026-12-02 hang (10:15 AM, never read) may be the same.
- **The excerpt** (`/proc/last_kmsg`, read 2026-12-07 at 6:50 AM; the
  whole file is kept on the Mac as
  `os/out/kernels/last_kmsg-2026-12-06-panic.txt`):

      suspend: exit suspend, ret = 0 (2026-12-07 00:44:05.309544416 UTC)
      twl4030_usb twl4030_usb: HW_CONDITIONS 0x71/113; link 0
      hub 1-0:1.0: hub_resume
      hub 1-0:1.0: hub_suspend
      usb usb1: bus auto-suspend
      Unable to handle kernel NULL pointer dereference at virtual address 00000000
      pgd = c0004000
      [00000000] *pgd=00000000
      Internal error: Oops: 80000007 [#1] PREEMPT
      Modules linked in:
      CPU: 0    Not tainted  (3.0.8-mynook #1)
      PC is at 0x0
      LR is at omap34xx_32k_read+0xc/0x28
      pc : [<00000000>]    lr : [<c005e89c>]    psr: 880000d3
      sp : c06a9f10  ip : 00000005  fp : 00000000
      r10: 00000000  r9 : c06feb38  r8 : 00000000
      r7 : 00000000  r6 : c0056840  r5 : c06b8360  r4 : c06b94d8
      r3 : 00000003  r2 : f2168384  r1 : 000000b8  r0 : 00000000
      Flags: Nzcv  IRQs off  FIQs off  Mode SVC_32  ISA ARM  Segment kernel
      Control: 10c5387d  Table: 8249c019  DAC: 00000015
      ...
      Process swapper (pid: 0, stack limit = 0xc06a82f0)
      Stack: (0xc06a9f10 to 0xc06aa000)
      9f00:                                     fa200000 00000003 00000000 00000000
      9f20: 00000000 c0056bec fa200000 c0050acc 00000000 00000060 c06a9f60 c06feb5c
      9f40: c06b7d80 c06b7cc0 00000003 00000001 00000000 00000001 00000000 c00517b8
      9f60: 6b160155 18fd533e 0000044c 00000000 c0057178 c00562f0 c06b7d80 00000000
      9f80: c06feb5c c06b7cb0 00000000 c00519ac c06b7cb0 c06b7d80 c06b628c 00000002
      9fa0: 00000000 413fc082 00000000 c0395c9c c06a8000 c06fe088 c06b628c c06b6284
      9fc0: 80004059 c0040df4 c06adc9c 00000000 c0ca1240 c0008888 c00082c8 00000bbb
      9fe0: 80000100 c0032efc 10c53c7d c06ad080 c0032ef8 8000803c 00000000 00000000
      [<c005e89c>] (omap34xx_32k_read+0xc/0x28) from [<00000003>] (0x3)
      Code: bad PC value
      ---[ end trace f6b44fd29183e6a3 ]---
      Kernel panic - not syncing: Attempted to kill the idle task!
      [<c0044af4>] (unwind_backtrace+0x0/0xe0) from [<c04e1b74>] (panic+0x6c/0x1b0)
      [<c04e1b74>] (panic+0x6c/0x1b0) from [<c0076934>] (do_exit+0xa0/0x768)
      [<c0076934>] (do_exit+0xa0/0x768) from [<c00439f8>] (die+0x28c/0x2e0)
      [<c00439f8>] (die+0x28c/0x2e0) from [<c04e19e4>] (__do_kernel_fault.part.2+0x54/0x74)
      [<c04e19e4>] (__do_kernel_fault.part.2+0x54/0x74) from [<c04eb288>] (do_page_fault+0x2c8/0x308)
      [<c04eb288>] (do_page_fault+0x2c8/0x308) from [<c003b2b8>] (do_PrefetchAbort+0x34/0x98)
      [<c003b2b8>] (do_PrefetchAbort+0x34/0x98) from [<c04e9334>] (__pabt_svc+0x74/0xc0)
      [<c04e9334>] (__pabt_svc+0x74/0xc0) from [<c005e89c>] (omap34xx_32k_read+0xc/0x28)
      [<c005e89c>] (omap34xx_32k_read+0xc/0x28) from [<00000003>] (0x3)
      Rebooting in 1 seconds..

  The stack's return addresses, named: c0056bec
  pwrdm_post_transition+0x10, c0050acc omap_sram_idle+0x41c, c00517b8
  omap3_enter_idle+0x98, c0057178 omap2_pwrdm_set_next_pwrst,
  c00562f0 pwrdm_set_next_pwrst+0xb8, c00519ac
  omap3_enter_idle_bm+0x168, c0040df4 cpu_idle+0x50.

## Crash 2: 2026-12-09 (Wednesday), 6:41 AM

A blank screen after a wake, then a restart by hand. Not known to be
the same as crash 1: no panic message survived.

- **Build:** the same as crash 1 (MyNook 0.2.25, kernel built
  2026-12-06 14:50:39 UTC), running since crash 1's restart (2026-12-06
  7:45 PM), 2.5 days. Off mode on.
- **Before it:** asleep overnight from 9:09 PM (4.1 mA), woken by the
  power button at 6:41:08 AM ("Suspended for 34305.646 seconds", every
  power domain at its target). The screen lit (the backlight) but
  showed nothing, from that first press on; the power button four
  more times in 16 seconds changed nothing:

      6:41:08  wake (from the night's sleep)
      6:41:14  screen off   6:41:15  on
      6:41:19  screen off   6:41:21  on
      6:41:21  screen off   6:41:22  on
      6:41:23  screen off   6:41:24  on, first frame 476 ms later

  To the software every wake was normal: the panel powered up in
  356 ms, the display was awake after 388 ms, the first frame drawn
  at 476 ms, the same as any wake, and the picture layer was on (the
  reader's check for the 2026-11-30 blank screen, "the picture layer
  was off", never fired). So a lit, empty screen with every step
  reporting success: not the 2026-11-30 cause. Each time the screen
  went off, a sleep began and was called off
  within about 20 ms, while user programs were still being frozen
  ("Freezing of user space aborted", `ret = -16`): none of the four
  reached the hardware's sleep, so the last real power change was the
  wake at 6:41:08.
- **The end:** the kernel log's last line is at 6:41:25
  (`twl4030_usb_late_resume`, the USB side of the last screen-on); the
  reader's is the first frame at about 6:41:24. Nothing after: no
  panic, no oops, no error.
- **After:** the new kernel started at 6:42:18 AM, 53 seconds after
  the last line. (Its start, from the first `request_suspend_state`
  line: the UTC time printed there minus the kernel time beside it.)
  After crash 1 the same took 51 to 52 seconds from the panic
  (kernel start 7:44:57 PM), which is the bootloader's time. This
  restart was forced by hand, so either a cold start's bootloader is
  quicker than a warm one's or the hand restart came within seconds;
  either way the 53 seconds don't time the failure. The restart was
  **cold**: `ram_console: uncorrectable error in header`, so the
  memory had lost power and `/proc/last_kmsg` didn't exist (a forced
  power-off always loses it). Crash 1's was warm (`found existing
  buffer`). After the last wake the button was held until the Nook
  went off, nothing pressed in between. A hold opens the reader's
  power-off menu, which logs nothing, so the silence after 6:41:25
  doesn't say whether the Nook had stopped.
- **Unknown:** whether the Nook had hung or was still running with a
  dead picture, and so whether it's the same as crash 1. Next time:
  plug into the Mac before restarting. adb is on the USB connection
  from the start (with USB debugging on; "Connect to computer" only
  puts the books in the drive), so if the kernel is alive, its state
  can be read live. Crash 1's panic restarted warm,
  as installs do. The kernel logs since 2026-12-01 hold three other
  cold starts (2026-12-01 11:51 AM, 2026-12-02 12:48 PM, 2026-12-06
  9:14 AM); what came before each isn't recorded here.
- **Like crash 1:** the same kernel; awake with the screen just coming
  on, within seconds of a wake from a long sleep.
- **Off mode in idle, for scale:** about 25 minutes after the
  restart, `mpu_pwrdm` had gone fully off 4,553 times.
- **Kept on the Mac:** `os/out/kernels/crash-2026-12-09/` (MyNook's
  logs as of 7:04 AM).

## Crash 3: 2026-12-19 (Saturday), earlier in the day

The blank screen again, reported that evening. Not read yet: the
time, what came before, how it ended, and the logs. The kernel log
rotates at 1 MB (about a week of messages, 2026-12-01 to 08 for the
last one), so copy `/data/mynook` (as under "Catching one") the next
time the Nook is on the Mac, before about 2026-12-26.

## Crash 4: 2026-12-21 (Monday), 9:28 PM (the blank screen, caught alive)

The blank screen again, and this time the Nook was left running and
read over adb before any restart. The kernel was alive the whole time
(adb answered); only the picture was dead. That rules out a hang: it's
a display fault, not a crash.

- **Build:** MyNook 0.2.25, kernel built 2026-12-06 14:50 UTC (0006
  v5). Off mode on. Up since 2026-12-19 4:28 PM.
- **The trigger, in the log:** at 9:28:43 PM, the second the screen
  went off for sleep:

      omapdss DISPC error: GFX_FIFO_UNDERFLOW, disabling GFX

  The display controller (DISPC) streams the picture to the panel
  through a small buffer (FIFO) it keeps filled from memory. The FIFO
  ran dry mid-scan, the hardware raised an underflow, and the driver's
  handler DISABLED the graphics overlay (GFX). From then on nothing is
  sent to the panel. The Nook then slept 790 s and woke blank at
  9:41:54 PM; every later wake (he pressed power repeatedly) came up
  blank too, because GFX stays disabled until something re-enables it.
  Restarted by hand at 9:52:45 PM, which cleared it.
- **Confirmed by the clocks** (pm_debug/registers/current, world
  readable, no root; sampled while lit and blank vs after the restart
  while lit and working):
  - Blank, steady: CM_FCLKEN_DSS (0x48004e00) = 0, CM_IDLEST_DSS = 3
    (DSS functional clock gated off, module in standby). It flicks on
    for an instant at each wake, then falls back off: DISPC isn't
    streaming, so nothing holds the clock and hardware auto-idle gates
    it.
  - Working, steady: CM_FCLKEN_DSS = 1, CM_IDLEST_DSS = 0 (clock on,
    module actively fetching).
  - Samples: os/out/kernels/blank-2026-12-21/dss-samples-*.txt.
- **Why the reader's guard misses it:** screen_on() in
  reader/platform_fb.c re-enables the picture layer only when its
  sysfs flag (overlay0/enabled) reads 0 (the 2026-11-30 bug). Here the
  underflow handler disabled GFX inside DISPC while that sysfs flag
  still read 1, so the check never fired and "picture layer was off"
  was never logged. Different root cause from 2026-11-30, same symptom.
- **Logs:** os/out/kernels/blank-2026-12-21/ (live dmesg, MyNook's
  logs, the DSS samples, the register dumps).

## Finding (2026-12-21): crashes 2, 3 and 4 are one bug, not crash 1

The GFX_FIFO_UNDERFLOW line appears in kernel.log exactly three times,
one per blank episode, and nowhere else:

    Dec  8 21:09:21   (the sleep before crash 2's 2026-12-09 wake)
    Dec 19 13:17:03   (crash 3)
    Dec 21 21:28:43   (crash 4, tonight)

So the blank screen (crashes 2, 3, 4) is the display controller's GFX
FIFO underflowing and the driver disabling the graphics layer. It is
NOT crash 1 (2026-12-06), which was a kernel panic from corrupted CPU
state. Two separate problems.

The underflow fires at the screen-off / power transition, with off
mode on (the standing suspect for the power-transition timing). Fix
directions, none built yet (his 3-occurrence rule is met and the cause
is logged, so a fix is justified when he says go):

- Re-enable GFX on every wake regardless of the sysfs flag, or read
  DISPC's own GFX_ENABLE bit instead of the cached flag (needs root /
  a build, since DISPC registers are only reachable with the DSS clock
  on). Recovers the picture; doesn't stop the underflow.
- Stop the underflow: raise DISPC_GFX_FIFO_THRESHOLD, or keep the DSS
  functional clock / L3 bandwidth up across the screen-off transition
  so the FIFO doesn't starve, or reorder the blank sequence so DISPC
  finishes its last frame before its clock is cut.

## Fix (2026-12-22): kernel patch 0008

The handler (`dispc_error_worker`, dispc.c) disables GFX with
`dispc_enable_plane` and `dispc_go`, straight to the hardware, and
leaves the overlay's own state, `ovl->info.enabled`, set.
`overlay0/enabled` shows that state, which is why it read 1 over a
dead picture. Patch 0008 clears it in the handler, so after an
underflow the flag reads 0 and the reader's existing check at each
wake (`screen_on`, the 0.2.20 fix for the 2026-11-30 blank screen)
writes 1, which re-enables the overlay through the normal apply. A
normal wake is unchanged: only an underflow clears the flag. The
underflow itself still happens, but it comes as the screen goes off,
so it costs nothing once the next wake heals it.

Not chosen:

- Turning the picture layer off and on at every wake, from the
  reader: no kernel change, but it reprograms the overlay at every
  wake for a fault seen three times in two weeks.
- Stopping the underflow: the FIFO's high threshold is already its
  size minus 1 (`dispc_setup_plane`), and the rest means changing the
  power transition's timing, where the other bugs of this kind were.

**Checked on the Nook, 2026-12-22** (kernel built 10:48 UTC,
`os/out/kernels/uAltImg-0008-gfx-underflow`, `System.map` beside it):

- it installed and started ("update: uAltImg installed");
- sleep and wake as before: panel up in 341 ms, first frame at 535 ms;
- from the state an underflow now leaves (`overlay0/enabled` 0,
  written by hand while asleep at 5:57 AM), the next wake logged
  "screen on: the picture layer was off; switching it on worked",
  `overlay0/enabled` read 1 again, and the first frame came at 494 ms.

Not checked: the patched line itself, which only a real underflow
runs. At the next one, `kernel.log` should show the underflow line
and the reader's `log` that line at the next wake, instead of a blank
screen.

Also checked:

- `omapfb omapfb: failed to apply dispc config` at every start comes
  from the boot-time setup of the TV output (just after "cannot apply
  mgr(tv) on inactive device"), the same since 2026-12-05 at least.
  Harmless.
- The stuck-USB fix in 0006 ran at 9:28:43 PM on 2026-12-21, the same
  second as crash 4's underflow. Not related: crash 2's underflow
  (2026-12-08) came with no `usb otg:` line at all, and most of the
  2026-12-20 to 21 stuck-USB fixes came with no underflow.
