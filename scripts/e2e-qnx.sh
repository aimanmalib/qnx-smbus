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
EXPECT_DEVICES="0x50 0x51 0x52 0x53 0x54 0x55 0x56 0x57"
TEXT_ADDR=0x50
TEXT_OFF=0x00
TEXT="qnx-smbus e2e"
FILE_ADDR=0x51
FILE_OFF=0x40
FILE_BIN=$(pwd)/e2e-pattern.bin
EMPTY_ADDR=0x30
RESERVED_ADDR=0x7f
. scripts/qnx-driver.sh

FAILS=0
STEPS=0
check() { STEPS=$((STEPS + 1)); if [ "$1" = 0 ]; then echo "PASS $2"; else echo "FAIL $2"; FAILS=$((FAILS + 1)); fi; }
# Run smbus-tool as root (/dev/i2c0 is root 0660), show it, keep OUT and RC.
tool() {
    echo "\$ smbus-tool $*"
    OUT=$(sudo -n "$BIN/smbus-tool" -d "$DEV" "$@" 2>&1)
    RC=$?
    [ -n "$OUT" ] && echo "$OUT"
    echo "[rc=$RC]"
}
# Bytes of a string as "0x.. 0x..", the format of "smbus-tool -x read".
hex_of() { printf '%s' "$1" | od -An -v -tx1 | tr -s ' \n' '  ' | sed 's/^ *//; s/ *$//; s/\([0-9a-f][0-9a-f]\)/0x\1/g'; }
count_of() { set -- $1; echo $#; }

echo "# qnx-smbus end-to-end (smb-piix4 + smbus-tool)"
echo "target: qnx-target ($(uname -s) $(uname -r) $(uname -m))"
echo "source: $(cat .source-rev 2>/dev/null || echo unknown)"
echo "fingerprint (cksum):"
cksum "$BIN/smb-piix4" "$BIN/smbus-tool" | sed "s|$(pwd)/||"
echo
if [ -e "$DEV" ]; then
    echo "ABORT: $DEV already exists; not replacing another driver"; exit 100
fi

echo "## 1. start the driver"
driver_start; check $? "driver start (pid ${PID:-none}, $DEV)"
[ -n "${PID:-}" ] || { cat "$LOG"; echo "RESULT: driver did not start"; exit 100; }
tool info; check $RC "driver info"

echo
echo "## 2. scan"
tool scan
case "$OUT" in *"found 8 device(s): $EXPECT_DEVICES") ok=0 ;; *) ok=1 ;; esac
check $ok "scan 8 devices ($EXPECT_DEVICES)"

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
echo "\$ od -An -tx1 $(basename "$FILE_BIN")"; od -An -tx1 "$FILE_BIN"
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
driver_stop
run ls $DEV
echo "\$ pidin | grep smb-piix4"
if pidin 2>&1 | grep '[s]mb-piix4'; then ok=1; else echo "(no smb-piix4 running)"; ok=0; fi
check $ok "driver stopped, $DEV removed"

echo
echo "RESULT: $((STEPS - FAILS))/$STEPS steps passed"
exit $FAILS
