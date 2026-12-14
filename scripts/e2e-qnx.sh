#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# End-to-end check, run ON the QNX target after scripts/build-qnx.sh:
# start smb-piix4, scan the bus, write and read back the QEMU SPD EEPROMs
# with smbus-tool, restart the driver and check the data is still there,
# check NACK reporting on an empty address, restore the original bytes and
# stop the driver by its recorded pid. One PASS/FAIL line per step; no
# timing figures. Exit status = number of failed steps.
# Usage: sh scripts/e2e-qnx.sh [port] > results/qnx/s3-e2e.txt
set -u
PATH=/usr/bin:/proc/boot:/system/bin:$PATH
cd "$(dirname "$0")/.."
PORT=${1:-0x700}
UNIT=0
BIN=build/qnx
TEXT_ADDR=0x50
TEXT_OFF=0x00
TEXT="qnx-smbus e2e"
FILE_ADDR=0x51
FILE_OFF=0x40
FILE_BIN=e2e-pattern.bin
EMPTY_ADDR=0x30
RESERVED_ADDR=0x7f
. scripts/qnx-driver.sh

count_of() { set -- $1; echo $#; }

run_header "qnx-smbus end-to-end (smb-piix4 + smbus-tool)"

echo "## 1. start the driver"
driver_start; check $? "driver start (pid ${PID:-none}, $DEV)"
[ -n "${PID:-}" ] || { cat "$LOG"; echo "RESULT: driver did not start"; exit 100; }
tool info; check $RC "driver info"

echo
echo "## 2. scan"
scan_eeproms

echo
echo "## 3. write a string, read it back"
TEXT_LEN=${#TEXT}
FILE_HEX="0x51 0x4e 0x58 0x00 0x7f 0x80 0xa5 0xff"
FILE_LEN=$(count_of "$FILE_HEX")
tool -x read $TEXT_ADDR $TEXT_OFF "$TEXT_LEN"; ORIG_TEXT=$OUT
tool -x read $FILE_ADDR $FILE_OFF "$FILE_LEN"; ORIG_FILE=$OUT
tool write $TEXT_ADDR $TEXT_OFF -s "$TEXT"; check $RC "write \"$TEXT\" to $TEXT_ADDR"
tool read $TEXT_ADDR $TEXT_OFF 16
tool -x read $TEXT_ADDR $TEXT_OFF "$TEXT_LEN"
[ "$OUT" = "$(hex_of "$TEXT")" ]; check $? "read back \"$TEXT\" from $TEXT_ADDR"

echo
echo "## 4. eeprom-write a binary file (write + read-back verify)"
for v in $FILE_HEX; do printf "\\$(printf '%03o' "$v")"; done > "$FILE_BIN"
echo "\$ od -An -tx1 $FILE_BIN"; od -An -tx1 "$FILE_BIN"
tool eeprom-write $FILE_ADDR "$FILE_BIN" $FILE_OFF
case "$OUT" in *"written and verified"*) ok=$RC ;; *) ok=1 ;; esac
check $ok "eeprom-write $FILE_LEN bytes to $FILE_ADDR"

echo
echo "## 5. restart the driver; data must still be on the device"
driver_stop; check $? "driver stopped (pid $PID)"
driver_start; check $? "driver restarted (pid ${PID:-none})"
tool -x read $TEXT_ADDR $TEXT_OFF "$TEXT_LEN"
[ "$OUT" = "$(hex_of "$TEXT")" ]; check $? "persist after restart ($TEXT_ADDR)"
tool -x read $FILE_ADDR $FILE_OFF "$FILE_LEN"
[ "$OUT" = "$FILE_HEX" ]; check $? "persist after restart ($FILE_ADDR)"

echo
echo "## 6. errors are reported, not hidden"
tool read $EMPTY_ADDR 0x00
case "$OUT" in *NACK*) ok=$([ "$RC" = 1 ] && echo 0 || echo 1) ;; *) ok=1 ;; esac
check $ok "nack $EMPTY_ADDR"
tool read $RESERVED_ADDR 0x00
[ "$RC" = 2 ]; check $? "reserved address $RESERVED_ADDR refused (usage error)"

echo
echo "## 7. restore the original bytes"
ok=1
if [ "$(count_of "$ORIG_TEXT")" = "$TEXT_LEN" ] && [ "$(count_of "$ORIG_FILE")" = "$FILE_LEN" ]; then
    # shellcheck disable=SC2086
    tool write $TEXT_ADDR $TEXT_OFF $ORIG_TEXT && tool write $FILE_ADDR $FILE_OFF $ORIG_FILE
    tool -x read $TEXT_ADDR $TEXT_OFF "$TEXT_LEN"; a=$OUT
    tool -x read $FILE_ADDR $FILE_OFF "$FILE_LEN"; b=$OUT
    [ "$a" = "$ORIG_TEXT" ] && [ "$b" = "$ORIG_FILE" ] && ok=0
fi
check $ok "restore original EEPROM bytes"
rm -f "$FILE_BIN"

echo
echo "## 8. stop (by recorded pid)"
stop_and_check

echo
echo "RESULT: $((STEPS - FAILS))/$STEPS steps passed"
exit $FAILS
