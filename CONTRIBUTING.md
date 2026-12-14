# Contributing

Issues and pull requests are welcome, especially reports from other x86 boards and QNX versions.

- Run `bash scripts/gerbang-ujian.sh` before you open a pull request. It must pass on a Linux host
  without QNX.
- `src/core/` must stay free of QNX headers; QNX-specific code goes in `src/qnx/` or `tools/`.
- Tunable values (option defaults, limits, the scan range) belong in `src/core/config.h`.
- A change to the protocol needs a test against the register simulator in `tests/sim/`.
- Never commit files from the QNX SDP (headers, `libi2c-master.a`, `libpci.so`). The gate refuses them.
- Results from a QNX target go in `results/qnx/` as functional output only: no durations, latencies or
  bus-speed measurements. QNX asks entries not to publish evaluations of QNX's own software (forum topic
  45882); any timing figures added later will be for qnx-smbus's own code.
- Record design decisions as a short file in `docs/decisions/`.

By contributing you agree that your contribution is licensed under the Apache License 2.0.
