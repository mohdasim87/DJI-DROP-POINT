# DropPoint setup manual

**Status: current.**

This manual covers installing and setting up DropPoint on the DJI Matrice 4T
and Matrice 400. Read it fully before ordering parts, and complete the bench
test in chapter 12 before the first flight.

## 1. How it fits together

DropPoint runs on a small Linux computer carried by the aircraft. Nothing is
installed on the remote controller: DJI Pilot 2 stays in control and shows
DropPoint's buttons, its status text window and its sight view — a top-down
picture with the predicted landing point — which travel over the normal
aircraft radio link.

{{diagram:manual-overview|How the parts connect. Nothing plugs into the remote controller.}}

| Part | What it does |
|---|---|
| Aircraft | Supplies position, attitude, velocity and gimbal angles, and powers the computer |
| Companion computer | Runs DropPoint: works out where the payload will land and when to release, and draws the sight picture |
| Drop kit | Holds and releases the payload |
| Remote controller with DJI Pilot 2 | Shows DropPoint's ten controls, its status window and the DropPoint sight camera view |

## 2. Choose your build

| | Build 1 — Matrice 4T | Build 2 — Matrice 400 with a Raspberry Pi | Build 3 — Matrice 400 with DJI Manifold 3 (optional) |
|---|---|---|---|
| Computer | Raspberry Pi Zero 2 W (reference) | Raspberry Pi or similar | DJI Manifold 3 |
| Laser rangefinder for target height | No | No | Yes |
| Countdown sound and vibration on the RC | No | No | Yes |
| Marker picture (DropPoint sight view) in Pilot 2 | Yes | Yes | Yes |
| Target height comes from | Terrain tiles tied to the take-off point | Terrain tiles tied to the take-off point | Laser, with terrain as fallback |
| Aircraft link | UART on the E-Port pins + one USB cable for the sight | One USB cable (commands and the sight) | Built in to the Manifold 3 |
| Software package | `droppoint-m4t_<version>_arm64.deb` | `droppoint-m400_<version>_arm64.deb` | `.dpk` you make from `droppoint-m400_<version>_arm64.deb` |
| Chapter | 5 | 6 | 7 |

Build 2 is what the Matrice 400 package is set up for out of the box.
Build 3 is optional — it adds laser-ranged target height and countdown
sound and vibration on the controller. A Manifold 3 is not practical on
the Matrice 4T: it weighs 120 g of the aircraft's 200 g payload allowance.

Which computer:

| Computer | Works with DropPoint | Notes |
|---|---|---|
| Raspberry Pi Zero 2 W | Yes | Lowest cost and lightest (about 11 g); the reference computer for the Matrice 4T build |
| Raspberry Pi 4 Model B | Yes | The board DJI's own E-Port V2 guide uses; powered over the USB link cable |
| Raspberry Pi 5 | Yes | Header serial port is `/dev/ttyAMA0` (text-only alternative, 6.3); needs a 5 V supply of at least 3 A — on the USB link use a USB power blocker (6.3) |
| Other 64-bit ARM Linux boards (for example Orange Pi Zero 2W, Radxa Zero 3W) | Yes, with a bench check | Needs 64-bit ARM Linux with glibc 2.31 or newer and a 3.3 V UART; confirm the link on the bench before relying on it |
| x86 mini PC | No | The packages are for 64-bit ARM only |
| DJI Manifold 3 | Yes (Matrice 400, optional) | Adds laser-ranged target height; chapter 7 |

Any board in the table marked Yes runs the same package.

## 3. Shopping list

Buy the drop kit from chapter 5 of the How-To guide ("Compatible drop kits").

### Build 1 — Matrice 4T

| Item | Qty | Notes |
|---|---|---|
| DJI E-Port Development Kit | 1 | Adapter board (about 27 g) and E-Port coaxial cable. Gives a 3.3 V UART, USB and 5 V / 12 V power |
| DJI SDK Certified Chip | 1 | Required on the Matrice 4T. DFN8 2 × 3 mm part: also buy a DFN8 2×3 socket adapter, or have it soldered to a small breakout board |
| Raspberry Pi Zero 2 W | 1 | About 11 g. Any ARM64 Linux computer with a UART, I2C and one free GPIO will do |
| USB cable, board's USB port to the Pi's micro-USB data port | 1 | Carries the sight picture to Pilot 2 (and can power the Pi — see 5.2). Counts toward the 200 g |
| microSD card, 16 GB or larger | 1 | For the computer's operating system |
| Jumper wires, 2.54 mm | about 10 | Keep them short; secure with tape or heat-shrink |
| Drop kit | 1 | JZ AD2 (43 g), CZI FT4-P (50 g) or CZI TH2 (70 g) |
| Kitchen scale, 1 g resolution | 1 | You must weigh the finished build |
| Windows PC with DJI Assistant 2 (Enterprise Series) | 1 | One-time binding |

### Build 2 — Matrice 400 with a Raspberry Pi

| Item | Qty | Notes |
|---|---|---|
| Zenmuse H30 or H30T | 1 | Camera and gimbal |
| DJI E-Port V2 Development Kit with E-Port V2 coaxial cable | 1 | The certified chip is built into DJI's coaxial cable. The board gives USB and 5 V / 12 V power on XT30 connectors |
| USB data cable, board's USB port to the Pi's device port | 1 | The standard link (commands and the sight picture): Pi Zero 2 W micro-USB port marked USB, Pi 4/5 USB-C. On a Pi Zero 2 W or Pi 4 it also powers the computer |
| USB power blocker (data pass-through, no 5 V) | 1, Raspberry Pi 5 only | The Pi 5 wants 3 A — power it from the 5 V XT30 and block the cable's 5 V (see 6.3) |
| USB-to-TTL serial module (FT232 or CP2102, 3.3 V) + jumper wires + XT30 pigtail | 1, text-only alternative only | Only for the text-only link without the marker picture (6.3) |
| Raspberry Pi 5, 4 or Zero 2 W, or another 64-bit ARM Linux board (see chapter 2) | 1 | glibc 2.31 or newer |
| microSD card | 1 | For the computer's operating system |
| Drop kit | 1 | CZI TH4 V3, JZ PTS4, JZ UT4A, JZ PL10, DroMight Talon or Cybowindow 4-hook |
| Gimbal connector the drop kit hangs from | 1 | single downward 1.4 kg, dual downward 0.95 kg per mount, third gimbal connector 3 kg quick-release / 6 kg screw-locked — kit plus everything on its hooks; for drop loads above about 0.6 kg with the TH4 that means the third gimbal connector |
| Kitchen scale, 1 g resolution | 1 | You must weigh the finished build |
| Windows PC with DJI Assistant 2 (Enterprise Series) | 1 | One-time binding |

### Build 3 — Matrice 400 with DJI Manifold 3 (optional)

| Item | Qty | Notes |
|---|---|---|
| Zenmuse H30 or H30T | 1 | Camera, gimbal and laser rangefinder |
| DJI Manifold 3 | 1 | 120 g. Mounts on the aircraft and plugs into E-Port V2 port E1, E2 or E3 (DJI recommends E3) |
| Drop kit | 1 | As for Build 2 |
| Gimbal connector the drop kit hangs from | 1 | Same load table as Build 2 — kit plus everything on its hooks |
| USB-C cable | 1 | PC to the aircraft's USB-C debug port, to reach the Manifold 3 |
| Windows PC with DJI Assistant 2 (Enterprise Series) | 1 | One-time binding |

## 4. DJI developer account and credentials

1. Sign in at `developer.dji.com`, open the user centre and create an
   application. Choose type **Payload SDK** for Builds 1 and 2, and
   **Payload SDK – Manifold 3** for Build 3.
2. Wait for DJI to approve it, then note the five values DJI shows: app
   name, app ID, app key, app licence and your developer account email.
3. Keep them private. They go into one file, `credentials.yaml`, on the
   companion computer and nowhere else.

```
app_name: "..."
app_id: "..."
app_key: "..."
app_license: "..."
developer_account: "you@example.com"
baud_rate: "921600"
```

## 5. Build 1 — Matrice 4T

### 5.1 Prepare the Raspberry Pi

1. Flash **Raspberry Pi OS Lite (64-bit)** to the microSD card with Raspberry
   Pi Imager. In the imager's settings set a user name and password, your
   Wi-Fi, and enable SSH.
2. Boot the Pi, log in over SSH and edit `/boot/firmware/config.txt`. Add:

```
enable_uart=1
dtoverlay=disable-bt
dtparam=i2c_arm=on
dtoverlay=dwc2,dr_mode=peripheral
```

3. Run `sudo raspi-config`, choose *Interface Options → Serial Port*, answer
   **No** to a login shell over serial and **Yes** to the serial hardware.
4. Reboot. Check that `/dev/serial0` and `/dev/i2c-1` exist.

`disable-bt` frees the Pi's full UART for the aircraft link; the default
mini-UART is not reliable at 921600 baud. `dwc2,dr_mode=peripheral` turns
the Pi's micro-USB port marked USB into a USB device for the sight picture
(5.2 step 4).

### 5.2 Wire the E-Port Development Kit to the Pi

Do all wiring with the aircraft **powered off**.

{{diagram:manual-m4t-wiring|Build 1 wiring. TX and RX cross over; all grounds are common.}}

| From | To Raspberry Pi | Pi header pin |
|---|---|---|
| E-Port kit UART **TX** | GPIO15 (RXD) | 10 |
| E-Port kit UART **RX** | GPIO14 (TXD) | 8 |
| E-Port kit **GND** | GND | 6 |
| E-Port kit **5 V** output | 5 V | 2 |

On the E-Port kit: set the USB mode switch to **Host** and the E-Port dip
switch to **ON**. Check the 5 V output with a multimeter before connecting
the Pi.

Then add the USB cable for the sight picture: from the E-Port kit's USB
port to the Pi's micro-USB port marked **USB** (not PWR). The `droppoint`
package brings the link service up by itself — check it with
`ls /dev/usb-ffs/bulk1` (should list `ep0 ep1 ep2`) and
`systemctl status droppoint-usb-gadget`.

The USB cable also carries 5 V. Try powering the Pi from the cable alone —
boot it with the 5 V jumper left off and confirm it starts. If the Pi does
not boot reliably from the cable, put the 5 V jumper back and fit a
**USB power blocker** (passes data, blocks the 5 V line) in the USB cable
so the two supplies are not joined. Confirm on the bench that the link
still comes up.

The E-Port coaxial USB-C cable is not keyed. If the kit does not power up,
one end is reversed: flip the other end to match.

### 5.3 Wire the SDK Certified Chip

The Matrice 4T will not accept a third-party payload without this chip.
DropPoint talks to it over I2C at address 0x2A and resets it at start-up.

| Certified chip pin | To Raspberry Pi | Pi header pin |
|---|---|---|
| VCC | 3.3 V | 1 |
| GND | GND | 9 |
| I2C_SDA | GPIO2 (SDA) | 3 |
| I2C_SCL | GPIO3 (SCL) | 5 |
| NRST | GPIO4 | 7 |

{{diagram:manual-pi-header|The nine Raspberry Pi header pins this build uses.}}

Check it responds before going further:

```
sudo -u droppoint /opt/droppoint/bin/droppoint --check-auth-chip --config /opt/droppoint/config
```

(Run this after installing the software in 5.5.) It should report the chip
found at 0x2A. If not, recheck the five wires and the chip's orientation in
its socket.

### 5.4 Mount and weigh

1. Fix the E-Port board and the Pi to the aircraft so that nothing can reach
   the propellers, block a vision sensor or cover the GNSS antenna.
2. Fit the drop kit as its maker instructs.
3. Weigh everything you added except the payload: computer, E-Port board,
   wiring, chip, mounts and drop kit. Write the figure down for 5.6.
4. The aircraft's limit is **200 g including the payload**.

### 5.5 Install the software

Copy the package to the Pi (for example with `scp`), then:

```
sudo dpkg -i droppoint-m4t_<version>_arm64.deb
```

{{shot:s6-m4t-install|Real capture: the same install on an ARM64 Linux machine.}}

### 5.6 Configure

1. Put your DJI values in the credentials file:

```
sudo nano /etc/droppoint/credentials.yaml
```

2. Edit the aircraft settings:

```
sudo nano /opt/droppoint/config/aircraft.yaml
```

| Setting | Set it to |
|---|---|
| `uart_device` | `/dev/serial0` |
| `psdk_link_mode` | `uart_and_usb_bulk` (already set in this profile) |
| `sight.enabled` | `true` (already set in this profile) |
| `onboard_equipment_kg` | The weight from 5.4, in kilograms |
| `release.kit` | Your kit: `jz_ad2`, `czi_ft4p` or `czi_th2` |
| `auth_chip.enabled` | `true` (already set in this profile) |

3. Check the configuration without the aircraft:

```
sudo -u droppoint /opt/droppoint/bin/droppoint --selftest --no-link --config /opt/droppoint/config
```

Every line should be `[OK]`, `[INFO]` or `[WARN]`. A `[FAIL]` line says what
to fix. Always run the self-test as the `droppoint` user, as shown.

### 5.7 Power up and bind

1. With everything connected, power on the aircraft and the remote
   controller. The Matrice 4T E-Port does not support hot-plugging: connect
   first, power second.
2. Connect the aircraft to the PC and open DJI Assistant 2. Sign in with the
   developer account, open the **Payload SDK** page and press **Bind**.
   Until it is bound, DropPoint's log says the SDK accessory is not bound.
3. Run the full self-test and read the report:

```
sudo systemctl stop droppoint
sudo -u droppoint /opt/droppoint/bin/droppoint --selftest --config /opt/droppoint/config
sudo systemctl start droppoint
```

Each telemetry topic should be listed as acquired. Record the result.

## 6. Build 2 — Matrice 400 with a Raspberry Pi

### 6.1 Prepare the Raspberry Pi

The standard link to the aircraft is one USB cable — the Pi only needs its
USB device mode turned on.

1. Flash **Raspberry Pi OS Lite (64-bit)** to the microSD card with Raspberry
   Pi Imager. In the imager's settings set a user name and password, your
   Wi-Fi, and enable SSH.
2. Boot the Pi, log in over SSH and edit `/boot/firmware/config.txt`. Under
   `[all]` add `dtoverlay=dwc2,dr_mode=peripheral`, then reboot. This turns
   the Pi's USB device port (Pi Zero 2 W: the micro-USB port marked USB, not
   PWR; Pi 4 / Pi 5: the USB-C port) into the link to the aircraft.

No UART or I2C setup is needed for this build — the certified chip is inside
DJI's E-Port V2 coaxial cable. (The UART lines from 5.1 only matter for the
text-only alternatives in 6.3; on a Raspberry Pi 5 the header UART is
`/dev/ttyAMA0`, not `/dev/serial0` — see 6.3.)

### 6.2 Fit the hardware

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
   For drop loads above about 0.6 kg with the CZI TH4 that means the third
   gimbal connector.
3. Plug the E-Port V2 coaxial cable from a free aircraft E-Port V2 port —
   DJI's guide uses **E1** — to the development board. Set the board
   switches **ENABLE → ON** and **SWITCH → EXPAND** (EXPAND routes the
   aircraft USB to the board's external Type-A port).
4. Fix the board and the computer so nothing can reach the propellers,
   block a vision sensor or cover the GNSS antenna. Weigh everything you
   added except the payload and note the figure for 6.4.

### 6.3 Connect the computer

The standard link is one USB cable: it carries the commands to the aircraft
and the sight picture back to Pilot 2.

{{diagram:manual-m400-direct-usb|Build 2, standard link. One USB cable carries commands and the sight video.}}

1. Cable the board's USB port to the Pi's USB device port (Pi Zero 2 W
   micro-USB port marked **USB**, not PWR; Pi 4 / Pi 5 USB-C), with the
   `dtoverlay=dwc2,dr_mode=peripheral` line from 6.1 in place.
2. The `droppoint` package brings the link service up by itself — it runs
   `droppoint-usb-gadget` in `MODE=bulk` from
   `/etc/droppoint/usb-gadget.conf`. Check it:

```
ls /dev/usb-ffs/bulk1
systemctl status droppoint-usb-gadget
```

`ls` should list `ep0 ep1 ep2`.

**Power.** On a Pi Zero 2 W and Pi 4 the same cable powers the computer —
do not also feed 5 V from the XT30 (DJI's own E-Port V2 guide powers a
Pi 4B this way). A **Raspberry Pi 5** wants a 5 V supply of at least
3 A: power it from the board's 5 V XT30 through the Pi's 5 V and GND
header pins and put a **USB power blocker** (passes data, blocks the
5 V line) in the USB cable so the two supplies are not joined. Confirm
on the bench that the link still comes up.

**Text-only alternatives (no marker picture)**

If you only want the text window and controls — no sight view — either of
these carries the commands instead. For both set `sight.enabled: false`
and `psdk_link_mode: only_uart` in `aircraft.yaml` (see 6.4).

*Adapter wiring.* A USB-to-TTL serial module (FT232 or CP2102, 3.3 V) on
the board's USB port, wired to the Pi's header:

{{diagram:manual-m400-generic|Build 2, text-only alternative. The USB-to-TTL module turns the E-Port V2's USB into a serial link.}}

| USB-to-TTL module | To Raspberry Pi | Pi header pin |
|---|---|---|
| TXD | GPIO15 (RXD) | 10 |
| RXD | GPIO14 (TXD) | 8 |
| GND | GND | 6 |

Power the Pi from the board's 5 V XT30 output (pins 2 and 6). Set
`/etc/droppoint/usb-gadget.conf` to `MODE=off`, `uart_device` to
`/dev/serial0` (Raspberry Pi 5: `/dev/ttyAMA0` — on a Pi 5 `serial0` is
the 3-pin debug connector; add `dtparam=uart0=on` under `[all]` in
`config.txt` instead of the dwc2 line and enable the serial port in
`raspi-config` as in 5.1 step 3) and `uart_usb_vid`/`uart_usb_pid` to the
adapter's USB id (FT232 `0x0403`/`0x6001`, CP2102 `0x10C4`/`0xEA60`).

*Serial-mode USB cable.* The same single USB cable can carry the commands
as a serial link instead: set `MODE=vcom` in
`/etc/droppoint/usb-gadget.conf` (the gadget then appears as
`0x2CA3:0xF002`, device `/dev/ttyGS0`), keep the dwc2 line, and set
`uart_device: /dev/ttyGS0` and `uart_usb_vid`/`uart_usb_pid` to
`0x2CA3`/`0xF002`.

### 6.4 Install and configure

1. Copy the package to the Pi (for example with `scp`) and install:

```
sudo dpkg -i droppoint-m400_<version>_arm64.deb
```

2. Put your DJI values in `/etc/droppoint/credentials.yaml`, then check
   `/opt/droppoint/config/aircraft.yaml`. It is already set up for the
   standard USB link and the sight — you normally only touch the weight
   and the kit:

| Setting | Set it to |
|---|---|
| `onboard_equipment_kg` | The weight from 6.2, in kilograms |
| `release.kit` | Your kit (shipped default `czi_th4`) |
| `release.mount_limit_kg` | The connector's limit from the table in 6.2 (shipped default `3.0`) |
| `psdk_link_mode` | `only_usb_bulk` (already set in this profile) |
| `sight.enabled` | `true` (already set in this profile) |
| `sight.fps`, `sight.bitrate_kbps` | Only if the picture stutters — see chapter 11 (shipped `10`, `1500`) |
| `uart_device`, `uart_usb_vid`, `uart_usb_pid` | Text-only alternatives only — see 6.3 |

### 6.5 Self-test, bind and full self-test

Run the no-link self-test as in 5.6 step 3, then bind in DJI Assistant 2
and run the full self-test as in 5.7.

## 7. Build 3 — Matrice 400 with DJI Manifold 3 (optional)

{{diagram:manual-m400-manifold|Build 3. The Manifold 3, the camera and the drop kit each take one aircraft port.}}

### 7.1 Fit the hardware

1. Mount the Manifold 3 and plug it into E-Port V2 port **E3**. Secure the
   connector with its screws.
2. Fit the H30T on the gimbal port and the drop kit on its own port, as each
   maker instructs — within the connector load table in 6.2 step 2. Note
   which port the drop kit is on.
3. Weigh everything except the payload and note the figure.

### 7.2 Make the install file

A Manifold 3 application is a `.dpk` file that DJI Pilot 2 installs. DJI
checks the application ID inside it, so the file must contain your
credentials: you make it yourself and never share it.

1. Connect the PC to the aircraft's USB-C debug port and power the aircraft.
   The Manifold 3 answers at `192.168.42.140` on port E3 (`.120` on E1,
   `.130` on E2). DJI's default login is user `dji`, password `dji`.
2. Copy the package and your credentials file to it:

```
scp droppoint-m400_<version>_arm64.deb credentials.yaml dji@192.168.42.140:
```

3. Log in with `ssh dji@192.168.42.140` and unpack the package. The shipped
   profile is for the Raspberry Pi build — edit the **Manifold 3 variant**
   it carries (`onboard_equipment_kg`, `release.kit`,
   `release.mount_limit_kg`, `camera_mount_position`):

```
dpkg-deb -x droppoint-m400_*_arm64.deb dp
nano dp/opt/droppoint/config/variants/manifold3/aircraft.yaml
```

4. Make the install file — the tool applies that Manifold 3 profile by
   itself:

```
dp/opt/droppoint/bin/droppoint-make-dpk --credentials credentials.yaml --out .
```

{{shot:s11-make-dpk|Real capture: making the install file on an ARM64 Linux machine with test credentials.}}

### 7.3 Install and start

1. Copy the `DropPoint-M400_v<version>.dpk` file to the remote controller by
   USB cable or SD card.
2. In DJI Pilot 2 open the Manifold 3 page, choose **Application
   Management**, press **+** and pick the file.
3. Open the camera view. DropPoint's icon appears on the left; tap it to
   start. The sight view is on in the Manifold 3 profile — nothing extra
   is needed (chapter 11).
4. Bind the payload in DJI Assistant 2 as in 5.7 step 2.
5. Delete `credentials.yaml` and the `.dpk` from the Manifold 3 home folder
   and from the remote controller once it is installed.

For bench work you can instead install over SSH with
`dji_app_ctl install -i DropPoint-M400_v<version>.dpk`; DJI says to test the
final install through Pilot 2.

## 8. Set up the drop kit

1. Set `release.kit` to the kit you bought. `droppoint --list-kits` prints
   the names.
2. Leave `release.backend` as `external_operator` to begin with: DropPoint
   guides and counts down, and the operator triggers the kit.
3. **CZI TH2 only:** in Pilot 2 set the bottom auxiliary light to **Off**,
   not Auto. The TH2 releases when that light comes on.
4. **Matrice 400 only, optional:** to let DropPoint trigger the kit itself,
   find the kit's drop button with

```
droppoint --probe-widgets <port number>
```

   then set `release.backend: psdk_widget` and fill in `release.widget` with
   the port and button number it printed. Bench test with empty hooks.

{{shot:s10-list-kits|Real capture: the kit list printed by the software.}}

## 9. Terrain data

Without the laser (Builds 1 and 2) target height comes from terrain tiles.

1. Get SRTM 1-arc-second `.hgt` tiles for your operating area. Each file is
   named after its south-west corner, for example `N33E073.hgt`.
2. Copy them to `/opt/droppoint/data/dem/` (Build 3: into `dp/opt/droppoint/data/dem/`
   before making the install file).
3. Always start DropPoint **before take-off**. On the ground it records the
   take-off height and ties the tiles to it.

With no tile for the area DropPoint assumes flat ground at take-off height
and says so on screen.

## 10. Controls in DJI Pilot 2

{{shot:s8-widgets-illustration|Illustration, not a screenshot: the ten controls DropPoint registers. DJI Pilot 2 cannot be captured without an aircraft.}}

SET TARGET, CONFIRM, ARM, RELEASE and ABORT appear on the main screen; CLEAR
TARGET, MODE, PAYLOAD, TEMP and SURFACE are on the payload settings page.

If Pilot 2's custom button settings list DropPoint's controls for your
controller, map ARM, RELEASE and ABORT to physical buttons — a physical
button is safer than a touch target in flight. Otherwise use the on-screen
controls.

## 11. The DropPoint sight view

Besides its controls and status text, DropPoint appears in DJI Pilot 2 as
a **camera view**: the DropPoint sight. Open it the way Pilot 2 switches
between cameras on the aircraft — the same picker you use for the DJI
camera. The picture is DropPoint's own; it is not drawn on the DJI
camera's video.

The five frames below are real output from practice mode — the same
picture Pilot 2 shows.

{{shot:sight-1-no-target|Real output from practice mode. No target yet: the banner reads `-- NO TARGET` and the map is empty.}}

{{shot:sight-2-target-set|Real output from practice mode. Target set (the red TGT bullseye with its green acceptable-miss ring); the yellow IMPACT marker is where the payload would land if released now.}}

{{shot:sight-3-armed-off-target|Real output from practice mode. Armed with the marker short of the target: it stays yellow and `MISS NOW` says how far off it is.}}

{{shot:sight-4-on-target|Real output from practice mode. The marker is on the target: it turns green and the banner counts down.}}

{{shot:sight-5-crosswind|Real output from practice mode. An automatic run-in in a 5 m/s crosswind: the dashed line is the ground track, the wind inset shows direction and speed.}}

What you see, top to bottom:

- **Banner** — the same status line as the text window. Red while the drop
  is held back (the reason is in the text), dark blue while steering,
  green when it reads `>> DROP`.
- **Left column** — height above target (HGT), range and bearing (RNG,
  BRG), ground speed (GS), fall time (FALL), `MISS NOW` (how far the
  landing point is from the target right now), the scatter radius (CEP),
  the predicted miss of an automatic run (XTRK), the mode and the payload
  name. `--` means the value is not available yet.
- **Map** — the aircraft symbol is the triangle; `N` marks true north and
  the rings show the range scale. The red bullseye is the target, with its
  acceptable-miss ring and the scatter circles. The **IMPACT** marker is
  where the payload lands if released now: **yellow while it is off the
  target, green when it is on it**. The dashed line is the aircraft's
  ground track.
- **Wind inset** — the estimated wind (speed, the bearing it comes FROM
  and an arrow) or `WIND CALM` / `WIND --`.

How to use it: aim the aircraft's own camera at the landing spot, press
SET TARGET then CONFIRM, then switch to the DropPoint view. Fly so the
marker sits on the target — when it turns green, drop.

The window steers from any distance — `>> MOVE 40.0m BRG 265` — so the
marker can always be flown onto the target; a far target is guidance, not
a fault. If RELEASE is pressed while the marker sits more than about 25 m
off the target on a kit DropPoint triggers itself, nothing is dropped:
the amber line reads `RELEASE REFUSED - MOVE CLOSER TO TARGET` for a few
seconds and the mission stays armed. On a kit the operator triggers by
hand the RELEASE control only logs the drop and is accepted at any
distance.

The marker is a prediction, and a real drop scatters — gusts and payload
tumbling move the landing point. The circles around the marker show that
scatter. How tight it is in practice depends on calibrating each payload
(chapter 13) — uncalibrated payload profiles carry the `PAYLOAD PROFILE
UNCALIBRATED` caution bar you see in the frames.

If the picture stutters on a small computer, lower its cost in
`aircraft.yaml`: `sight.width`/`sight.height` to 960x540, and/or
`sight.fps` to 5 (`sight.bitrate_kbps` may go 300–6000; shipped 1500).

You can see the sight without an aircraft — practice mode writes the same
frames to PNG files:

```
/opt/droppoint/bin/droppoint_sim_main --sim hover --profile /opt/droppoint/config --sight-out /tmp/sight
```

If the picture cannot start — the USB link is not up — DropPoint keeps
running normally with the text window and controls, and the self-test
says `sight camera not started` with the reason.

## 12. Bench test — before any flight

Do this indoors or on the ground with **propellers removed** and **no
payload on the hooks**.

1. Power on. DropPoint's status window appears in Pilot 2 and reads
   `-- NO TARGET`; the sight view shows the same.
2. Press each control once and confirm the status window reacts.
3. Check the attitude signs in the log: tilt the nose down and pitch should
   go negative; roll right and roll should go positive; point the camera
   straight down and gimbal pitch should read about −90°.
4. Press ABORT in every state and confirm it disarms.
5. Trigger the drop kit and confirm exactly one hook opens.
6. Power-cycle and confirm DropPoint starts by itself.

Stop and resolve anything that does not behave as described.

## 13. First flights and calibration

1. **Wind estimate.** Hover in a wind you have measured with a hand
   anemometer. Adjust `cda_airframe` in `aircraft.yaml` until DropPoint's
   wind matches, then set `airframe_calibrated: true`.
2. **Payload.** For each payload profile make five drops in calm air over an
   empty, marked area, measure where each lands, and run
   `droppoint_calibrate`. Update `payloads.yaml` with the result.
3. Keep people clear of the drop area at all times. Follow your aviation
   authority's rules for dropping objects from an aircraft.

## 14. Flying a drop

1. Start DropPoint before take-off and wait for its window in Pilot 2.
2. Climb to the release height and **hover for at least 5 seconds**.
3. Put the crosshair on the landing spot. SET TARGET, check the range and
   bearing shown, CONFIRM.
4. Switch to the DropPoint sight view and ARM. Fly so the IMPACT marker
   sits on the target — or follow the steering line, for example
   `>> MOVE 4.0m BRG 265` — until the marker turns green and the window
   reads `>> DROP OK`.
5. Trigger the drop kit, then press RELEASE to log the drop. On a kit
   DropPoint triggers itself, a press while the marker sits more than
   about 25 m off the target is refused instead — the amber line reads
   `RELEASE REFUSED - MOVE CLOSER TO TARGET`; fly closer and press again.

{{shot:s9-floating-window|Text exactly as DropPoint sends it; shown here outside DJI Pilot 2.}}

## 15. Troubleshooting

| What you see | Likely cause | What to do |
|---|---|---|
| No DropPoint controls in Pilot 2 | Payload not bound, or certified chip not answering | Bind in DJI Assistant 2; run `--check-auth-chip` (Build 1) |
| Log says the SDK accessory is not bound | Binding not done | Chapter 5.7 step 2 |
| E-Port kit has no power | Coaxial USB-C cable reversed, or dip switch off | Flip one cable end; set the dip switch ON |
| Self-test: `required subscription topic <name> MISSING` | Link not up, wrong `uart_device`, TX and RX not crossed | Check wiring table and `uart_device` |
| No DropPoint camera view in Pilot 2 | USB link not up — the sight travels over USB, not UART | Check `ls /dev/usb-ffs/bulk1` and `systemctl status droppoint-usb-gadget`; the self-test says `sight camera not started` with the reason |
| Self-test warns `/dev/usb-ffs/bulk1/ep1` not present | The USB gadget service is not running, or `dtoverlay=dwc2,dr_mode=peripheral` missing and no reboot | `systemctl status droppoint-usb-gadget`; check the overlay line in `/boot/firmware/config.txt` and reboot |
| Sight picture stutters | Encoding cost on a small computer | `sight.width`/`sight.height` to 960x540 and/or `sight.fps` to 5 in `aircraft.yaml` (chapter 11) |
| No marker picture wanted | — | Text-only alternatives in 6.3 (M400) or `sight.enabled: false`, `psdk_link_mode: only_uart` and `MODE=off` in `/etc/droppoint/usb-gadget.conf`, no USB cable (M4T); the text window and controls are unchanged |
| No link on the Matrice 400, standard USB build | Board SWITCH not on EXPAND, or the link service is not running | Set SWITCH to EXPAND; `systemctl status droppoint-usb-gadget` |
| No link on the Matrice 400, text-only adapter build | `uart_usb_vid`/`uart_usb_pid` do not match the adapter, or `MODE` not `off` in `/etc/droppoint/usb-gadget.conf` | Match the adapter ids (6.3); set `MODE=off` |
| No link on a Raspberry Pi 5, text-only build | `uart_device` still set to `/dev/serial0` — that is the Pi 5's debug connector | Set `uart_device` to `/dev/ttyAMA0`; the self-test prints a warning for exactly this |
| Service will not start: aircraft model mismatch | Wrong package or profile for this aircraft | Install the package for your aircraft |
| Refuses to start: payload exceeds max_payload_kg | Build is too heavy for that payload | Lighten the build or remove that payload profile |
| `XX HOLD - NO WIND ESTIMATE, HOVER 5 S` | Not hovered long enough | Hold a steady hover for 5 seconds |
| `XX HOLD - NO TERRAIN ELEVATION AVAILABLE` | Started in the air, or no tile and flat fallback off | Land, restart on the ground; add tiles |
| `XX HOLD - GNSS SATELLITE COUNT LOW` | Fewer than 12 satellites | Wait in the open |
| AUTO cannot be selected | The drop kit is operator-triggered | Expected; use MANUAL |
| `RELEASE REFUSED - MOVE CLOSER TO TARGET` after pressing RELEASE | Hover drop on a kit DropPoint triggers itself, pressed while the marker was more than about 25 m off the target | Nothing was dropped; fly the marker onto the target and press again — on operator-triggered kits the press always just logs the drop |
| `XX HOLD - LICENSE EXPIRED - CONTACT VENDOR` | The 30-day trial ran out | Send your device code to the vendor and install the `.lic` you get back (chapter 17) |
| `.dpk` will not install | App ID or version mismatch, or example credentials | Remake it with your real credentials |

## 16. Upgrades, logs and removal

| Task | Command |
|---|---|
| Upgrade (keeps your settings and credentials) | `sudo dpkg -i droppoint-<aircraft>_<new version>_arm64.deb` |
| See the service state | `systemctl status droppoint` |
| Logs and the drop record | `/var/log/droppoint/` (`service.log`, `selftest.txt`, `drops.csv`) |
| Remove (keeps credentials and logs) | `sudo dpkg -r droppoint-<aircraft>` |

{{shot:s6-m4t-upgrade|Real capture: an upgrade keeps settings and credentials; removal keeps credentials and logs.}}

## 17. License

DropPoint runs a **30-day trial** from the first time it starts on a
machine. Everything works during the trial. From day 20 the status window
adds a `LICENSE: Nd LEFT` countdown line. After day 30 it refuses to ARM —
the window reads `LICENSE EXPIRED - CONTACT VENDOR` — until you install a
license. ABORT always works; safety is never gated by the license.

Getting a license takes three steps:

1. **Read your device code.** Either run `droppoint --device-id`, or just
   look at the status window — for the first minute after every start it
   shows `ID: DJI-XXXXX-XXXXX-XXXXX`. The code is derived from the
   companion computer itself (the Raspberry Pi or the Manifold 3), not the
   aircraft. Rebuilds and reinstalls on the same computer keep the same
   code; moving the software to a different computer changes it.
2. **Send the code to the vendor.** You get back a short text file
   (`*.lic`) containing one `DPL1-...` line.
3. **Install it.** `sudo droppoint --license-install yourfile.lic` (on the
   Manifold 3, run the same command inside the app files over
   `dji_app_ctl`/SSH — `droppoint-make-dpk` never packs a license into the
   `.dpk`, so the key is always installed on the device itself).
   `droppoint --license-status` prints `status: licensed`.

`--license-install` checks the license before writing it: a license for a
different device, an expired one, or a corrupt file is refused with the
reason printed. Licenses live at `/etc/droppoint/license.key` (or
`config/license.key` inside a `.dpk`) and are never overwritten or removed
by upgrades or package removal — like your credentials, they are site data.

Two honest notes. The package contains compiled binaries only — a binary
cannot be made unreadable or uncopyable, so the protection is not the
binary but the license binding to your computer. And the trial clock is a
file on disk (`/var/lib/droppoint/license.state` plus a mirror in
`/var/log/droppoint/`): wiping both resets the trial. We treat that as an
accepted limitation — a locked-down filesystem would break normal service
operation — but be aware of it before reselling hardware.
