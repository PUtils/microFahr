# microFahr on Plan 9

`plan9/` builds `mfrun`, a runner for 9front that runs a program `mfc --nfb` wrote. A program that opens a window gets a rio window.
`examples/fire.mfahr` runs in rio on 9front amd64 and arm64.

The runner is native Plan 9 C, built by 9front's own compilers with `mk`, not APE. Its VM is nanoFahr's C VM, `web/nf_vm.c`, the
one a web page runs, loaded by `web/nfweb.c`. It is built with the small C99 headers in nanoFahr's `plan9/include`, as nanoFahr's
`nfrun` for Plan 9 is. CakeML has no Plan 9 output, so the proved runner `host/mfrun.c` carries cannot run here. This VM is tested
against the proved machine, not proved; nanoFahr's `docs/plan9.md` says what that leaves.

## Building

The mkfile needs a nanoFahr checkout that has `plan9/`, beside this repository, or `NANOFAHR=path`. On 9front:

```rc
cd microFahr/plan9
mk              # 6.out on amd64, 7.out on arm64
mk install      # /$objtype/bin/mfrun
```

The program is compiled on any machine with `mfc`, and the bytecode file is copied over:

```bash
mfc --nfb examples/fire.mfahr -o fire.nfb
```

```rc
mfrun fire.nfb
mfrun -s fire.nfb       # and the frames shown and the rate, on fd 2, at the end
```

`mfrun` also runs bytecode packed at its own end as `mfc` packs it: the runner, then the bytecode, then its length in 8
little-endian bytes, then `MF_MAGIC`. It finds that through `/proc/N/text`.

## What it offers

The same capabilities as `host/mfrun.c` built with the window:

| Cap | |
|---|---|
| 1 | write to fd 1 |
| 2 | read from fd 0 |
| 3 | open the window: the rio window `mfrun` runs in |
| 4 | show a frame |
| 5 | poll for an event |

A frame is loaded into an `XBGR32` image, the program's r, g, b, a bytes as they are in memory. It is scaled up by the largest whole
number that fits the window, drawn centred, and shown at most 60 times a second. Resizing the window rescales it.

Del, `q`, and deleting the window all give the program a quit event. Other keys and button 1 give key and mouse events, with the
mouse in frame pixels. rio posts `hangup` when a window is deleted. event(2)'s own note handler would exit on that before the program
could see it, so `mfrun` registers its handler first and turns the note into a quit. After a quit, `mfrun` reads no more events.

The exit status is the halt value in decimal, empty for 0. After a trap it is `stopped`, for a refused program `refused`, and
`memory` when it does not fit.

## Tested

`examples/fire.mfahr` was run on 9front in QEMU on an Apple M-series Mac:

- **amd64:** under TCG emulation, VESA 1024×768×32.
- **arm64:** with Hypervisor.framework. QEMU's `virt` machine has no display 9front drives, so rio runs inside `vncs`.

Each run printed every frame's 32-bit FNV-1a hash (`MF_HASH=1`), as `build/mfrun_record` does. All of them matched the frames
`mfrun_record` draws on macOS: 33 on amd64 and 21 on arm64.

| | Frame rate | Time drawing |
|---|---|---|
| arm64, Hypervisor.framework | 0.4 to 0.8 frames a second | 1–2% |
| amd64, TCG | about 0.04 frames a second | 1% |

The time goes to the VM. The C VM built by 9front's compilers is an unoptimised interpreter; drawing is 1 or 2% of the run. The
amd64 figure is also slowed by emulation. On macOS the same program runs at 60 frames a second, on the proved runner's compiled code.

`q` and deleting the window were both tested on both architectures. In each case the program saw its quit, `-s` printed its line,
and `mfrun` exited.
