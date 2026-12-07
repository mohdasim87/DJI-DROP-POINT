# DropPoint step-by-step setup guide

**Status: current.**

This guide takes each DropPoint build from opening the boxes to the first
drop as one numbered procedure. Pick your guide, then work top to bottom —
every step stands alone and nothing refers you into another build's steps.
The Setup Manual has the same material organised as a reference, with the
background tables.

## Pick your guide

| Guide | Aircraft | Computer | Software package |
|---|---|---|---|
| Guide A | Matrice 4T | Raspberry Pi Zero 2 W | `droppoint-m4t_<version>_arm64.deb` |
| Guide B | Matrice 400 | Raspberry Pi (5, 4 or Zero 2 W, or another 64-bit ARM Linux board) | `droppoint-m400_<version>_arm64.deb` |
| Guide C | Matrice 400 | DJI Manifold 3 (optional) | the `.dpk` you make from the same Matrice 400 package |

- Nothing is installed on the remote controller — DJI Pilot 2 shows
  DropPoint's controls once the payload is bound.
- DropPoint has packages for the Matrice 4T and Matrice 400 only.
- Work through one guide top to bottom, and do not skip the bench test
  before the first flight.

{{diagram:manual-overview|How the parts connect. Nothing plugs into the remote controller.}}

## Before you start

Every guide needs a DJI developer application and a few tools.

### Step 0.1 — Create the DJI developer application

1. Sign in at `developer.dji.com`, open the user centre and create an
   application. Choose type **Payload SDK** for Guides A and B, and
   **Payload SDK – Manifold 3** for Guide C.
2. Wait for DJI to approve it, then note the five values DJI shows: app
   name, app ID, app key, app licence and your developer account email.
3. Keep them private. They go into one file, `credentials.yaml`, on the
   companion computer and nowhere else, in this shape:

```
app_name: "..."
app_id: "..."
app_key: "..."
app_license: "..."
developer_account: "you@example.com"
baud_rate: "921600"
```

### Step 0.2 — Have these tools ready

- A Windows PC with DJI Assistant 2 (Enterprise Series) — one-time binding
- A kitchen scale, 1 g resolution — you must weigh the finished build
- A multimeter — you measure power outputs before connecting them

## Guide A — Matrice 4T

The complete Matrice 4T build on a Raspberry Pi Zero 2 W, from the boxes
to the first drop.

#### Part 1 — Hardware

Steps A1 to A5 — assemble the aircraft.

### Step A1 — Check you have every part

Buy the drop kit from chapter 5 of the How-To guide ("Compatible drop
kits"), then tick each line when you have it:

| Item | Qty | Notes | Have it |
|---|---|---|---|
| DJI E-Port Development Kit | 1 | Adapter board (about 27 g) and E-Port coaxial cable. Gives a 3.3 V UART, USB and 5 V / 12 V power | |
| DJI SDK Certified Chip | 1 | Required on the Matrice 4T. DFN8 2 × 3 mm part: also buy a DFN8 2×3 socket adapter, or have it soldered to a small breakout board | |
| Raspberry Pi Zero 2 W | 1 | About 11 g. Any ARM64 Linux computer with a UART, I2C and one free GPIO will do | |
| USB cable, board's USB port to the Pi's micro-USB data port | 1 | Carries the sight picture to Pilot 2 (and can power the Pi — Step A3). Counts toward the 200 g | |
| microSD card, 16 GB or larger | 1 | For the computer's operating system | |
| Jumper wires, 2.54 mm | about 10 | Keep them short; secure with tape or heat-shrink | |
| Drop kit | 1 | JZ AD2 (43 g), CZI FT4-P (50 g) or CZI TH2 (70 g) | |
| Kitchen scale, 1 g resolution | 1 | You must weigh the finished build | |
| Windows PC with DJI Assistant 2 (Enterprise Series) | 1 | One-time binding | |

### Step A2 — Prepare the Raspberry Pi

1. Flash **Raspberry Pi OS Lite (64-bit)** to the microSD card with
   Raspberry Pi Imager. In the imager's settings set a user name and
   password, your Wi-Fi, and enable SSH.
2. Boot the Pi, log in over SSH, open `/boot/firmware/config.txt` and add
   the three lines shown below.
3. Run `sudo raspi-config`, choose *Interface Options → Serial Port*,
   answer **No** to a login shell over serial and **Yes** to the serial
   hardware.
4. Reboot, then check the two devices exist.

The lines to add:

```
enable_uart=1
dtoverlay=disable-bt
dtparam=i2c_arm=on
dtoverlay=dwc2,dr_mode=peripheral
```

`disable-bt` frees the Pi's full UART for the aircraft link; the default
mini-UART is not reliable at 921600 baud. The I2C line is for the
certified chip you wire in Step A4. `dwc2,dr_mode=peripheral` turns the
Pi's micro-USB port marked USB into a USB device — the USB cable you plug
in Step A3 carries the sight picture over it.

**You should see:** `/dev/serial0` and `/dev/i2c-1` exist after the
reboot.

### Step A3 — Wire the E-Port Development Kit to the Pi

Do all wiring with the aircraft **powered off**.

{{diagram:manual-m4t-wiring|Guide A wiring. TX and RX cross over; all grounds are common.}}

Set the kit's USB mode switch to **Host** and the E-Port dip switch to
**ON**, then wire the kit to the Pi header:

| From | To Raspberry Pi | Pi header pin |
|---|---|---|
| E-Port kit UART **TX** | GPIO15 (RXD) | 10 |
| E-Port kit UART **RX** | GPIO14 (TXD) | 8 |
| E-Port kit **GND** | GND | 6 |
| E-Port kit **5 V** output | 5 V | 2 |

Check the kit's 5 V output with a multimeter before connecting the Pi.
The E-Port coaxial USB-C cable is not keyed: if the kit does not power
up, one end is reversed — flip the other end to match.

Then add the USB cable for the sight picture — from the kit's USB port to
the Pi's micro-USB port marked **USB** (not PWR). The cable also carries
5 V: try powering the Pi from the cable alone — boot it with the 5 V
jumper left off and confirm it starts. If the Pi does not boot reliably
from the cable, put the 5 V jumper back and fit a **USB power blocker**
(passes data, blocks the 5 V line) in the USB cable so the two supplies
are not joined. Confirm on the bench that the link still comes up.

**You should see:** 5 V on the kit's 5 V output, and after the install
step `ls /dev/usb-ffs/bulk1` lists `ep0 ep1 ep2`.

### Step A4 — Wire the SDK Certified Chip

The Matrice 4T will not accept a third-party payload without this chip.
DropPoint talks to it over I2C at address 0x2A and resets it at start-up.
You check it answers in Step A9, after the software is installed.

| Certified chip pin | To Raspberry Pi | Pi header pin |
|---|---|---|
| VCC | 3.3 V | 1 |
| GND | GND | 9 |
| I2C_SDA | GPIO2 (SDA) | 3 |
| I2C_SCL | GPIO3 (SCL) | 5 |
| NRST | GPIO4 | 7 |

{{diagram:manual-pi-header|The nine Raspberry Pi header pins this build uses.}}

### Step A5 — Mount and weigh

1. Fix the E-Port board and the Pi to the aircraft so that nothing can
   reach the propellers, block a vision sensor or cover the GNSS antenna.
2. Fit the drop kit as its maker instructs.
3. Weigh everything you added except the payload: computer, E-Port board,
   wiring, chip, mounts and drop kit. Write the figure down for Step A8.
4. The aircraft's limit is **200 g including the payload**.

#### Part 2 — Software

Steps A6 to A10 — install DropPoint and check it on the bench.

### Step A6 — Install the software

Copy the package to the Pi (for example with `scp`), then install:

```
sudo dpkg -i droppoint-m4t_<version>_arm64.deb
```

{{shot:s6-m4t-install|Real capture: the same install on an ARM64 Linux machine.}}

**You should see:** the package installs and prints the checks shown in
the capture.

### Step A7 — Fill in the credentials file

Put your five DJI values from Step 0.1 into the credentials file:

```
sudo nano /etc/droppoint/credentials.yaml
```

### Step A8 — Aircraft settings

Edit the aircraft settings:

```
sudo nano /opt/droppoint/config/aircraft.yaml
```

| Setting | Set it to |
|---|---|
| `uart_device` | `/dev/serial0` |
| `psdk_link_mode` | `uart_and_usb_bulk` (already set in this profile) |
| `sight.enabled` | `true` (already set in this profile) |
| `onboard_equipment_kg` | The weight from Step A5, in kilograms |
| `release.kit` | Your kit: `jz_ad2`, `czi_ft4p` or `czi_th2` |
| `auth_chip.enabled` | `true` (already set in this profile) |

### Step A9 — Check the certified chip answers

```
sudo -u droppoint /opt/droppoint/bin/droppoint --check-auth-chip --config /opt/droppoint/config
```

**You should see:** it reports the chip found at `0x2A`. If not, recheck
the five wires and the chip's orientation in its socket.

### Step A10 — Self-test without the aircraft

```
sudo -u droppoint /opt/droppoint/bin/droppoint --selftest --no-link --config /opt/droppoint/config
```

**You should see:** every line is `[OK]`, `[INFO]` or `[WARN]` — a
`[FAIL]` line says what to fix. Always run the self-test as the
`droppoint` user, as shown.

#### Part 3 — Connect to the aircraft

Steps A11 to A15 — bind, set up the drop kit, load terrain data and sort
the license.

### Step A11 — Power up and bind

1. With everything connected, power on the aircraft and the remote
   controller. The Matrice 4T E-Port does not support hot-plugging:
   connect first, power second.
2. Connect the aircraft to the PC and open DJI Assistant 2. Sign in with
   the developer account, open the **Payload SDK** page and press
   **Bind**.

**You should see:** the bind succeeds. Until it is bound, DropPoint's log
says the SDK accessory is not bound.

### Step A12 — Full self-test

```
sudo systemctl stop droppoint
sudo -u droppoint /opt/droppoint/bin/droppoint --selftest --config /opt/droppoint/config
sudo systemctl start droppoint
```

**You should see:** each telemetry topic listed as acquired. Record the
result.

### Step A13 — Set up the drop kit

1. `release.kit` was set in Step A8 — `droppoint --list-kits` prints the
   names if you need them.
2. Leave `release.backend` as `external_operator`: DropPoint guides and
   counts down, and the operator triggers the kit.
3. **CZI TH2 only:** in Pilot 2 set the bottom auxiliary light to
   **Off**, not Auto. The TH2 releases when that light comes on.

{{shot:s10-list-kits|Real capture: the kit list printed by the software.}}

### Step A14 — Terrain data

This build has no laser rangefinder — target height comes from terrain
tiles.

1. Get SRTM 1-arc-second `.hgt` tiles for your operating area. Each file
   is named after its south-west corner, for example `N33E073.hgt`.
2. Copy them to `/opt/droppoint/data/dem/`.
3. Always start DropPoint **before take-off**. On the ground it records
   the take-off height and ties the tiles to it.

With no tile for the area DropPoint assumes flat ground at take-off
height and says so on screen.

### Step A15 — License

DropPoint runs a **30-day trial** from the first time it starts —
everything works during the trial. To keep it running:

1. **Read your device code.** Either run `droppoint --device-id`, or just
   look at the status window — for the first minute after every start it
   shows `ID: DJI-XXXXX-XXXXX-XXXXX`.
2. **Send the code to the vendor.** You get back a short text file
   (`*.lic`) containing one `DPL1-...` line.
3. **Install it** with `sudo droppoint --license-install yourfile.lic`,
   then check with `droppoint --license-status`.

**You should see:** `status: licensed`.

#### Part 4 — Test and fly

Steps A16 to A19 — prove it on the bench, calibrate, then fly.

### Step A16 — Open the DropPoint sight view

DropPoint also appears in Pilot 2 as a **camera view**: the DropPoint
sight — a top-down picture with the predicted landing point. Switch to it
the same way Pilot 2 switches between the aircraft's cameras. Chapter 11
of the Setup Manual explains every element.

**You should see:** the map with the aircraft symbol and `-- NO TARGET`
on the banner. The IMPACT marker is **yellow while it is off the target
and green when it is on it** — you fly until it is green, then drop. If
the view does not appear, the USB cable from Step A3 is not up — check
`ls /dev/usb-ffs/bulk1` and `systemctl status droppoint-usb-gadget`.

### Step A17 — Bench test — before any flight

Do this indoors or on the ground with **propellers removed** and **no
payload on the hooks**.

1. Power on. DropPoint's status window appears in Pilot 2 and reads
   `-- NO TARGET`; the sight view shows the same.
2. Press each control once and confirm the status window reacts.
3. Check the attitude signs in the log: tilt the nose down and pitch
   should go negative; roll right and roll should go positive; point the
   camera straight down and gimbal pitch should read about −90°.
4. Press ABORT in every state and confirm it disarms.
5. Trigger the drop kit and confirm exactly one hook opens.
6. Power-cycle and confirm DropPoint starts by itself.

Stop and resolve anything that does not behave as described.

### Step A18 — First flights and calibration

1. **Wind estimate.** Hover in a wind you have measured with a hand
   anemometer. Adjust `cda_airframe` in `aircraft.yaml` until DropPoint's
   wind matches, then set `airframe_calibrated: true`.
2. **Payload.** For each payload profile make five drops in calm air
   over an empty, marked area, measure where each lands, and run
   `droppoint_calibrate`. Update `payloads.yaml` with the result.
3. Keep people clear of the drop area at all times. Follow your aviation
   authority's rules for dropping objects from an aircraft.

### Step A19 — Fly a drop

1. Start DropPoint before take-off and wait for its window in Pilot 2.
2. Climb to the release height and **hover for at least 5 seconds**.
3. Put the crosshair on the landing spot. SET TARGET, check the range
   and bearing shown, CONFIRM.
4. Switch to the DropPoint sight view and ARM. Fly so the IMPACT marker
   sits on the target — or follow the steering line, for example
   `>> MOVE 4.0m BRG 265` — until the marker turns green and the window
   reads `>> DROP OK`.
5. Trigger the drop kit, then press RELEASE to log the drop. On a kit
   DropPoint triggers itself, a press while the marker sits more than
   about 25 m off the target is refused instead — `RELEASE REFUSED -
   MOVE CLOSER TO TARGET`; fly closer and press again.

{{shot:s9-floating-window|Text exactly as DropPoint sends it; shown here outside DJI Pilot 2.}}

## Guide B — Matrice 400 with a Raspberry Pi

The complete Matrice 400 build on a Raspberry Pi — the shipped default —
from the boxes to the first drop.

#### Part 1 — Hardware

Steps B1 to B5 — assemble the aircraft.

### Step B1 — Check you have every part

Buy the drop kit from chapter 5 of the How-To guide ("Compatible drop
kits"), then tick each line when you have it:

| Item | Qty | Notes | Have it |
|---|---|---|---|
| Zenmuse H30 or H30T | 1 | Camera and gimbal | |
| DJI E-Port V2 Development Kit with E-Port V2 coaxial cable | 1 | The certified chip is built into DJI's coaxial cable. The board gives USB and 5 V / 12 V power on XT30 connectors | |
| USB data cable, board's USB port to the Pi's device port | 1 | The standard link (commands and the sight picture): Pi Zero 2 W micro-USB port marked USB, Pi 4/5 USB-C. On a Pi Zero 2 W or Pi 4 it also powers the computer | |
| USB power blocker (data pass-through, no 5 V) | 1, Raspberry Pi 5 only | The Pi 5 wants 3 A — power it from the 5 V XT30 and block the cable's 5 V (Step B4) | |
| USB-to-TTL serial module (FT232 or CP2102, 3.3 V) + jumper wires + XT30 pigtail | 1, text-only alternative only | Only for the text-only link without the marker picture (Step B4) | |
| Raspberry Pi 5, 4 or Zero 2 W, or another 64-bit ARM Linux board | 1 | glibc 2.31 or newer | |
| microSD card | 1 | For the computer's operating system | |
| Drop kit | 1 | CZI TH4 V3, JZ PTS4, JZ UT4A, JZ PL10, DroMight Talon or Cybowindow 4-hook | |
| Gimbal connector the drop kit hangs from | 1 | single downward 1.4 kg, dual downward 0.95 kg per mount, third gimbal connector 3 kg quick-release / 6 kg screw-locked — kit plus everything on its hooks; for drop loads above about 0.6 kg with the TH4 that means the third gimbal connector | |
| Kitchen scale, 1 g resolution | 1 | You must weigh the finished build | |
| Windows PC with DJI Assistant 2 (Enterprise Series) | 1 | One-time binding | |

### Step B2 — Prepare the Raspberry Pi

The standard link to the aircraft is one USB cable — the Pi only needs
its USB device mode turned on.

1. Flash **Raspberry Pi OS Lite (64-bit)** to the microSD card with
   Raspberry Pi Imager. In the imager's settings set a user name and
   password, your Wi-Fi, and enable SSH.
2. Boot the Pi, log in over SSH, open `/boot/firmware/config.txt` and add
   `dtoverlay=dwc2,dr_mode=peripheral` under `[all]`, then reboot. This
   turns the Pi's USB device port (Pi Zero 2 W: the micro-USB port marked
   USB, not PWR; Pi 4 / Pi 5: the USB-C port) into the link to the
   aircraft.

No UART or I2C setup is needed for this build — the certified chip is
inside DJI's E-Port V2 coaxial cable. (The UART lines only matter for
the text-only alternatives in Step B4.)

**You should see:** after the install step, `ls /dev/usb-ffs/bulk1`
lists `ep0 ep1 ep2`.

### Step B3 — Fit the aircraft hardware

DJI's load limits per gimbal connector — the limit covers the kit plus
everything on its hooks at once:

| Connector | Load limit |
|---|---|
| Single downward gimbal connector | 1.4 kg |
| Dual downward gimbal connector, per mount | 0.95 kg |
| Third gimbal connector, quick-release | 3 kg |
| Third gimbal connector, screw-locked | 6 kg |

1. Fit the Zenmuse H30T on the downward gimbal connector, as its maker
   instructs.
2. Fit the drop kit on a gimbal connector within the load table above.
   For drop loads above about 0.6 kg with the CZI TH4 that means the
   third gimbal connector.
3. Plug the E-Port V2 coaxial cable from a free aircraft E-Port V2 port —
   DJI's guide uses **E1** — to the development board. Set the board
   switches **ENABLE → ON** and **SWITCH → EXPAND** (EXPAND routes the
   aircraft USB to the board's external Type-A port).

### Step B4 — Connect the computer

The standard link is one USB cable: it carries the commands to the
aircraft and the sight picture back to Pilot 2.

{{diagram:manual-m400-direct-usb|Guide B, standard link. One USB cable carries commands and the sight video.}}

1. Cable the board's USB port to the Pi's USB device port (Pi Zero 2 W
   micro-USB port marked **USB**, not PWR; Pi 4 / Pi 5 USB-C), with the
   dwc2 line from Step B2 in place.
2. The `droppoint` package brings the link service up by itself — it runs
   `droppoint-usb-gadget` in `MODE=bulk` from
   `/etc/droppoint/usb-gadget.conf`. Check it:

```
ls /dev/usb-ffs/bulk1
systemctl status droppoint-usb-gadget
```

**You should see:** `ep0 ep1 ep2` listed by `ls`, and the service
running. On a Pi Zero 2 W and Pi 4 the same cable powers the computer —
do not also feed 5 V from the XT30. A **Raspberry Pi 5** wants a 5 V
supply of at least 3 A: power it from the board's 5 V XT30 through the
header (pins 2 and 6) and put a **USB power blocker** (passes data,
blocks the 5 V line) in the USB cable so the two supplies are not joined.
Confirm on the bench that the link still comes up.

> **Text-only alternative (no marker picture).** If you only want the
> text window and controls, either wire a USB-to-TTL serial module to the
> Pi's header, or run the same USB cable in serial mode — chapter 6.3 of
> the Setup Manual has the wiring and the settings (`sight.enabled:
> false`, `psdk_link_mode: only_uart`, `MODE=off` for the adapter or
> `MODE=vcom` for the cable).

### Step B5 — Secure and weigh

1. Fix the development board and the computer so nothing can reach the
   propellers, block a vision sensor or cover the GNSS antenna.
2. Weigh everything you added except the payload and note the figure for
   Step B8.

#### Part 2 — Software

Steps B6 to B9 — install DropPoint and check it on the bench.

### Step B6 — Install the software

Copy the package to the Pi (for example with `scp`), then install:

```
sudo dpkg -i droppoint-m400_<version>_arm64.deb
```

{{shot:s6-m400-install|Real capture: the same install on an ARM64 Linux machine.}}

**You should see:** the package installs and prints the checks shown in
the capture.

### Step B7 — Fill in the credentials file

Put your five DJI values from Step 0.1 into the credentials file:

```
sudo nano /etc/droppoint/credentials.yaml
```

### Step B8 — Aircraft settings

Edit the aircraft settings:

```
sudo nano /opt/droppoint/config/aircraft.yaml
```

It is already set up for the standard USB link and the sight — you
normally only touch the weight and the kit:

| Setting | Set it to |
|---|---|
| `onboard_equipment_kg` | The weight from Step B5, in kilograms |
| `release.kit` | Your kit (shipped default `czi_th4`) |
| `release.mount_limit_kg` | The connector's limit from the table in Step B3 (shipped default `3.0`) |
| `psdk_link_mode` | `only_usb_bulk` (already set in this profile) |
| `sight.enabled` | `true` (already set in this profile) |
| `uart_device`, `uart_usb_vid`, `uart_usb_pid` | Text-only alternatives only — see Step B4 |

### Step B9 — Self-test without the aircraft

```
sudo -u droppoint /opt/droppoint/bin/droppoint --selftest --no-link --config /opt/droppoint/config
```

{{shot:s5b-selftest-m400|Real capture: the self-test report for this build on an ARM64 Linux machine.}}

**You should see:** a line reading *companion computer: generic Linux,
aircraft link only_usb_bulk (USB id 2ca3:f001)*, a *sight video: on*
line, a *kit mount limit* line, and every check `[OK]`, `[INFO]` or
`[WARN]`. A warning line about `/dev/usb-ffs/bulk1/ep1` means the link
service is not running — check the dwc2 line from Step B2 and
`systemctl status droppoint-usb-gadget`.

#### Part 3 — Connect to the aircraft

Steps B10 to B14 — bind, set up the drop kit, load terrain data and sort
the license.

### Step B10 — Power up and bind

1. With everything connected, power on the aircraft and the remote
   controller.
2. Connect the aircraft to the PC and open DJI Assistant 2. Sign in with
   the developer account, open the **Payload SDK** page and press
   **Bind**.

**You should see:** the bind succeeds. Until it is bound, DropPoint's log
says the SDK accessory is not bound.

### Step B11 — Full self-test

```
sudo systemctl stop droppoint
sudo -u droppoint /opt/droppoint/bin/droppoint --selftest --config /opt/droppoint/config
sudo systemctl start droppoint
```

**You should see:** each telemetry topic listed as acquired. Record the
result.

### Step B12 — Set up the drop kit

1. `release.kit` was set in Step B8 — `droppoint --list-kits` prints the
   names if you need them.
2. Leave `release.backend` as `external_operator` to begin with:
   DropPoint guides and counts down, and the operator triggers the kit.
3. **Optional:** to let DropPoint trigger the kit itself, find the kit's
   drop button with:

```
droppoint --probe-widgets <port number>
```

   then set `release.backend: psdk_widget` and fill in `release.widget`
   with the port and button number it printed. Bench test with empty
   hooks.

{{shot:s10-list-kits|Real capture: the kit list printed by the software.}}

### Step B13 — Terrain data

This build has no laser rangefinder — target height comes from terrain
tiles.

1. Get SRTM 1-arc-second `.hgt` tiles for your operating area. Each file
   is named after its south-west corner, for example `N33E073.hgt`.
2. Copy them to `/opt/droppoint/data/dem/`.
3. Always start DropPoint **before take-off**. On the ground it records
   the take-off height and ties the tiles to it.

With no tile for the area DropPoint assumes flat ground at take-off
height and says so on screen.

### Step B14 — License

DropPoint runs a **30-day trial** from the first time it starts —
everything works during the trial. To keep it running:

1. **Read your device code.** Either run `droppoint --device-id`, or just
   look at the status window — for the first minute after every start it
   shows `ID: DJI-XXXXX-XXXXX-XXXXX`.
2. **Send the code to the vendor.** You get back a short text file
   (`*.lic`) containing one `DPL1-...` line.
3. **Install it** with `sudo droppoint --license-install yourfile.lic`,
   then check with `droppoint --license-status`.

**You should see:** `status: licensed`.

#### Part 4 — Test and fly

Steps B15 to B18 — prove it on the bench, calibrate, then fly.

### Step B15 — Open the DropPoint sight view

DropPoint also appears in Pilot 2 as a **camera view**: the DropPoint
sight — a top-down picture with the predicted landing point. Switch to it
the same way Pilot 2 switches between the aircraft's cameras. Chapter 11
of the Setup Manual explains every element.

**You should see:** the map with the aircraft symbol and `-- NO TARGET`
on the banner. The IMPACT marker is **yellow while it is off the target
and green when it is on it** — you fly until it is green, then drop. If
the view does not appear, the USB cable from Step B4 is not up — check
`ls /dev/usb-ffs/bulk1` and `systemctl status droppoint-usb-gadget`.

### Step B16 — Bench test — before any flight

Do this indoors or on the ground with **propellers removed** and **no
payload on the hooks**.

1. Power on. DropPoint's status window appears in Pilot 2 and reads
   `-- NO TARGET`; the sight view shows the same.
2. Press each control once and confirm the status window reacts.
3. Check the attitude signs in the log: tilt the nose down and pitch
   should go negative; roll right and roll should go positive; point the
   camera straight down and gimbal pitch should read about −90°.
4. Press ABORT in every state and confirm it disarms.
5. Trigger the drop kit and confirm exactly one hook opens.
6. Power-cycle and confirm DropPoint starts by itself.

Stop and resolve anything that does not behave as described.

### Step B17 — First flights and calibration

1. **Wind estimate.** Hover in a wind you have measured with a hand
   anemometer. Adjust `cda_airframe` in `aircraft.yaml` until DropPoint's
   wind matches, then set `airframe_calibrated: true`.
2. **Payload.** For each payload profile make five drops in calm air
   over an empty, marked area, measure where each lands, and run
   `droppoint_calibrate`. Update `payloads.yaml` with the result.
3. Keep people clear of the drop area at all times. Follow your aviation
   authority's rules for dropping objects from an aircraft.

### Step B18 — Fly a drop

1. Start DropPoint before take-off and wait for its window in Pilot 2.
2. Climb to the release height and **hover for at least 5 seconds**.
3. Put the crosshair on the landing spot. SET TARGET, check the range
   and bearing shown, CONFIRM.
4. Switch to the DropPoint sight view and ARM. Fly so the IMPACT marker
   sits on the target — or follow the steering line, for example
   `>> MOVE 4.0m BRG 265` — until the marker turns green and the window
   reads `>> DROP OK`.
5. Trigger the drop kit, then press RELEASE to log the drop. On a kit
   DropPoint triggers itself, a press while the marker sits more than
   about 25 m off the target is refused instead — `RELEASE REFUSED -
   MOVE CLOSER TO TARGET`; fly closer and press again.

## Guide C — Matrice 400 with a DJI Manifold 3

The optional Matrice 400 build on a DJI Manifold 3 — it adds
laser-ranged target height and countdown sound and vibration on the
controller.

### Step C1 — Check you have every part

| Item | Qty | Notes | Have it |
|---|---|---|---|
| Zenmuse H30 or H30T | 1 | Camera, gimbal and laser rangefinder | |
| DJI Manifold 3 | 1 | 120 g. Mounts on the aircraft and plugs into E-Port V2 port E1, E2 or E3 (DJI recommends E3) | |
| Drop kit | 1 | As for Guide B | |
| Gimbal connector the drop kit hangs from | 1 | Same load table as Guide B — kit plus everything on its hooks | |
| USB-C cable | 1 | PC to the aircraft's USB-C debug port, to reach the Manifold 3 | |
| Windows PC with DJI Assistant 2 (Enterprise Series) | 1 | One-time binding | |

### Step C2 — Fit the hardware

{{diagram:manual-m400-manifold|Guide C. The Manifold 3, the camera and the drop kit each take one aircraft port.}}

DJI's load limits per gimbal connector — the limit covers the kit plus
everything on its hooks at once:

| Connector | Load limit |
|---|---|
| Single downward gimbal connector | 1.4 kg |
| Dual downward gimbal connector, per mount | 0.95 kg |
| Third gimbal connector, quick-release | 3 kg |
| Third gimbal connector, screw-locked | 6 kg |

1. Mount the Manifold 3 and plug it into E-Port V2 port **E3**. Secure
   the connector with its screws.
2. Fit the H30T on the gimbal port and the drop kit on its own port, as
   each maker instructs — within the connector load table above. Note
   which port the drop kit is on.
3. Weigh everything except the payload and note the figure for Step C5.

### Step C3 — Reach the Manifold 3 from the PC

1. Connect the PC to the aircraft's USB-C debug port and power the
   aircraft.
2. The Manifold 3 answers at `192.168.42.140` on port E3 (`.120` on E1,
   `.130` on E2). DJI's default login is user `dji`, password `dji`.

### Step C4 — Copy the package and credentials

Copy the Matrice 400 package and your credentials file to the Manifold 3:

```
scp droppoint-m400_<version>_arm64.deb credentials.yaml dji@192.168.42.140:
```

### Step C5 — Unpack, set the Manifold 3 variant and add terrain tiles

Log in with `ssh dji@192.168.42.140` and unpack the package. The shipped
profile is for the Raspberry Pi build — open the **Manifold 3 variant**
it carries:

```
dpkg-deb -x droppoint-m400_*_arm64.deb dp
nano dp/opt/droppoint/config/variants/manifold3/aircraft.yaml
```

1. Set `onboard_equipment_kg` (the weight from Step C2), `release.kit`,
   `release.mount_limit_kg` and `camera_mount_position`.
2. This build's laser rangefinder gives the target height, with terrain
   as fallback — copy your `.hgt` terrain tiles into
   `dp/opt/droppoint/data/dem/` now, before making the install file in
   the next step.

### Step C6 — Make the install file

A Manifold 3 application is a `.dpk` file that DJI Pilot 2 installs. DJI
checks the application ID inside it, so the file must contain your
credentials: you make it yourself and never share it. The tool applies
the Manifold 3 profile by itself:

```
dp/opt/droppoint/bin/droppoint-make-dpk --credentials credentials.yaml --out .
```

{{shot:s11-make-dpk|Real capture: making the install file on an ARM64 Linux machine with test credentials.}}

**You should see:** the tool reports the Manifold 3 profile and writes
`DropPoint-M400_v<version>.dpk`.

### Step C7 — Install and start

1. Copy the `DropPoint-M400_v<version>.dpk` file to the remote
   controller by USB cable or SD card.
2. In DJI Pilot 2 open the Manifold 3 page, choose **Application
   Management**, press **+** and pick the file.
3. Open the camera view. DropPoint's icon appears on the left; tap it to
   start.
4. Delete `credentials.yaml` and the `.dpk` from the Manifold 3 home
   folder and from the remote controller once it is installed.

For bench work you can instead install over SSH with
`dji_app_ctl install -i DropPoint-M400_v<version>.dpk`; DJI says to test
the final install through Pilot 2.

### Step C8 — Bind

1. Connect the aircraft to the PC and open DJI Assistant 2. Sign in with
   the developer account, open the **Payload SDK** page and press
   **Bind**.

**You should see:** the bind succeeds. Until it is bound, DropPoint's log
says the SDK accessory is not bound.

### Step C9 — License

DropPoint runs a **30-day trial** from the first time it starts —
everything works during the trial. To keep it running:

1. **Read your device code** with `droppoint --device-id` inside the app
   files over `dji_app_ctl`/SSH, or read `ID: DJI-XXXXX-XXXXX-XXXXX` from
   the status window in the first minute after start.
2. **Send the code to the vendor.** You get back a short text file
   (`*.lic`) containing one `DPL1-...` line.
3. **Install it** with `sudo droppoint --license-install yourfile.lic`
   inside the app files — `droppoint-make-dpk` never packs a license
   into the `.dpk`, so the key is always installed on the device itself.
   Check with `droppoint --license-status`.

**You should see:** `status: licensed`.

### Step C10 — Set up the drop kit

1. `release.kit` was set in Step C5 — `droppoint --list-kits` prints the
   names if you need them.
2. Leave `release.backend` as `external_operator` to begin with:
   DropPoint guides and counts down, and the operator triggers the kit.
3. **Optional:** to let DropPoint trigger the kit itself, find the kit's
   drop button with `droppoint --probe-widgets <port number>`, then set
   `release.backend: psdk_widget` and fill in `release.widget` with the
   port and button number it printed. Bench test with empty hooks.

### Step C11 — Open the DropPoint sight view

DropPoint also appears in Pilot 2 as a **camera view**: the DropPoint
sight — a top-down picture with the predicted landing point. Switch to it
the same way Pilot 2 switches between the aircraft's cameras. Chapter 11
of the Setup Manual explains every element.

**You should see:** the map with the aircraft symbol and `-- NO TARGET`
on the banner. The IMPACT marker is **yellow while it is off the target
and green when it is on it** — you fly until it is green, then drop.

### Step C12 — Bench test — before any flight

Do this indoors or on the ground with **propellers removed** and **no
payload on the hooks**.

1. Power on. DropPoint's status window appears in Pilot 2 and reads
   `-- NO TARGET`; the sight view shows the same.
2. Press each control once and confirm the status window reacts.
3. Check the attitude signs in the log: tilt the nose down and pitch
   should go negative; roll right and roll should go positive; point the
   camera straight down and gimbal pitch should read about −90°.
4. Press ABORT in every state and confirm it disarms.
5. Trigger the drop kit and confirm exactly one hook opens.
6. Power-cycle and confirm DropPoint starts by itself.

Stop and resolve anything that does not behave as described.

### Step C13 — First flights and calibration

1. **Wind estimate.** Hover in a wind you have measured with a hand
   anemometer. Adjust `cda_airframe` in `aircraft.yaml` until DropPoint's
   wind matches, then set `airframe_calibrated: true`.
2. **Payload.** For each payload profile make five drops in calm air
   over an empty, marked area, measure where each lands, and run
   `droppoint_calibrate`. Update `payloads.yaml` with the result.
3. Keep people clear of the drop area at all times. Follow your aviation
   authority's rules for dropping objects from an aircraft.

### Step C14 — Fly a drop

1. Start DropPoint before take-off and wait for its window in Pilot 2.
2. Climb to the release height and **hover for at least 5 seconds**.
3. Put the crosshair on the landing spot. SET TARGET, check the range
   and bearing shown, CONFIRM.
4. Switch to the DropPoint sight view and ARM. Fly so the IMPACT marker
   sits on the target — or follow the steering line, for example
   `>> MOVE 4.0m BRG 265` — until the marker turns green and the window
   reads `>> DROP OK`.
5. Trigger the drop kit, then press RELEASE to log the drop. On a kit
   DropPoint triggers itself, a press while the marker sits more than
   about 25 m off the target is refused instead — `RELEASE REFUSED -
   MOVE CLOSER TO TARGET`; fly closer and press again.

## Controls in DJI Pilot 2

{{shot:s8-widgets-illustration|Illustration, not a screenshot: the ten controls DropPoint registers. DJI Pilot 2 cannot be captured without an aircraft.}}

SET TARGET, CONFIRM, ARM, RELEASE and ABORT appear on the main screen;
CLEAR TARGET, MODE, PAYLOAD, TEMP and SURFACE are on the payload
settings page. DropPoint also registers a camera view — the **DropPoint
sight**, the top-down picture with the predicted landing point (the
"Open the DropPoint sight view" step in your guide; chapter 11 of the
Setup Manual).

If Pilot 2's custom button settings list DropPoint's controls for your
controller, map ARM, RELEASE and ABORT to physical buttons — a physical
button is safer than a touch target in flight. Otherwise use the
on-screen controls.

{{shot:s9-floating-window|Text exactly as DropPoint sends it; shown here outside DJI Pilot 2.}}

## Which computer

| Computer | Works with DropPoint | Notes |
|---|---|---|
| Raspberry Pi Zero 2 W | Yes | Lowest cost and lightest (about 11 g); the reference computer for the Matrice 4T build; one USB cable is the standard link on the Matrice 400 |
| Raspberry Pi 4 Model B | Yes | The board DJI's own E-Port V2 guide uses; the USB cable powers it |
| Raspberry Pi 5 | Yes | USB-C port is the link; wants a 5 V supply of at least 3 A — power it from the XT30 and block the cable's 5 V (Step B4). Header serial port is `/dev/ttyAMA0` |
| Other 64-bit ARM Linux boards (for example Orange Pi Zero 2W, Radxa Zero 3W) | Yes, with a bench check | Needs 64-bit ARM Linux with glibc 2.31 or newer and a USB device port that can run FunctionFS; confirm the link on the bench before relying on it |
| x86 mini PC | No | The packages are for 64-bit ARM only |
| DJI Manifold 3 | Yes (Matrice 400, optional) | Adds laser-ranged target height; Guide C |

Any board in the table marked Yes runs the same package.

## If something goes wrong

| What you see | Likely cause | What to do |
|---|---|---|
| No DropPoint controls in Pilot 2 | Payload not bound, or certified chip not answering | Bind in DJI Assistant 2; run `--check-auth-chip` (Guide A) |
| Log says the SDK accessory is not bound | Binding not done | The bind step in your guide |
| E-Port kit has no power | Coaxial USB-C cable reversed, or dip switch off | Flip one cable end; set the dip switch ON |
| Self-test: `required subscription topic <name> MISSING` | Link not up — the USB link service is not running, or on a UART build wrong `uart_device` or TX and RX not crossed | `systemctl status droppoint-usb-gadget`; check the wiring table and `uart_device` |
| No link on the Matrice 400 | Board SWITCH not on EXPAND, the dwc2 line missing, or the USB gadget service not running — or on the adapter alternative `uart_usb_vid`/`uart_usb_pid` do not match | Set SWITCH to EXPAND; check `ls /dev/usb-ffs/bulk1`; `systemctl status droppoint-usb-gadget` |
| Self-test warns `/dev/usb-ffs/bulk1/ep1` not present | `droppoint-usb-gadget` not running, or `dtoverlay=dwc2,dr_mode=peripheral` missing | `systemctl status droppoint-usb-gadget`; check `/boot/firmware/config.txt` |
| No DropPoint sight view in Pilot 2 | The USB link is not up | Check `ls /dev/usb-ffs/bulk1`; the text window still works while you fix it |
| The sight picture stutters | The computer is too busy | Set `sight.width`/`sight.height` to `960x540` and/or `sight.fps` to `5` |
| No link on a Raspberry Pi 5 (UART alternative) | `uart_device` still set to `/dev/serial0` — that is the Pi 5's debug connector | Set `uart_device` to `/dev/ttyAMA0`; the self-test prints a warning for exactly this |
| Service will not start: aircraft model mismatch | Wrong package or profile for this aircraft | Install the package for your aircraft |
| Refuses to start: payload exceeds max_payload_kg | Build is too heavy for that payload | Lighten the build or remove that payload profile |
| `XX HOLD - NO WIND ESTIMATE, HOVER 5 S` | Not hovered long enough | Hold a steady hover for 5 seconds |
| `XX HOLD - NO TERRAIN ELEVATION AVAILABLE` | Started in the air, or no tile and flat fallback off | Land, restart on the ground; add tiles |
| `XX HOLD - GNSS SATELLITE COUNT LOW` | Fewer than 12 satellites | Wait in the open |
| AUTO cannot be selected | The drop kit is operator-triggered | Expected; use MANUAL |
| `XX HOLD - LICENSE EXPIRED - CONTACT VENDOR` | The 30-day trial ran out | Send your device code to the vendor and install the `.lic` you get back (the license step in your guide) |
| `.dpk` will not install | App ID or version mismatch, or example credentials | Remake it with your real credentials |

## Upgrades, logs and removal

| Task | Command |
|---|---|
| Upgrade (keeps your settings and credentials) | `sudo dpkg -i droppoint-<aircraft>_<new version>_arm64.deb` |
| See the service state | `systemctl status droppoint` |
| Logs and the drop record | `/var/log/droppoint/` (`service.log`, `selftest.txt`, `drops.csv`) |
| Remove (keeps credentials and logs) | `sudo dpkg -r droppoint-<aircraft>` |

{{shot:s6-m4t-upgrade|Real capture: an upgrade keeps settings and credentials; removal keeps credentials and logs.}}
