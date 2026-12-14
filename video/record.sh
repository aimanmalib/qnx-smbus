#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Records the demo video's terminal take against a real QNX 8.0 target where the tools are already
# built (scripts/build-qnx.sh) in DEMO_DIR. Writes OUT/term.cast and OUT/marks.txt (default video/work),
# then OUT/host.cast: the host clip (lines after "@host" in steps.txt), run here against the register model.
# Afterwards the EEPROM bytes are set back to zero and the driver is stopped by its recorded pid.
#   video/record.sh SSH_CONFIG [OUT]      (env: TARGET, DEMO_DIR, COLS, ROWS)
set -eu
cfg=${1:?usage: video/record.sh SSH_CONFIG [OUT]}
here=$(cd "$(dirname "$0")" && pwd)
out=${2:-$here/work}
mkdir -p "$out"
command -v asciinema >/dev/null || { echo "record.sh: asciinema not found" >&2; exit 2; }
export SSH_CONFIG=$cfg MARKS=$out/marks.txt
rm -f "$MARKS"
PS1='$ ' asciinema rec --overwrite -q --cols "${COLS:-100}" --rows "${ROWS:-28}" \
  -c "bash $here/play.sh $here/steps.txt" "$out/term.cast"
dir=${DEMO_DIR:-qnx-smbus/src}
zeros=$(printf ' 0x00%.0s' $(seq 14))
ssh -n -F "$cfg" "${TARGET:-qnx-target}" "cd $dir && PATH=\$PWD/build/qnx:/usr/bin:/bin:/proc/boot:/system/bin && export PATH &&
  smbus-tool write 0x50 0x00$zeros; sudo -n kill \$(cat smb.pid); sleep 1; ls /dev/i2c0 2>&1; rm -f smb.pid loop.log"
PART=host asciinema rec --overwrite -q --cols "${COLS:-100}" --rows "${ROWS:-28}" \
  -c "bash $here/play.sh $here/steps.txt" "$out/host.cast"
echo "record.sh: $out/term.cast $out/host.cast"
