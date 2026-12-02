# AmF X1 1.0.1 Beta · launch video (Indonesia)

`AmF-X1-1.0.1-beta-launch-id.mp4`: 1920x1080, H.264 + AAC, about 99 s, in Bahasa Indonesia.

- **Footage:** real offscreen screenshots of the console with the new SIMPLE look, taken with `amixos --shots DIR --lang id`.
- **Voice:** espeak-ng `id` voice (offline, synthetic).
- **Music:** original, synthesized by the renderer (pad, bass, soft pulse). It gets quieter while the voice speaks.
- **Subtitles:** `captions.id.srt`. **Script:** `script.md`.

To rebuild after editing `scenes.txt` (the format is the same as the tutorial episodes, plus a `#lang` line):

```
scripts/launch/make-launch-video.sh            # docs/launch/beta-1.0.1 -> /tmp/amix-launch, copied back here when under 20 MB
```

The script needs Qt 6 (to build the console for the screenshots), espeak-ng, ffmpeg, Pillow and numpy.
