#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# First-light check, run ON the QNX target after scripts/build-qnx.sh:
# start smb-piix4, confirm /dev/i2c0 and the DDK devctls, read the QEMU
# SPD EEPROMs, check that an empty address is reported as NACK, stop the
# driver by its recorded pid. Prints a transcript (no timing figures).
# Usage: sh scripts/s2-first-light.sh [port] > results/qnx/s2-first-light.txt
set -u
PATH=/usr/bin:/proc/boot:/system/bin:$PATH
cd "$(dirname "$0")/.."
PORT=${1:-0x700}
UNIT=0
DEV=/dev/i2c$UNIT
BIN=build/qnx
PIDFILE=$(pwd)/smb-piix4.pid
EMPTY_ADDR=0x30

run() { echo "\$ $*"; "$@" 2>&1; echo "[rc=$?]"; }

echo "# qnx-smbus first light"
echo "target: qnx-target ($(uname -s) $(uname -r) $(uname -m))"
echo "source: $(cat .source-rev 2>/dev/null || echo unknown)"
echo
echo "## PCI function (pci-tool -v, PIIX4 SMBus lines)"
sudo -n pci-tool -v 2>&1 | grep -i -A2 '7113' | head -6
echo
echo "## before the driver"
run ls $DEV
if [ -e "$DEV" ]; then
    echo "ABORT: $DEV already exists; not replacing another driver"; exit 3
fi
echo
echo "## start"
rm -f "$PIDFILE"
echo "\$ sudo -n $BIN/smb-piix4 -p $PORT -w $PIDFILE -v --u $UNIT &"
sudo -n "$BIN/smb-piix4" -p "$PORT" -w "$PIDFILE" -v --u $UNIT > smb-piix4.log 2>&1 &
i=0
while [ $i -lt 20 ] && ! { [ -s "$PIDFILE" ] && [ -e "$DEV" ]; }; do sleep 1; i=$((i + 1)); done
cat smb-piix4.log
PID=$(cat "$PIDFILE" 2>/dev/null)
[ -n "$PID" ] || { echo "FAIL driver did not start"; exit 1; }
echo "driver pid recorded: $PID"
run ls -l $DEV
echo
echo "## devctl through the DDK resource manager"
for a in 0x50 0x51 0x52 0x53 0x54 0x55 0x56 0x57; do
    run sudo -n "$BIN/i2c-probe" -d $DEV -a $a -r 0x00
done
run sudo -n "$BIN/i2c-probe" -d $DEV -a $EMPTY_ADDR -r 0x00
echo
echo "## driver log (-v)"
cat smb-piix4.log
echo
echo "## stop (by recorded pid)"
run sudo -n kill "$PID"
sleep 1
rm -f "$PIDFILE"
run ls $DEV
echo "\$ pidin -p $PID"
pidin -p "$PID" 2>&1 | grep -v '^ *pid ' || echo "(no process $PID)"
echo "\$ pidin | grep smb-piix4"
pidin 2>&1 | grep '[s]mb-piix4' || echo "(no smb-piix4 running)"
