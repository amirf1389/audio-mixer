#!/usr/bin/env bash
# Build the AmF X1 1.0.1 Beta launch video (Bahasa Indonesia), fully automatic:
#   scripts/launch/make-launch-video.sh [LAUNCH_DIR] [OUT_DIR]
# LAUNCH_DIR defaults to docs/launch/beta-1.0.1 (scenes.txt there). Builds the console if needed, captures real offscreen
# screenshots in the scenes' language (#lang, default id), renders with scripts/launch/render-launch.py (espeak-ng voice,
# original music bed), then checks it with ffprobe and copies it into LAUNCH_DIR when under 20 MB.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
EP=${1:-$ROOT/docs/launch/beta-1.0.1}; EP=$(cd "$EP" && pwd)
OUT=${2:-${LAUNCH_OUT:-/tmp/amix-launch}}; BUILD=${AMIX_BUILD:-/tmp/amixbuild}
LANGC=$(sed -n 's/^#lang[[:space:]]*//p' "$EP/scenes.txt" | head -1); LANGC=${LANGC:-id}
SHOTS=${AMIX_SHOTS:-$OUT/shots-$LANGC}
mkdir -p "$OUT" "$SHOTS"
command -v espeak-ng >/dev/null || sudo -n apt-get install -y espeak-ng >/dev/null 2>&1 || apt-get install -y espeak-ng >/dev/null 2>&1 || echo "espeak-ng missing: captions and music only"
python3 -c 'import PIL, numpy' 2>/dev/null || pip install -q pillow numpy
if [ ! -x "$BUILD/amixos" ]; then
  cmake -S "$ROOT/native/amixos" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release >/dev/null
  cmake --build "$BUILD" -j"$(nproc)" >/dev/null
fi
NEED=$(grep -v '^#' "$EP/scenes.txt" | cut -d'|' -f1 | sed '/^$/d' | sort -u)
MISSING=0; for s in $NEED; do [ -f "$SHOTS/$s.png" ] || MISSING=1; done
if [ $MISSING = 1 ]; then (cd "$BUILD" && QT_QPA_PLATFORM=offscreen timeout 900 ./amixos --shots "$SHOTS" --lang "$LANGC" > "$SHOTS/log" 2>&1) || true; fi
for s in $NEED; do [ -f "$SHOTS/$s.png" ] || { echo "screenshot $s.png not produced (see $SHOTS/log)"; exit 2; }; done
MP4="$OUT/AmF-X1-1.0.1-beta-launch-$LANGC.mp4"
python3 "$ROOT/scripts/launch/render-launch.py" "$EP" "$SHOTS" "$MP4"
D=$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$MP4"); A=$(ffprobe -v error -select_streams a -show_entries stream=codec_name -of csv=p=0 "$MP4")
ffmpeg -v error -y -ss "$(python3 -c "print($D/2)")" -i "$MP4" -frames:v 1 "$OUT/launch-check.png"
echo "$MP4 duration=${D}s audio=$A size=$(du -h "$MP4" | cut -f1)"
python3 -c "import sys; sys.exit(0 if 40<=$D<=120 and '$A'=='aac' else 1)" || { echo "CHECK FAILED (want 40-120 s with AAC audio)"; exit 3; }
SZ=$(stat -c%s "$MP4"); if [ "$SZ" -lt 20000000 ]; then cp "$MP4" "$EP/"; echo "copied into $EP (under 20 MB)"; fi
