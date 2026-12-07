#!/usr/bin/env python3
# tools/make_customer_zip.py
#
# Builds the customer deliverables in dist/:
#   DropPoint-Customer_<version>.zip      — both aircraft, everything
#   DropPoint-Matrice-4T_<version>.zip    — Matrice 4T only
#   DropPoint-Matrice-400_<version>.zip   — Matrice 400 only
#
# Compiled binaries only: a binary cannot be made unreadable or
# uncopyable, so the license binding (not obfuscation) is the protection —
# the docs say this plainly.
#
# Layout inside a zip:
#   START-HERE.txt
#   docs/DropPoint-Step-by-Step-Guide.pdf
#   docs/DropPoint-Setup-Manual.pdf
#   docs/DropPoint-How-To.pdf
#   docs/DropPoint-Product-Brief.pdf
#   docs/Compatible-drop-kits.md
#   docs/Matrice-4T-guide.md            (copy of docs/aircraft/M4T.md)
#   docs/Matrice-400-guide.md           (copy of docs/aircraft/M400.md)
#   install/droppoint-<aircraft>_*_arm64.deb
#   license/HOW-TO-GET-A-KEY.txt
#   preview/                            — five real sight frames +
#                                         sight-practice-run.mp4
#
# Usage:
#   python tools/make_customer_zip.py --dist <dir-with-debs> [--out dist]
#       [--sight-mp4 <path-to-hover.h264.mp4>]

import argparse
import sys
import zipfile
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
FIXED_DATE = (2026, 1, 1, 0, 0, 0)  # deterministic zip: fixed timestamps

SIGHT_FRAMES = [
    "sight-1-no-target.png",
    "sight-2-target-set.png",
    "sight-3-armed-off-target.png",
    "sight-4-on-target.png",
    "sight-5-crosswind.png",
]

PREVIEW_NOTE = """\
These pictures are real output from DropPoint's practice mode — the same
sight picture DJI Pilot 2 shows as a camera view once the payload is
running. The IMPACT marker is yellow while it is off the target and
green when it is on it: fly until it is green, then drop.
sight-practice-run.mp4 is the full practice run as a video.
"""

START_HERE_HEAD = """\
DropPoint — customer package
============================

NOTE: nothing installs on the remote controller — DJI Pilot 2 shows
DropPoint's controls and the DropPoint sight camera view automatically
once the payload is bound. All software installs on the aircraft's
companion computer (or Manifold 3).
"""

START_HERE_M4T = """\
1. Open docs/DropPoint-Step-by-Step-Guide.pdf and follow Guide A top to
   bottom (docs/Matrice-4T-guide.md has the aircraft notes;
   docs/DropPoint-Setup-Manual.pdf is the reference version with the
   full shopping list — you also need the USB cable for the marker
   picture).
2. Install the package:
     sudo dpkg -i install/droppoint-m4t_*_arm64.deb
3. Fill in your DJI developer credentials:
     /etc/droppoint/credentials.yaml  (see manual chapter 4)
4. Get your license device code:
     droppoint --device-id
   (it also shows for the first 60 s in the Pilot 2 status window)
5. Send the code to your vendor; install the returned file:
     sudo droppoint --license-install <file>.lic
6. Bench test (manual chapter 12), then fly.

preview/ shows the DropPoint sight as it will appear in Pilot 2.

You have a 30-day trial from first start — everything works while you
sort the license. Full license details: manual chapter 17.
"""

START_HERE_M400 = """\
1. Open docs/DropPoint-Step-by-Step-Guide.pdf and follow the guide for
   your computer, top to bottom:
     - Matrice 400 + Raspberry Pi  Guide B  (see docs/Matrice-400-guide.md)
     - Matrice 400 + Manifold 3 .. Guide C  (optional)
   docs/DropPoint-Setup-Manual.pdf is the reference version of the same
   material, with the full shopping lists and background.
   The standard link is ONE USB cable — it carries the commands and the
   sight picture; no USB-to-TTL adapter is needed.
2. Install the package:
     sudo dpkg -i install/droppoint-m400_*_arm64.deb
     (Manifold 3 customers then build the .dpk with the bundled
      droppoint-make-dpk tool — manual chapter 7.2)
3. Fill in your DJI developer credentials:
     /etc/droppoint/credentials.yaml  (see manual chapter 4)
4. Get your license device code:
     droppoint --device-id
   (it also shows for the first 60 s in the Pilot 2 status window)
5. Send the code to your vendor; install the returned file:
     sudo droppoint --license-install <file>.lic
6. Bench test (manual chapter 12), then fly.

preview/ shows the DropPoint sight as it will appear in Pilot 2.

You have a 30-day trial from first start — everything works while you
sort the license. Full license details: manual chapter 17.
"""

START_HERE_BOTH = """\
1. Open docs/DropPoint-Step-by-Step-Guide.pdf and follow the guide for
   your aircraft, top to bottom:
     - Matrice 4T ................ Guide A  (see docs/Matrice-4T-guide.md)
     - Matrice 400 + Raspberry Pi  Guide B  (see docs/Matrice-400-guide.md)
     - Matrice 400 + Manifold 3 .. Guide C  (optional)
   docs/DropPoint-Setup-Manual.pdf is the reference version of the same
   material, with the full shopping lists and background.
2. Install the matching package from install/:
     - Matrice 4T:    sudo dpkg -i droppoint-m4t_*_arm64.deb
     - Matrice 400:   sudo dpkg -i droppoint-m400_*_arm64.deb
       (Manifold 3 customers then build the .dpk with the bundled
        droppoint-make-dpk tool — manual chapter 7.2)
3. Fill in your DJI developer credentials:
     /etc/droppoint/credentials.yaml  (see manual chapter 4)
4. Get your license device code:
     droppoint --device-id
   (it also shows for the first 60 s in the Pilot 2 status window)
5. Send the code to your vendor; install the returned file:
     sudo droppoint --license-install <file>.lic
6. Bench test (manual chapter 12), then fly.

preview/ shows the DropPoint sight as it will appear in Pilot 2.

You have a 30-day trial from first start — everything works while you
sort the license. Full license details: manual chapter 17.
"""

LICENSE_HOWTO = """\
How to get your DropPoint license key
=====================================

1. On the companion computer (Raspberry Pi or Manifold 3), run:
       droppoint --device-id
   It prints a code like  DJI-XXXXX-XXXXX-XXXXX .
   The same code appears in the DJI Pilot 2 status window for the first
   60 seconds after DropPoint starts.

2. Send that code to your vendor. You receive a small .lic file
   containing a DPL1-... string, bound to that exact computer.

3. Install it:
       sudo droppoint --license-install yourfile.lic
   (Manifold 3: the same command inside the app files, or copy it to
   license.key next to config/ before installing the .dpk)

4. Check:  droppoint --license-status   should say  status: licensed .

Notes
-----
- The license binds to the companion computer, NOT the aircraft.
- A license for a different computer is refused — install refuses and
  prints why.
- The package ships compiled binaries only. A binary cannot be made
  uncopyable; the license binding is the protection.
- The 30-day trial clock lives in /var/lib/droppoint/license.state
  (mirror: /var/log/droppoint/.lic_state). Deleting both resets it —
  an accepted, documented limitation.
"""


def repo_version() -> str:
    for line in (REPO / "CMakeLists.txt").read_text().splitlines():
        if line.startswith("project(droppoint VERSION"):
            return line.split()[2]
    return "0.0.0"


def add_bytes(zf: zipfile.ZipFile, arcname: str, data: bytes) -> None:
    info = zipfile.ZipInfo(arcname, FIXED_DATE)
    info.compress_type = zipfile.ZIP_DEFLATED
    info.external_attr = 0o644 << 16
    zf.writestr(info, data)


def common_docs() -> list:
    return [
        ("docs/DropPoint-Step-by-Step-Guide.pdf",
         (REPO / "docs/DropPoint-Step-by-Step-Guide.pdf").read_bytes()),
        ("docs/DropPoint-Setup-Manual.pdf",
         (REPO / "docs/DropPoint-Setup-Manual.pdf").read_bytes()),
        ("docs/DropPoint-Product-Brief.pdf",
         (REPO / "docs/DropPoint-Product-Brief.pdf").read_bytes()),
        ("docs/DropPoint-How-To.pdf",
         (REPO / "docs/DropPoint-How-To.pdf").read_bytes()),
        ("docs/Compatible-drop-kits.md",
         (REPO / "docs/DROP-KITS.md").read_bytes()),
    ]


def preview_entries(mp4: Path | None) -> list:
    entries = [("preview/README.txt", PREVIEW_NOTE.encode())]
    for name in SIGHT_FRAMES:
        entries.append((f"preview/{name}",
                        (REPO / "docs/howto/screens" / name).read_bytes()))
    if mp4 is not None:
        entries.append(("preview/sight-practice-run.mp4", mp4.read_bytes()))
    return entries


def write_zip(zip_path: Path, entries: list) -> None:
    entries.sort(key=lambda e: e[0])
    with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED) as zf:
        for arcname, data in entries:
            add_bytes(zf, arcname, data)
    print(f"built {zip_path}")
    print("manifest:")
    for arcname, data in entries:
        print(f"  {len(data):>10}  {arcname}")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--dist", required=True,
                    help="directory containing the .deb files")
    ap.add_argument("--out", default=str(REPO / "dist"),
                    help="output directory")
    ap.add_argument("--sight-mp4", default=None,
                    help="practice-run mp4 for preview/ (e.g. the CI "
                         "sight-stream artifact hover.h264.mp4)")
    args = ap.parse_args()

    dist = Path(args.dist)
    debs = {}
    for profile in ("m4t", "m400"):
        matches = sorted(dist.glob(f"droppoint-{profile}_*_arm64.deb"))
        if not matches:
            print(f"error: no droppoint-{profile}_*_arm64.deb in {dist}",
                  file=sys.stderr)
            return 1
        debs[profile] = matches[-1]

    mp4 = Path(args.sight_mp4) if args.sight_mp4 else None
    if mp4 is not None and not mp4.exists():
        print(f"error: --sight-mp4 not found: {mp4}", file=sys.stderr)
        return 1
    for name in SIGHT_FRAMES:
        p = REPO / "docs/howto/screens" / name
        if not p.exists():
            print(f"error: sight frame missing: {p}", file=sys.stderr)
            return 1

    version = repo_version()
    out_dir = Path(args.out)
    out_dir.mkdir(parents=True, exist_ok=True)

    # ---- Matrice 4T only ---------------------------------------------------
    write_zip(out_dir / f"DropPoint-Matrice-4T_{version}.zip",
              [("START-HERE.txt",
                (START_HERE_HEAD + START_HERE_M4T).encode())]
              + common_docs()
              + [("docs/Matrice-4T-guide.md",
                  (REPO / "docs/aircraft/M4T.md").read_bytes()),
                 (f"install/{debs['m4t'].name}", debs["m4t"].read_bytes()),
                 ("license/HOW-TO-GET-A-KEY.txt", LICENSE_HOWTO.encode())]
              + preview_entries(mp4))

    # ---- Matrice 400 only --------------------------------------------------
    write_zip(out_dir / f"DropPoint-Matrice-400_{version}.zip",
              [("START-HERE.txt",
                (START_HERE_HEAD + START_HERE_M400).encode())]
              + common_docs()
              + [("docs/Matrice-400-guide.md",
                  (REPO / "docs/aircraft/M400.md").read_bytes()),
                 (f"install/{debs['m400'].name}", debs["m400"].read_bytes()),
                 ("license/HOW-TO-GET-A-KEY.txt", LICENSE_HOWTO.encode())]
              + preview_entries(mp4))

    # ---- both --------------------------------------------------------------
    write_zip(out_dir / f"DropPoint-Customer_{version}.zip",
              [("START-HERE.txt",
                (START_HERE_HEAD + START_HERE_BOTH).encode())]
              + common_docs()
              + [("docs/Matrice-4T-guide.md",
                  (REPO / "docs/aircraft/M4T.md").read_bytes()),
                 ("docs/Matrice-400-guide.md",
                  (REPO / "docs/aircraft/M400.md").read_bytes()),
                 (f"install/{debs['m4t'].name}", debs["m4t"].read_bytes()),
                 (f"install/{debs['m400'].name}", debs["m400"].read_bytes()),
                 ("license/HOW-TO-GET-A-KEY.txt", LICENSE_HOWTO.encode())]
              + preview_entries(mp4))
    return 0


if __name__ == "__main__":
    sys.exit(main())
