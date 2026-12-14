#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Shared helpers for the on-target scripts (sourced, not run): start
# smb-piix4 and record its pid, stop it by that pid only; result-file
# header, PASS/FAIL steps, the EEPROM scan; small text helpers.
# Expects: PORT, UNIT, BIN; sets DEV, PIDFILE, LOG, PID, FAILS, STEPS.
DEV=/dev/i2c${UNIT:-0}
PIDFILE=$(pwd)/smb-piix4.pid
LOG=$(pwd)/smb-piix4.log
START_WAIT=${START_WAIT:-20}

# Bytes of a string as "0x.. 0x..", the format of "smbus-tool -x read".
hex_of() { printf '%s' "$1" | od -An -v -tx1 | tr -s ' \n' '  ' | sed 's/^ *//; s/ *$//; s/\([0-9a-f][0-9a-f]\)/0x\1/g'; }
run() { echo "\$ ${*:-}"; "$@" 2>&1; echo "[rc=$?]"; }

# Wait (bounded, in whole seconds) until "$@" succeeds.
wait_for() {
    i=0
    while [ $i -lt "$START_WAIT" ] && ! "$@"; do sleep 1; i=$((i + 1)); done
    "$@"
}

driver_ready() { [ -s "$PIDFILE" ] && [ -e "$DEV" ]; }
driver_gone() { [ ! -e "$DEV" ]; }

driver_start() {
    rm -f "$PIDFILE"
    echo "\$ sudo -n $BIN/smb-piix4 -p $PORT -w ./${PIDFILE##*/} ${*:+$* }--u ${UNIT:-0} &"
    sudo -n "$BIN/smb-piix4" -p "$PORT" -w "$PIDFILE" ${1+"$@"} --u "${UNIT:-0}" > "$LOG" 2>&1 &
    wait_for driver_ready
    PID=$(cat "$PIDFILE" 2>/dev/null)
    [ -n "$PID" ] && [ -e "$DEV" ]
}

# The DDK does not run fini() on SIGTERM, so the pid file is removed here.
driver_stop() {
    run sudo -n kill "$PID"
    wait_for driver_gone
    rm -f "$PIDFILE"
}

FAILS=0
STEPS=0
EEPROMS="0x50 0x51 0x52 0x53 0x54 0x55 0x56 0x57"
check() { STEPS=$((STEPS + 1)); if [ "$1" = 0 ]; then echo "PASS $2"; else echo "FAIL $2"; FAILS=$((FAILS + 1)); fi; }

# Run smbus-tool as root (/dev/i2c0 is root 0660), show it, keep OUT and RC.
tool() {
    echo "\$ smbus-tool $*"
    OUT=$(sudo -n "$BIN/smbus-tool" -d "$DEV" "$@" 2>&1)
    RC=$?
    [ -n "$OUT" ] && echo "$OUT"
    echo "[rc=$RC]"
}

# Result-file header; refuses to run when another driver owns $DEV.
run_header() {
    echo "# $1"
    echo "target: qnx-target ($(uname -s) $(uname -r) $(uname -m))"
    echo "source: $(cat .source-rev 2>/dev/null || echo unknown)"
    echo "fingerprint (cksum):"
    cksum "$BIN/smb-piix4" "$BIN/smbus-tool" | sed "s|$(pwd)/||"
    echo
    if [ -e "$DEV" ]; then
        echo "ABORT: $DEV already exists; not replacing another driver"; exit 100
    fi
}

on_bus() { case " $FOUND " in *" $1 "*) return 0 ;; *) return 1 ;; esac; }

# Every SPD EEPROM must answer; other devices (a BMC, a display) are listed,
# not counted as a failure. Sets FOUND and OTHERS.
scan_eeproms() {
    tool scan
    FOUND=$(echo "$OUT" | sed -n 's/^found [0-9]* device(s)://p')
    ok=0
    for a in $EEPROMS; do on_bus "$a" || ok=1; done
    check $ok "scan eeproms 0x50-0x57 all present"
    OTHERS=""   # no case inside $( ): the QNX ksh does not parse it
    for a in $FOUND; do case " $EEPROMS " in *" $a "*) ;; *) OTHERS="$OTHERS $a" ;; esac; done
    echo "other devices:${OTHERS:- none}"
}

# Last step of every run: stop by recorded pid, check nothing is left.
stop_and_check() {
    driver_stop
    run ls "$DEV"
    echo "\$ pidin | grep smb-piix4"
    if pidin 2>&1 | grep '[s]mb-piix4'; then ok=1; else echo "(no smb-piix4 running)"; ok=0; fi
    check $ok "driver stopped, $DEV removed"
}
