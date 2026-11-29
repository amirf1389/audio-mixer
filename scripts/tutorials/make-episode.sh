#!/usr/bin/env bash
# Build one AmF X1 tutorial episode, fully automatic:
#   scripts/tutorials/make-episode.sh N [OUT_DIR]
# Reads docs/tutorials/episodes/epNN-*/scenes.txt (one scene per line: shot|x,y,w,h|narration;
# shot = a PNG name from `amixos --shots`, box in 1380x860 screenshot pixels or "-").
# Builds the console (if needed), captures real offscreen screenshots, speaks the narration with
# espeak-ng (offline), renders highlights/zoom/captions/title cards, writes script.md + captions.srt,
# encodes 1920x1080 H.264 + AAC, then checks it with ffprobe and saves a check frame.
set -euo pipefail
N=$(printf '%02d' "$((10#${1:?episode number}))")
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
EP=$(ls -d "$ROOT"/docs/tutorials/episodes/ep"$N"-* 2>/dev/null | head -1)
[ -n "$EP" ] || { echo "no docs/tutorials/episodes/ep$N-*/scenes.txt"; exit 1; }
OUT=${2:-${TUTORIAL_OUT:-/tmp/amix-tutorials}}; BUILD=${AMIX_BUILD:-/tmp/amixbuild}; SHOTS=${AMIX_SHOTS:-$OUT/shots}
mkdir -p "$OUT" "$SHOTS"
command -v espeak-ng >/dev/null || sudo -n apt-get install -y espeak-ng >/dev/null 2>&1 || apt-get install -y espeak-ng >/dev/null 2>&1 || echo "espeak-ng missing: captions only"
python3 -c 'import PIL' 2>/dev/null || pip install -q pillow
if [ ! -x "$BUILD/amixos" ]; then
  cmake -S "$ROOT/native/amixos" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release >/dev/null
  cmake --build "$BUILD" -j"$(nproc)" >/dev/null     # all targets: --shots needs the test VST3 too
fi
NEED=$(cut -d'|' -f1 "$EP/scenes.txt" | grep -v '^#' | sort -u)
MISSING=0; for s in $NEED; do [ -f "$SHOTS/$s.png" ] || MISSING=1; done
if [ $MISSING = 1 ]; then (cd "$BUILD" && QT_QPA_PLATFORM=offscreen timeout 900 ./amixos --shots "$SHOTS" > "$SHOTS/log" 2>&1) || true; fi
for s in $NEED; do [ -f "$SHOTS/$s.png" ] || { echo "screenshot $s.png not produced (see $SHOTS/log)"; exit 2; }; done
MP4="$OUT/$(basename "$EP").mp4"
python3 "$ROOT/scripts/tutorials/render.py" "$EP" "$SHOTS" "$MP4"
D=$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$MP4"); A=$(ffprobe -v error -select_streams a -show_entries stream=codec_name -of csv=p=0 "$MP4")
ffmpeg -v error -y -ss "$(python3 -c "print($D/2)")" -i "$MP4" -frames:v 1 "$OUT/$(basename "$EP")-check.png"
echo "$MP4 duration=${D}s audio=$A size=$(du -h "$MP4" | cut -f1)"
python3 -c "import sys; sys.exit(0 if 60<=$D<=120 and '$A'=='aac' else 1)" || { echo "CHECK FAILED (want 60-120 s with AAC audio)"; exit 3; }
SZ=$(stat -c%s "$MP4"); if [ "$SZ" -lt 20000000 ]; then cp "$MP4" "$EP/"; echo "copied into $EP (under 20 MB)"; fi
