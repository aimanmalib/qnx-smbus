#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Robustness and privilege check, run ON the QNX target after
# scripts/build-qnx.sh, as an ordinary user with sudo for the driver start:
#   1. the driver drops root after start-up (-U uid:gid) and keeps only the
#      abilities it needs; clients run as the same ordinary user
#   2. two clients at once never see each other's data
#   3. a client killed mid-loop does not disturb the driver or other clients
#   4. a driver killed with SIGKILL mid-loop ends the client with an error
#      (no hang) and a restarted driver serves the same data
# The bytes it overwrites are saved and restored. One PASS/FAIL line per
# step; no timing figures. Exit status = number of failed steps.
# Usage: sh scripts/robust-qnx.sh [port] > results/qnx/s4-robust.txt
set -u
PATH=/usr/bin:/proc/boot:/system/bin:$PATH
cd "$(dirname "$0")/.."
PORT=${1:-0x700}
UNIT=0
BIN=build/qnx
RUN_AS="$(id -u):$(id -g)"
A_ADDR=0x50
B_ADDR=0x51
OFF=0x00
A_TEXT="qnx-smbus A 0x50"
B_TEXT="qnx-smbus B 0x51"
LEN=16
READS=200
. scripts/qnx-driver.sh

FAILS=0
STEPS=0
check() { STEPS=$((STEPS + 1)); if [ "$1" = 0 ]; then echo "PASS $2"; else echo "FAIL $2"; FAILS=$((FAILS + 1)); fi; }
# Clients run WITHOUT sudo: the node belongs to the driver's user.
tool() {
    echo "\$ smbus-tool $*"
    OUT=$("$BIN/smbus-tool" -d "$DEV" "$@" 2>&1)
    RC=$?
    [ -n "$OUT" ] && echo "$OUT"
    echo "[rc=$RC]"
}
# Start "smbus-tool loop" in the background; LOOP_PID, output in $1.
loop_bg() {
    out=$1; shift
    echo "\$ smbus-tool loop $* > ${out} &"
    "$BIN/smbus-tool" -d "$DEV" loop "$@" > "$out" 2>&1 &
    LOOP_PID=$!
}
has_reference() { grep 'reference taken' "$1" > /dev/null 2>&1; }
alive() { kill -0 "$1" 2> /dev/null; }
dead() { ! alive "$1"; }
show() { echo "--- $1:"; cat "$1"; }

echo "# qnx-smbus robustness (smb-piix4 + smbus-tool)"
echo "target: qnx-target ($(uname -s) $(uname -r) $(uname -m))"
echo "source: $(cat .source-rev 2>/dev/null || echo unknown)"
echo "client user: $(id -un) ($(id -u):$(id -g))"
echo "fingerprint (cksum):"
cksum "$BIN/smb-piix4" "$BIN/smbus-tool" | sed "s|$(pwd)/||"
echo
if [ -e "$DEV" ]; then
    echo "ABORT: $DEV already exists; not replacing another driver"; exit 100
fi

echo "## 1. start as root, then run as $RUN_AS"
driver_start -U "$RUN_AS" -v; check $? "driver start (pid ${PID:-none}, $DEV)"
[ -n "${PID:-}" ] || { cat "$LOG"; echo "RESULT: driver did not start"; exit 100; }
echo "--- driver log:"; cat "$LOG"
run pidin -p "$PID" user
run pidin -p "$PID" abilities
run ls -l "$DEV"
uid=$(pidin -p "$PID" user 2>/dev/null | awk 'NR == 2 { print $3 }')
grep 'setuid(0) refused' "$LOG" > /dev/null; refused=$?
tool info; info_rc=$RC
[ "$uid" = "${RUN_AS%%:*}" ] && [ "$refused" = 0 ] && [ "$info_rc" = 0 ]
check $? "non-root (driver uid $uid, root not regainable, client without sudo)"

echo
echo "## 2. two clients at once"
tool -x read $A_ADDR $OFF $LEN; ORIG_A=$OUT
tool -x read $B_ADDR $OFF $LEN; ORIG_B=$OUT
tool write $A_ADDR $OFF -s "$A_TEXT"; w1=$RC
tool write $B_ADDR $OFF -s "$B_TEXT"; w2=$RC
check $((w1 + w2)) "distinct data on $A_ADDR and $B_ADDR"
loop_bg loop-a.out $A_ADDR $OFF $LEN $READS; pa=$LOOP_PID
loop_bg loop-b.out $B_ADDR $OFF $LEN $READS; pb=$LOOP_PID
wait $pa; ra=$?
wait $pb; rb=$?
show loop-a.out; show loop-b.out
fin="finished after $READS read(s), 0 mismatch(es)"
grep "$fin" loop-a.out > /dev/null && grep "$fin" loop-b.out > /dev/null && [ $ra = 0 ] && [ $rb = 0 ]
check $? "two-clients ($READS reads each, no mixed data)"

echo
echo "## 3. kill a client in the middle of its loop"
loop_bg loop-a.out $A_ADDR $OFF $LEN 0; pa=$LOOP_PID
wait_for has_reference loop-a.out
run kill -9 "$pa"
wait $pa 2> /dev/null
tool loop $B_ADDR $OFF $LEN $READS
case "$OUT" in *"$fin"*) ok=$RC ;; *) ok=1 ;; esac
alive "$PID" && [ "$(cat "$PIDFILE")" = "$PID" ] || ok=1
check $ok "client-kill (driver pid $PID still serving)"

echo
echo "## 4. kill the driver (SIGKILL) while a client is looping"
loop_bg loop-a.out $A_ADDR $OFF $LEN 0; pa=$LOOP_PID
wait_for has_reference loop-a.out
run kill -9 "$PID"
wait_for dead "$pa"
ok=0
if alive "$pa"; then
    echo "client still blocked; stopping it"; kill -9 "$pa"; ok=1
fi
wait $pa 2> /dev/null; ra=$?
show loop-a.out
echo "[client rc=$ra]"
grep 'stopped by an error' loop-a.out > /dev/null && [ $ra = 1 ] || ok=1
wait_for driver_gone; driver_gone || ok=1
run ls "$DEV"
rm -f "$PIDFILE"
check $ok "driver-kill (client ended with an error, no hang)"
driver_start -U "$RUN_AS" -v; ok=$?
tool -x read $A_ADDR $OFF $LEN; a=$OUT
tool loop $B_ADDR $OFF $LEN $READS
case "$OUT" in *"$fin"*) ;; *) ok=1 ;; esac
[ "$ok" = 0 ] && [ "$a" = "$(hex_of "$A_TEXT")" ]
check $? "driver restarted (pid ${PID:-none}); clients served the same data"

echo
echo "## 5. restore the original bytes"
ok=1
if [ -n "$ORIG_A" ] && [ -n "$ORIG_B" ]; then
    # shellcheck disable=SC2086
    tool write $A_ADDR $OFF $ORIG_A && tool write $B_ADDR $OFF $ORIG_B
    tool -x read $A_ADDR $OFF $LEN; a=$OUT
    tool -x read $B_ADDR $OFF $LEN; b=$OUT
    [ "$a" = "$ORIG_A" ] && [ "$b" = "$ORIG_B" ] && ok=0
fi
check $ok "restore original EEPROM bytes"
rm -f loop-a.out loop-b.out

echo
echo "## 6. stop (by recorded pid)"
driver_stop
run ls $DEV
echo "\$ pidin | grep smb-piix4"
if pidin 2>&1 | grep '[s]mb-piix4'; then ok=1; else echo "(no smb-piix4 running)"; ok=0; fi
check $ok "driver stopped, $DEV removed"

echo
echo "RESULT: $((STEPS - FAILS))/$STEPS steps passed"
exit $FAILS
