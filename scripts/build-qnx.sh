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
SECPOL=${SECPOL_LIB:-/usr/lib/libsecpol.so.1}

for f in "$SDK/usr/include/hw/i2c.h" "$SDK/usr/include/pci/pci.h" \
         "$SDK/x86_64/lib/libi2c-master.a" "$SDK/x86_64/lib/libpci.so" "$SECPOL"; do
    [ -e "$f" ] || { echo "build-qnx: missing $f" >&2; exit 1; }
done
mkdir -p "$OUT"
CFLAGS="-std=gnu11 -O2 -Wall -Wextra -Werror -Isrc/core -Isrc/qnx -isystem $SDK/usr/include"

"$CC" $CFLAGS -o "$OUT/smb-piix4" src/core/*.c src/qnx/*.c \
    "$SDK/x86_64/lib/libi2c-master.a" "$SECPOL" -L"$SDK/x86_64/lib" -lpci
"$CC" $CFLAGS -o "$OUT/i2c-probe" tools/i2c-probe.c
"$CC" $CFLAGS -o "$OUT/smbus-tool" tools/smbus-tool.c tools/smbt_io.c src/core/smbt_fmt.c -Itools
echo "build-qnx: $OUT/smb-piix4 $OUT/i2c-probe $OUT/smbus-tool"
