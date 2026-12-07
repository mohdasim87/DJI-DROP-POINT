#!/usr/bin/env bash
# In-container install test for one DropPoint .deb profile (install-test-arm64).
# Runs inside arm64v8/ubuntu:20.04 with the repo's dist/, scripts/ci/ and
# tests/data/ mounted at /dist, /ci and /creds.
#
# Usage: install_test.sh <profile> <deb path in container> [credentials path]
#
# DP_TEST_ROOT (test-only): when set, every absolute path the script touches
# is redirected under it so the control flow can be dry-run off the arm64
# container with stub commands on PATH. CI never sets it.
set -euo pipefail
set -x

profile="$1"
DEB="$2"
CREDS="${3:-}"
ROOT="${DP_TEST_ROOT:-}"
CI_DIR="$(cd "$(dirname "$0")" && pwd)"

BIN="$ROOT/opt/droppoint/bin"
CFGDIR="$ROOT/opt/droppoint/config"
LOGD="$ROOT/var/log/droppoint"
ETC_CREDS="$ROOT/etc/droppoint/credentials.yaml"
TMPD="$ROOT/tmp"
mkdir -p "$TMPD"

export DEBIAN_FRONTEND=noninteractive

dpkg -i "$DEB"
"$BIN/droppoint" --version
"$BIN/droppoint" --list-kits

# ---- licensing --------------------------------------------------------------
# device code is deterministic on one machine (machine-id inside the container)
ID1="$("$BIN/droppoint" --device-id | grep -o 'DJI-[A-Z0-9-]*')"
ID2="$("$BIN/droppoint" --device-id | grep -o 'DJI-[A-Z0-9-]*')"
test -n "$ID1" && [ "$ID1" = "$ID2" ] || {
  echo "::error::--device-id not deterministic: '$ID1' vs '$ID2'"
  exit 1
}
# fresh install is inside the 30-day trial -> exit 0
"$BIN/droppoint" --license-status --config "$CFGDIR"
test $? -eq 0
# license roundtrip: droppoint-license (mounted, not shipped) makes a key for
# THIS machine's device code; install into a DP_TEST_ROOT sandbox so the real
# /etc stays untouched
LICTOOL="${DP_LICENSE_TOOL:-/dist/droppoint-license}"
# the shipped binary embeds the vendor's real public key, which CI cannot
# sign for — DP_LICENSE_PUBKEY_HEX swaps in the committed throwaway test key
# (tests/data/license_test_*.key) for this sandboxed roundtrip.
TESTPUB="$(cat /creds/license_test_public.key 2>/dev/null || true)"
if [ -x "$LICTOOL" ] && [ -n "$TESTPUB" ]; then
  LICROOT="$TMPD/licroot"
  mkdir -p "$LICROOT/etc/droppoint" "$LICROOT/var/lib/droppoint" \
           "$LICROOT/var/log/droppoint"
  cp /etc/machine-id "$LICROOT/etc/machine-id" 2>/dev/null || true
  "$LICTOOL" make --key /creds/license_test_private.key \
    --device "$ID1" --days 365 --out "$TMPD/test.lic"
  DP_TEST_ROOT="$LICROOT" DP_LICENSE_PUBKEY_HEX="$TESTPUB" \
    "$BIN/droppoint" --license-install "$TMPD/test.lic"
  DP_TEST_ROOT="$LICROOT" DP_LICENSE_PUBKEY_HEX="$TESTPUB" \
    "$BIN/droppoint" --license-status --config "$CFGDIR" \
    | grep -q 'status: licensed'
  # a license bound to a different device must be refused
  "$LICTOOL" make --key /creds/license_test_private.key \
    --device DJI-AAAAA-AAAAA-AAAAA --days 365 --out "$TMPD/wrong.lic"
  if DP_TEST_ROOT="$LICROOT" DP_LICENSE_PUBKEY_HEX="$TESTPUB" \
      "$BIN/droppoint" --license-install "$TMPD/wrong.lic" 2>/dev/null; then
    echo "::error::license for a different device was installed"
    exit 1
  fi
  # and an unsigned/garbage file must be refused too
  echo "DPL1-AAAA" > "$TMPD/garbage.lic"
  if DP_TEST_ROOT="$LICROOT" DP_LICENSE_PUBKEY_HEX="$TESTPUB" \
      "$BIN/droppoint" --license-install "$TMPD/garbage.lic" 2>/dev/null; then
    echo "::error::garbage license was installed"
    exit 1
  fi
else
  echo "::notice::droppoint-license or test pubkey not mounted — skipping license roundtrip"
fi
"$BIN/droppoint" --selftest --no-link --config "$CFGDIR" || {
  echo '::error::selftest failed — dumping report log if present'
  cat "$LOGD/selftest.txt" ./data/logs/selftest.txt 2>/dev/null || true
  exit 1
}
# the service runs as user 'droppoint' — the selftest must pass without root;
# widget files are per-process so log-dir ownership must not matter for them
runuser -u droppoint -- "$BIN/droppoint" \
  --selftest --no-link --config "$CFGDIR" | tee "$TMPD/st-$profile.log"
test "${PIPESTATUS[0]}" -eq 0 || {
  echo '::error::non-root selftest failed — dumping report log'
  cat "$LOGD/selftest.txt" 2>/dev/null || true
  exit 1
}
grep -q '\[OK\] widget files generated' "$TMPD/st-$profile.log"
grep -q '\[INFO\] drop kit:' "$TMPD/st-$profile.log"
# m4t expects the SDK certified chip on /dev/i2c-1: in a container with no I2C
# node the probe must exit 2 naming the missing device node
if [ "$profile" = m4t ]; then
  set +e
  "$BIN/droppoint" --check-auth-chip \
    --config "$CFGDIR" > "$TMPD/chip.log" 2>&1
  CHIP_RC=$?
  set -e
  test "$CHIP_RC" -eq 2
  grep -q 'device node' "$TMPD/chip.log"
fi
# m400 ships the generic-computer build (Raspberry Pi on E-Port V2); the
# Manifold 3 profile is the variants/ overlay droppoint-make-dpk applies
if [ "$profile" = m400 ]; then
  grep -q 'psdk_platform: "generic_linux"' "$CFGDIR/aircraft.yaml"
  grep -q 'companion computer: generic Linux' "$TMPD/st-$profile.log"
fi
# the USB gadget helper ships in both debs and is enabled by postinst —
# MODE comes from its site conf, bulk by default (the sight video link)
test -f "$ROOT/lib/systemd/system/droppoint-usb-gadget.service"
# postinst only enables units where systemd is running; the install-test
# container has none, so check the enable links only when it does
if [ -d /run/systemd/system ]; then
  test -e \
    "$ROOT/etc/systemd/system/multi-user.target.wants/droppoint-usb-gadget.service"
  test -e \
    "$ROOT/etc/systemd/system/multi-user.target.wants/droppoint.service"
fi
grep -q 'WantedBy=multi-user.target' \
  "$ROOT/lib/systemd/system/droppoint-usb-gadget.service"
grep -q '^MODE=bulk' "$ROOT/etc/droppoint/usb-gadget.conf"
# the sight video is on in both shipped profiles' self-test output
grep -q 'sight video: on' "$TMPD/st-$profile.log"
# the FunctionFS ep0 writer ships and can dump its descriptor blob
"$BIN/droppoint-ffs-init" --dump | tee "$TMPD/ffs-dump.log"
grep -q 'descriptors (66 bytes)' "$TMPD/ffs-dump.log"
if [ "$profile" = m400 ] || [ "$profile" = m4t ]; then
  # gadget dry-run, bulk mode: 2ca3:f001 + three ffs functions + fake endpoints
  GAD="$TMPD/gadget-bulk"
  mkdir -p "$GAD/configfs" "$GAD/udc" "$GAD/ffs" "$GAD/state"
  : > "$GAD/udc/dummy.0"
  printf 'MODE=bulk\n' > "$GAD/conf"
  DP_GADGET_CONF="$GAD/conf" DP_GADGET_CONFIGFS="$GAD/configfs" \
    DP_GADGET_UDC_DIR="$GAD/udc" DP_GADGET_FFS="$GAD/ffs" \
    DP_GADGET_STATE="$GAD/state" "$BIN/droppoint-usb-gadget" start
  grep -q '0x2ca3' "$GAD/configfs/droppoint/idVendor"
  grep -q '0xf001' "$GAD/configfs/droppoint/idProduct"
  test -d "$GAD/configfs/droppoint/functions/ffs.bulk1"
  test -d "$GAD/configfs/droppoint/functions/ffs.bulk2"
  test -d "$GAD/configfs/droppoint/functions/ffs.bulk3"
  test -e "$GAD/ffs/bulk1/ep1" && test -e "$GAD/ffs/bulk1/ep2"
  test -e "$GAD/ffs/bulk3/ep1" && test -e "$GAD/ffs/bulk3/ep2"
  DP_GADGET_CONF="$GAD/conf" DP_GADGET_CONFIGFS="$GAD/configfs" \
    DP_GADGET_UDC_DIR="$GAD/udc" DP_GADGET_FFS="$GAD/ffs" \
    DP_GADGET_STATE="$GAD/state" "$BIN/droppoint-usb-gadget" status
  DP_GADGET_CONF="$GAD/conf" DP_GADGET_CONFIGFS="$GAD/configfs" \
    DP_GADGET_UDC_DIR="$GAD/udc" DP_GADGET_FFS="$GAD/ffs" \
    DP_GADGET_STATE="$GAD/state" "$BIN/droppoint-usb-gadget" stop
  # and vcom mode: 2ca3:f002 + the ttyGS0 serial node
  GAD="$TMPD/gadget-vcom"
  mkdir -p "$GAD/configfs" "$GAD/udc" "$GAD/state"
  : > "$GAD/udc/dummy.0"
  : > "$GAD/ttyGS0"
  printf 'MODE=vcom\n' > "$GAD/conf"
  DP_GADGET_CONF="$GAD/conf" DP_GADGET_CONFIGFS="$GAD/configfs" \
    DP_GADGET_UDC_DIR="$GAD/udc" DP_GADGET_TTY="$GAD/ttyGS0" \
    DP_GADGET_STATE="$GAD/state" "$BIN/droppoint-usb-gadget" start
  grep -q '0xf002' "$GAD/configfs/droppoint/idProduct"
  DP_GADGET_CONF="$GAD/conf" DP_GADGET_CONFIGFS="$GAD/configfs" \
    DP_GADGET_UDC_DIR="$GAD/udc" DP_GADGET_TTY="$GAD/ttyGS0" \
    DP_GADGET_STATE="$GAD/state" "$BIN/droppoint-usb-gadget" stop
fi
# the shipped licences bundle is installed where the manual says
test -f "$ROOT/opt/droppoint/THIRD_PARTY_NOTICES.md"
# the report the ROOT run wrote must have been adopted into the log dir's
# ownership — the service user can overwrite it
runuser -u droppoint -- sh -c "test -w '$LOGD/selftest.txt'"
# alternating owners must keep working: root again, then the service user
"$BIN/droppoint" --selftest --no-link --config "$CFGDIR"
runuser -u droppoint -- "$BIN/droppoint" \
  --selftest --no-link --config "$CFGDIR"
"$BIN/droppoint_sim_main" --sim hover --profile "$CFGDIR" | tee "$TMPD/sim-$profile.log"
test "${PIPESTATUS[0]}" -eq 0
grep -Eq 'SUMMARY.*fired=1' "$TMPD/sim-$profile.log" || {
  echo '::error::hover sim did not fire for profile'
  cat "$TMPD/sim-$profile.log"
  exit 1
}
# the Manifold 3 customer flow as an unprivileged user: unpack the .deb,
# build the .dpk with the bundled tool, check it
if [ "$profile" = m400 ]; then
  echo '=== make-dpk ==='
  useradd -m customer 2>/dev/null || true
  MKD="$TMPD/mkdpk"
  mkdir -p "$MKD" && chown customer "$MKD"
  cp "$DEB" "$MKD/"
  runuser -u customer -- bash "$CI_DIR/make_dpk_customer.sh" "$MKD" "$CREDS"
  echo '=== end make-dpk ==='
fi
# upgrade-marker survival: site config edit, real credentials, and the log
# dir must all survive a reinstall
echo '# site edit marker' >> "$CFGDIR/payloads.yaml"
echo 'marker: survives' >> "$ETC_CREDS"
touch "$LOGD/marker_file"
dpkg -i "$DEB"
grep -q 'site edit marker' "$CFGDIR/payloads.yaml"
grep -q 'marker: survives' "$ETC_CREDS"
test -f "$LOGD/marker_file"
# removal: credentials + logs are site data, never removed
dpkg -r "droppoint-$profile"
test -f "$ETC_CREDS"
test -d "$LOGD"
echo "INSTALL TEST $profile PASSED"
