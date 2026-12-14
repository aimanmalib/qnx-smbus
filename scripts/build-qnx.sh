#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Native build ON the QNX 8.0 target (QNX Software Center "quick start"
# image ships clang as cc). The QNX SDP files are not part of this
# repository: point QNX_SDK at a folder holding, from your SDP 8.0 install,
#   usr/include/hw/i2c.h  usr/include/pci/  x86_64/lib/libi2c-master.a  x86_64/lib/libpci.so
# Usage: QNX_SDK=$HOME/qnx-smbus/sdk sh scripts/build-qnx.sh [outdir]
set -eu
cd "$(dirname "$0")/.."
SDK=${QNX_SDK:-$HOME/qnx-smbus/sdk}
OUT=${1:-build/qnx}
CC=${CC:-cc}
# libsecpol is linked because the DDK's libi2c-master.a itself calls
# secpol_open, secpol_resmgr_attach, secpol_transition_type and secpol_close
# (nm output in results/qnx/s5-libsecpol.txt). The driver code in src/ does
# not call secpol, and no security policy ships with this repository.
SECPOL=${SECPOL_LIB:-/usr/lib/libsecpol.so.1}

for f in "$SDK/usr/include/hw/i2c.h" "$SDK/usr/include/pci/pci.h" \
         "$SDK/x86_64/lib/libi2c-master.a" "$SDK/x86_64/lib/libpci.so" "$SECPOL"; do
    [ -e "$f" ] || { echo "build-qnx: missing $f" >&2; exit 1; }
done
mkdir -p "$OUT"
CFLAGS="-std=gnu11 -O2 -Wall -Wextra -Werror -Isrc/core -Isrc/qnx -isystem $SDK/usr/include"

# The driver: every core file except the tool-only message module ssif.c, so
# the driver binary is built from the same sources as before smbus-tool
# learned IPMI and EDID (docs/decisions/0009).
DRIVER_CORE=$(for f in src/core/*.c; do [ "$f" = src/core/ssif.c ] || echo "$f"; done)
# shellcheck disable=SC2086
"$CC" $CFLAGS -o "$OUT/smb-piix4" $DRIVER_CORE src/qnx/*.c \
    "$SDK/x86_64/lib/libi2c-master.a" "$SECPOL" -L"$SDK/x86_64/lib" -lpci
"$CC" $CFLAGS -o "$OUT/i2c-probe" tools/i2c-probe.c
"$CC" $CFLAGS -o "$OUT/smbus-tool" tools/smbus-tool.c tools/smbt_io.c tools/smbt_ipmi.c \
    src/core/smbt_fmt.c src/core/ssif.c -Itools
echo "build-qnx: $OUT/smb-piix4 $OUT/i2c-probe $OUT/smbus-tool"
