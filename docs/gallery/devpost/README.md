# Image gallery for the submission form

8 images at 1500 x 1000 (3:2), in upload order. The first one is also the thumbnail. Every terminal line in them is a line of a recorded run in `results/qnx/`; `python3 scripts/gallery.py` renders them from `gallery.json`.

## 1. qnx-smbus: an SMBus driver for QNX 8.0

![qnx-smbus: an SMBus driver for QNX 8.0](1-scan.png)

smbus-tool scan on QNX 8.0 through my smb-piix4 driver: 8 EEPROMs answer at 0x50 to 0x57 on the PIIX4 SMBus.

Source: `results/qnx/s3-e2e.txt`

## 2. How it is layered

![How it is layered](2-layers.png)

A portable protocol core, one QNX glue file on the I2C Driver Development Kit, and any client of /dev/i2c0.

Source: `docs/media/layers.svg`

## 3. First light on a stock QNX 8.0 image

![First light on a stock QNX 8.0 image](3-first-light.png)

PCI 8086:7113 is there but /dev/i2c0 is not. I start smb-piix4, the node appears and DDK devctl calls work.

Source: `results/qnx/s2-first-light.txt`

## 4. Written, read back, kept across a restart

![Written, read back, kept across a restart](4-write-persist.png)

I write a string and an 8-byte file to two EEPROMs, read them back, restart the driver: the bytes are still there.

Source: `results/qnx/s3-e2e.txt`

## 5. Errors are reported, not hidden

![Errors are reported, not hidden](5-errors.png)

No device at 0x30 gives a NACK error, and the reserved address 0x7f is refused before it reaches the bus.

Source: `results/qnx/s3-e2e.txt`

## 6. The driver runs without root

![The driver runs without root](6-non-root.png)

The driver starts as root, then runs as uid 1000. Only io, pathspace and public_channel stay; setuid(0) is refused.

Source: `results/qnx/s4-robust.txt`

## 7. Two clients at once

![Two clients at once](7-two-clients.png)

Two clients loop on two EEPROMs at the same time: 200 reads each, 0 mismatches. Killing one leaves the driver serving.

Source: `results/qnx/s4-robust.txt`

## 8. Kill the driver, start it again

![Kill the driver, start it again](8-driver-kill.png)

I SIGKILL the driver while a client loops: the client ends with an error, no hang. Restarted, it serves the same data.

Source: `results/qnx/s4-robust.txt`
