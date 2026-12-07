#!/usr/bin/env bash
# scripts/ci/check_sight_stream.sh <file.h264> <width> <height> <fps>
#
# ffprobe/ffmpeg checks that a sight stream meets the DJI-H264 rules that
# are inspectable without DJI's tool: codec/profile/resolution, level < 5.1,
# 4:2:0 progressive, no B frames, one reference, one slice group, I/P slices
# only, an IDR every <fps> frames starting at 0, clean ffmpeg decode, and one
# AUD per frame. Writes <file>.mp4 for viewing. Exits non-zero on failure.
set -euo pipefail

FILE="${1:?usage: check_sight_stream.sh <file.h264> <width> <height> <fps>}"
W="${2:?missing width}"
H="${3:?missing height}"
FPS="${4:?missing fps}"

fail() { echo "CHECK FAIL: $1" >&2; exit 1; }
need() { command -v "$1" >/dev/null 2>&1 || fail "$1 not found"; }
need ffprobe
need ffmpeg
need perl

[ -f "$FILE" ] || fail "$FILE not found"

# Re-mux for viewing first (avcC extradata also gives ffprobe more fields).
MP4="${FILE}.mp4"
if ! ffmpeg -y -v error -i "$FILE" -c copy "$MP4" 2>/dev/null; then
    ffmpeg -y -v error -i "$FILE" -c:v libx264 -preset fast "$MP4" || \
        fail "could not write $MP4"
fi

# Container-level sanity on the remuxed mp4.
STREAM=$(ffprobe -v error -select_streams v:0 -show_streams -of default=noprint_wrappers=1 "$MP4")
echo "$STREAM" | grep -q '^codec_name=h264' || fail "codec is not h264"
echo "$STREAM" | grep -q '^profile=.*Baseline' || fail "profile is not Baseline"
echo "$STREAM" | grep -q "^width=${W}$" || fail "width != $W"
echo "$STREAM" | grep -q "^height=${H}$" || fail "height != $H"
HAS_B=$(echo "$STREAM" | sed -n 's/^has_b_frames=//p' | head -1)
[ "$HAS_B" = "0" ] || fail "has_b_frames=$HAS_B (must be 0)"
echo "$STREAM" | grep -q '^pix_fmt=yuv420p' || fail "pixel format is not yuv420p"
echo "$STREAM" | grep -q '^field_order=progressive' || fail "not progressive"

# Bitstream-level checks via the trace_headers bitstream filter (SPS, PPS and
# every slice header, parsed field by field).
TRACE=$(ffmpeg -v verbose -i "$FILE" -c copy -bsf:v trace_headers -f null - 2>&1)
field() { echo "$TRACE" | sed -n "s/^.* $1 .*= //p" | head -1 | tr -d ' '; }
PIDC=$(field profile_idc);   LIDC=$(field level_idc)
REFS=$(field max_num_ref_frames)
FMO=$(field frame_mbs_only_flag)
NR0=$(field num_ref_idx_l0_default_active_minus1)
[ "$PIDC" = "66" ] || fail "SPS profile_idc=$PIDC (must be 66)"
[ "${LIDC:-99}" -lt 51 ] || fail "SPS level_idc=$LIDC (must be < 51)"
[ "$REFS" = "1" ] || fail "SPS max_num_ref_frames=$REFS (must be 1)"
[ "$FMO" = "1" ] || fail "SPS frame_mbs_only_flag=$FMO (must be 1)"
[ "$NR0" = "0" ] || fail "PPS num_ref_idx_l0_default_active_minus1=$NR0 (must be 0)"
echo "$TRACE" | grep -q ' num_ref_frames_in_pic_order_cnt_cycle ' && \
    fail "SPS has multiple reference frames in pic order"
# slice_type: 2/7 = I, 0/5 = P; 1/6 = B or anything else is a failure.
BAD=$(echo "$TRACE" | sed -n 's/^.* slice_type .*= //p' | tr -d ' ' | grep -vc '^\(0\|2\|5\|7\)$' || true)
[ "$BAD" = "0" ] || fail "$BAD slices are not I or P"
echo "$TRACE" | grep -q 'long_term_reference_flag *1' && fail "long-term reference used"

# Per-frame: key_frame + pict_type; IDR cadence every <fps> frames from frame 0.
FRAMES=$(ffprobe -v error -select_streams v:0 -show_frames \
         -show_entries frame=key_frame,pict_type -of csv=p=0 "$FILE" | tr -d '\r')
NFRAMES=$(echo "$FRAMES" | grep -c .)
[ "$NFRAMES" -gt 0 ] || fail "no frames decoded"
i=0
while IFS=, read -r kf pt; do
    [ "$pt" = "I" ] || [ "$pt" = "P" ] || fail "frame $i has pict_type $pt (I/P only)"
    if [ $((i % FPS)) -eq 0 ]; then
        [ "$kf" = "1" ] || fail "frame $i is not a keyframe (IDR every $FPS)"
    else
        [ "$pt" = "P" ] || fail "frame $i is $pt (P slices only between IDRs)"
    fi
    i=$((i + 1))
done <<< "$FRAMES"

# AUD count == frame count (the 6-byte pattern 00 00 00 01 09 10).
AUDS=$(perl -e 'local $/; open F,"<",$ARGV[0] or die; binmode F; $_=<F>; my $c=()=/\x00\x00\x00\x01\x09\x10/g; print "$c\n"' "$FILE")
[ "$AUDS" -eq "$NFRAMES" ] || fail "AUD count $AUDS != frame count $NFRAMES"

# Clean decode: every picture must decode. The DJI-mandated AUD at the END of
# each access unit makes ffmpeg's parser flag the trailing AUD as an empty
# access unit at EOF ("missing picture ... size 6" -> "Invalid data"); those
# lines are expected and filtered, anything else fails.
LOG=$(ffmpeg -v info -i "$FILE" -f null - 2>&1 || true)
DECODED=$(echo "$LOG" | sed -n 's/^frame= *\([0-9]*\).*/\1/p' | tail -1 | tr -d ' ')
[ "$DECODED" = "$NFRAMES" ] || fail "decoded $DECODED of $NFRAMES frames"
ERR=$(echo "$LOG" | grep -E 'error|Error|Invalid|missing|no frame' \
      | grep -vE 'missing picture in access unit|\] no frame!|Invalid data found when processing input|Error processing packet|Task finished with error code|Terminating thread' || true)
[ -z "$ERR" ] || fail "ffmpeg decode errors: $ERR"

echo "CHECK PASSED: $FILE (profile=$PIDC level=$LIDC ${W}x${H} refs=$REFS, ${NFRAMES} frames, ${AUDS} AUDs, IDR every ${FPS}, wrote $MP4)"
