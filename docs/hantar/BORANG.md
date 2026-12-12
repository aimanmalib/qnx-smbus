# Submission form: steps 1 and 2, field by field

This sheet follows the QNX Global Hackathon form on Devpost, steps 1 and 2. Long texts live in
[`HANTAR.md`](HANTAR.md), so each text has one source; this sheet says which file or section goes in which field.
`tests/test_borang.py` checks the gallery table against `docs/gallery/devpost/gallery.json`.

## Step 1: Project overview

| # | Field | Limit or choices | Answer |
|---|---|---|---|
| 1.1 | Project name (required) | 60 characters | `HANTAR.md`, "Project name" |
| 1.2 | Elevator pitch (required) | 200 characters | `HANTAR.md`, "Tagline" |
| 1.3 | Thumbnail | image file | `docs/gallery/devpost/1-scan.png` |

## Step 2: Project details

| # | Field | Limit or choices | Answer |
|---|---|---|---|
| 2.1 | About the project (required) | Markdown | `HANTAR.md`, the text between the two comment markers in "About the project" |
| 2.2 | Built with (required) | 25 tags | `HANTAR.md`, "Built with" |
| 2.3 | "Try it out" links | URLs | `HANTAR.md`, "Links" |
| 2.4 | Image gallery | JPG, PNG or GIF, 5 MB, 3:2, 15 images | The 8 PNG files in `docs/gallery/devpost/` (1500 x 1000), in the order below, captions below |

Gallery captions. Upload the images in this order and paste each caption as it is. Captions over 119 characters do
not fit on the form. The images and captions come from `docs/gallery/devpost/gallery.json` (`scripts/gallery.py`);
each image shows lines from the recorded runs in `results/qnx/` or the layer diagram in `docs/media/`.

| Image | Caption |
|---|---|
| 1-scan.png | smbus-tool scan on QNX 8.0 through my smb-piix4 driver: 8 EEPROMs answer at 0x50 to 0x57 on the PIIX4 SMBus. |
| 2-layers.png | A portable protocol core, one QNX glue file on the I2C Driver Development Kit, and any client of /dev/i2c0. |
| 3-first-light.png | PCI 8086:7113 is there but /dev/i2c0 is not. I start smb-piix4, the node appears and DDK devctl calls work. |
| 4-write-persist.png | I write a string and an 8-byte file to two EEPROMs, read them back, restart the driver: the bytes are still there. |
| 5-errors.png | No device at 0x30 gives a NACK error, and the reserved address 0x7f is refused before it reaches the bus. |
| 6-non-root.png | The driver starts as root, then runs as uid 1000. Only io, pathspace and public_channel stay; setuid(0) is refused. |
| 7-two-clients.png | Two clients loop on two EEPROMs at the same time: 200 reads each, 0 mismatches. Killing one leaves the driver serving. |
| 8-driver-kill.png | I SIGKILL the driver while a client loops: the client ends with an error, no hang. Restarted, it serves the same data. |
