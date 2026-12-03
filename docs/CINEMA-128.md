# CINEMA 128

An object pan stage beside the stereo mix (MIX > CINEMA 128).

| | |
|---|---|
| Inputs | 128: a 7.1.2 **bed** (10 fixed channels: L R C LFE Lss Rss Lrs Rrs Ltm Rtm) and 118 **objects** |
| Object place | azimuth -180 .. 180 (0 front, + right), elevation -90 .. 90 (over and under), distance, spread, room send |
| Speakers | 2.0, 5.1, 5.1.2, 5.1.4, 7.1, 7.1.2, 7.1.4, 9.1.6 on device outputs from FIRST OUTPUT on |
| Headphones | two ears (the ear model of the console), joins the main mix before the master |
| Stage master | room reverb + decay, linked compressor, linked limiter at -1 dBFS, level, LFE level |
| Plug-ins | the first six rack slots of the input's strip, opened from the page |

Each input listens to one strip. A strip on the stage leaves the stereo mix; its fader, mute, solo, rack, meter and sends work as before.
Speaker sources appear on ROUTING as CINEMA 1 .. 16 (the layout's channel order). What the outputs carried before is given back when
SPEAKERS or the stage is switched off.

**AmF CINEMA PAN.vst3** (AmF X1 Extras, also copied to `Common Files\VST3`) is the single-channel form: stereo in, stereo out, the
programme placed on the full sphere for headphones (BINAURAL) or two speakers (STEREO), with ROOM, COMP, LIMIT and MASTER. The same
block is in the console's effect list as CINEMA PAN 3D (for a bus or the master; a strip is mono).

This is AMFB Audio's own renderer. It is not a Dolby Atmos renderer, is not licensed or certified by Dolby, and does not read or write
Dolby Atmos (ADM / DAMF) files.

Code: `engine/cpp/app/fx/cinema.hpp`, `fx_cinema.cpp`, `cinema_stage.hpp` (renderer), `Runtime::ObjectStage` (the hook in the audio
block), `native/amixos/src/Cinema.*` and `qml/CinemaPage.qml` (the console). Tests: `cinema_test`, `cinema_stage_test`, `vst3_test`
(the plug-in), `amixos --smoke`.
