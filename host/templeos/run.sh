#!/bin/bash
# Runs a microFahr program in TempleOS, under QEMU, and takes a screenshot of its window. From the repository root:
#
#   host/templeos/run.sh [program.mfahr] [frames]       default examples/fire.mfahr, 3 frames
#
# mfc compiles the program to bytecode (--nfb). nanoFahr's TempleOS machine (NANOFAHR, default ../nanoFahr: its templeos/tos.sh)
# boots from the live CD with a disk holding nanoFahr's VM in HolyC, this directory's MfRun.HC and the bytecode, compiles them and
# runs the program. Once it has shown the frames asked for, the screen is saved to build/templeos/<program>.png, Esc is pressed,
# and the program's quit is waited for; build/templeos/after.png is the screen it leaves behind. What the guest says, a line a frame and the frame rate at the end, comes back on its
# serial port. Needs what nanoFahr's templeos/test.sh needs, and an mfc (MFC, default build/mfc).
set -eu
cd "$(dirname "$0")/../.."
SRC="${1:-examples/fire.mfahr}"
FRAMES="${2:-3}"
NANOFAHR="$(cd "${NANOFAHR:-../nanoFahr}" && pwd)"
MFC="${MFC:-build/mfc}"
T="$NANOFAHR/templeos/tos.sh"
NB="$NANOFAHR/build/templeos"
B=build/templeos
NAME=$(basename "$SRC" .mfahr | tr a-z A-Z)
mkdir -p $B
[ -x "$MFC" ] || { echo "no mfc at $MFC: make, or set MFC"; exit 1; }
[ -x "$T" ] || { echo "no $T: set NANOFAHR to a nanoFahr checkout with templeos/"; exit 1; }

"$MFC" "$SRC" --nfb -o $B/$NAME.NFB
{
    echo '// Written by host/templeos/run.sh.'
    echo '#include "C:/NfFloat.HC"'
    echo '#include "C:/NfVm.HC"'
    echo '#include "C:/NfRun.HC"'
    echo '#include "C:/MfRun.HC"'
    echo 'NfSay("MF-BEGIN");'
    echo "MfRun(\"C:/$NAME.NFB\");"
    echo 'NfSay("MF-END");'
} > $B/Run.HC

"$T" stop >/dev/null
"$T" disk "$NANOFAHR"/templeos/NfFloat.HC "$NANOFAHR"/templeos/NfVm.HC "$NANOFAHR"/templeos/NfRun.HC \
    host/templeos/MfRun.HC $B/Run.HC $B/$NAME.NFB >/dev/null
for try in 1 2 3; do
    "$T" boot
    "$T" live && break
    "$T" shot $B/fail.png; "$T" stop
    [ $try = 3 ] && { echo "FAIL the CD did not come up: $B/fail.png"; exit 1; }
done
"$T" type '#include "C:/Run.HC";'
"$T" key ret
"$T" wait MF-BEGIN 600 || { "$T" shot $B/fail.png; "$T" stop; echo "FAIL it did not compile: $B/fail.png"; exit 1; }
"$T" wait "^frame $FRAMES at" "${MF_TOS_TIMEOUT:-3600}" || { "$T" shot $B/fail.png; "$T" stop; echo "FAIL no frame $FRAMES"; exit 1; }
"$T" shot $B/$(basename "$SRC" .mfahr).png >/dev/null
"$T" key esc
"$T" wait MF-END 600 || { "$T" shot $B/fail.png; "$T" stop; echo "FAIL it did not quit on Esc: $B/fail.png"; exit 1; }
sleep 2
"$T" shot $B/after.png >/dev/null
"$T" stop >/dev/null
tr -d '\r' < "$NB/serial.txt" | tee $B/serial.txt | grep -v '^frame '
echo "screenshots: $B/$(basename "$SRC" .mfahr).png, $B/after.png"
