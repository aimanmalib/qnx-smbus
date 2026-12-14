#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# A second device on the PIIX4 bus, run ON the QNX target after
# scripts/build-qnx.sh (docs/decisions/0009). The driver is the one from
# scripts/e2e-qnx.sh, unchanged; only the QEMU command line differs:
#   -device ipmi-bmc-sim,id=bmc0 -device smbus-ipmi,bmc=bmc0,address=0x10
#   -device i2c-ddc,address=0x58
# Starts smb-piix4, scans, asks the BMC for its IPMI device ID over SSIF and
# reads the display's EDID, then stops the driver by its recorded pid.
# One PASS/FAIL/SKIP line per step; no timing figures.
# Exit status: number of failed steps; 3 when neither device is on the bus.
# Usage: sh scripts/second-device-qnx.sh [port] [bmc-addr] [ddc-addr] > results/qnx/s5-second-device.txt
set -u
PATH=/usr/bin:/proc/boot:/system/bin:$PATH
cd "$(dirname "$0")/.."
PORT=${1:-0x700}
BMC_ADDR=${2:-0x10}
DDC_ADDR=${3:-0x58}
UNIT=0
BIN=build/qnx
EXIT_SKIP=3
. scripts/qnx-driver.sh

SEEN=0

run_header "qnx-smbus: a second device on the bus (smb-piix4 unchanged + smbus-tool)"

echo "## 1. start the driver"
driver_start; check $? "driver start (pid ${PID:-none}, $DEV)"
[ -n "${PID:-}" ] || { cat "$LOG"; echo "RESULT: driver did not start"; exit 100; }

echo
echo "## 2. scan"
scan_eeproms

echo
echo "## 3. IPMI BMC on SSIF at $BMC_ADDR"
tool ipmi-id "$BMC_ADDR"
if [ "$RC" = 0 ]; then
    SEEN=1
    check 0 "second-device ipmi $BMC_ADDR:$(echo "$OUT" | sed -n 's/^.*Get Device ID://p')"
    tool ipmi "$BMC_ADDR" 0x06 0x04
    check "$RC" "ipmi $BMC_ADDR Get Self Test"
elif echo "$OUT" | grep -q "response netfn"; then
    # SSIF answered but refused Get Device ID (padded to three message bytes,
    # see ADR 0009): ask with a request that carries data and needs no pad.
    SEEN=1
    echo "(Get Device ID refused; Get Channel Info carries a data byte and is sent unpadded)"
    tool ipmi "$BMC_ADDR" 0x06 0x42 0x0e
    check "$RC" "second-device ipmi $BMC_ADDR Get Channel Info"
elif on_bus "$BMC_ADDR"; then
    SEEN=1
    check 1 "second-device ipmi $BMC_ADDR (answers the scan, not SSIF)"
else
    echo "SKIP ipmi $BMC_ADDR: no device"
fi

echo
echo "## 4. EDID display at $DDC_ADDR"
if on_bus "$DDC_ADDR"; then
    SEEN=1
    tool edid "$DDC_ADDR"
    check "$RC" "second-device edid $DDC_ADDR:$(echo "$OUT" | sed -n "s/^edid $DDC_ADDR: EDID/ EDID/p")"
else
    echo "SKIP edid $DDC_ADDR: no device"
fi

echo
echo "## 5. stop (by recorded pid)"
stop_and_check

echo
if [ "$SEEN" = 0 ]; then
    echo "SKIP second-device: not on the QEMU command line"
    echo "RESULT: $((STEPS - FAILS))/$STEPS steps passed, no second device"
    [ "$FAILS" = 0 ] && exit $EXIT_SKIP
    exit $FAILS
fi
echo "RESULT: $((STEPS - FAILS))/$STEPS steps passed"
exit $FAILS
