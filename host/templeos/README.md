<h1><img src="../../docs/logo/microfahr-mark.svg" alt="" height="32"> TempleOS</h1>

**Status: 2026-12-06. `examples/fire.mfahr` runs in TempleOS V5.03 under QEMU, in full colour, and quits on Esc or q. Tested, not
proved.**

<img src="fire.png" alt="fire in TempleOS, after 75 frames" width="640">

TempleOS has only HolyC. The machine is nanoFahr's C VM translated into HolyC, from nanoFahr's `templeos/` (its
`docs/templeos.md` says how, and how it is tested). `MfRun.HC` here is the host around it: `host/mfrun.c` and `host/mfwindow.c` in
HolyC.

## Running a program

```bash
mfc examples/fire.mfahr --nfb -o FIRE.NFB
```

Put `FIRE.NFB` on a disk TempleOS can read, with nanoFahr's `NfFloat.HC`, `NfVm.HC` and `NfRun.HC` and this directory's `MfRun.HC`,
then at its prompt:

```
#include "NfFloat"
#include "NfVm"
#include "NfRun"
#include "MfRun"
MfRun("FIRE.NFB");
```

`host/templeos/run.sh [program.mfahr] [frames]` does all of it under QEMU: it compiles the program, boots TempleOS from its live CD
with the files on a disk, runs the program, saves the screen once the frames asked for are shown (`build/templeos/fire.png`),
presses Esc and waits for the program to quit. It needs nanoFahr's `templeos/tos.sh` and what that needs: `NANOFAHR`, by default
`../nanoFahr`, and `MFC`, by default `build/mfc`.

## The file

`MfRun` takes what `mfc` writes: the bytecode of `mfc --nfb`, or a built program, which is the runner, then the bytecode, then its
length in 8 bytes, little-endian, then `MFAHRBIN`. From a built program it takes the bytecode as `host/mfrun.c` does, and ignores
the runner, which is Arm64 code. It is loaded as `mfrun` loads it: no fuel limit, 4 GiB of memory and of I/O, 16 capabilities, the
f64 module.

## The host

The same five capabilities as a built program's:

| | | Here |
|---|---|---|
| 1 | print | To the serial port, as the screen belongs to the window |
| 2 | read stdin | Nothing: there is no standard input |
| 3 | `window_open(w, h)` | Sets a 32-bit mode and centres the frame, scaled up to twice as the screen allows. 0, or -1 |
| 4 | `window_show(rgba)` | Converts the frame to the card's BGRX and writes it straight to its memory |
| 5 | `poll_event` | Esc or q is a quit, kind 1, once; another key is kind 2, with the key |

Every check before a host call runs is the VM's, and the HolyC reads only what the program gave it.

**The screen.** TempleOS draws 640x480 in sixteen colours, which would band fire's shades. QEMU's and Bochs's video card has the
DISPI registers, which set a mode with a linear framebuffer and no BIOS call; the framebuffer's address is the card's PCI BAR0.
TempleOS's own windows keep drawing to the planar VGA window at 0xA0000, the first 64 KiB of the same memory, so the visible page
starts 32 rows in, out of their way. When the program ends, a 640x480 4-bit mode is set, which puts back the shift mode that
setting the 32-bit one changed in the VGA graphics controller; then DISPI is turned off, which gives the card back to the VGA
registers, as the 4-bit DISPI mode left on shows the desktop tiled four times across; then `VGAFlush` makes TempleOS redraw all of
its screen. Without any one of the three the desktop comes back garbled. Real hardware has no DISPI registers, and there
`window_open` gives -1.

**Keys.** TempleOS multitasks cooperatively, and keys reach a task through the window manager, a task of its own. A program in its
main loop never gives way, so `poll_event` calls `Yield` before it looks.

## Speed

Under QEMU's TCG on Apple silicon, from 0.04 to 0.11 frames a second, 9 to 26 s a frame, depending on what else the host is doing:
5 frames in 45 s and in 88 s, and 77 frames in 1,994 s with the screen also served over VNC. A frame of fire is about 8.9 million
VM steps, so 1 to 3 µs a step, as nanoFahr's benchmarks take there. The same program built by `mfc` runs at the display's rate on
the Mac. On real x86-64 hardware or under KVM TempleOS would be far faster; it was not timed there.
