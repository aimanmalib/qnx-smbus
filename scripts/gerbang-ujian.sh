#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Pre-commit gate: shell syntax, host build with warnings as errors, unit tests.
set -euo pipefail
cd "$(dirname "$0")/.."

for f in scripts/*.sh; do
  bash -n "$f"
done
make test-lib
python3 -m unittest discover -s tests -t . -v
