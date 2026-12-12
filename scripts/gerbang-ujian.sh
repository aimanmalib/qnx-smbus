#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Pre-commit gate: shell syntax, host build with warnings as errors, unit tests.
set -euo pipefail
cd "$(dirname "$0")/.."

for f in scripts/*.sh video/*.sh; do
  bash -n "$f"
done
# QNX SDP files (headers, libraries) are proprietary: never tracked.
if git rev-parse --is-inside-work-tree >/dev/null 2>&1; then
  leaked=$(git ls-files | grep -E '(^|/)(sdk/|hw/i2c\.h$|pci/[^/]+\.h$)|\.(a|so)$' || true)
  if [ -n "$leaked" ]; then
    echo "gerbang: QNX SDP files must not be committed:" >&2
    echo "$leaked" >&2
    exit 1
  fi
fi
make test-lib
python3 -m unittest discover -s tests -t . -v
