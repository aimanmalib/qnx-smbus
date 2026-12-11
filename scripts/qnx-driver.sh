#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Shared helpers for the on-target scripts (sourced, not run): start
# smb-piix4 and record its pid, stop it by that pid only.
# Expects: PORT, UNIT, BIN; sets DEV, PIDFILE, LOG, PID.
DEV=/dev/i2c${UNIT:-0}
PIDFILE=$(pwd)/smb-piix4.pid
LOG=$(pwd)/smb-piix4.log
START_WAIT=${START_WAIT:-20}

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
