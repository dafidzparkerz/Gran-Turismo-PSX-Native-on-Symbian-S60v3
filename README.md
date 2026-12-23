# Gran Turismo: native port for Symbian S60v3 and Nokia E6

Gran Turismo (PlayStation, 1997) running **natively on Symbian S60 3rd Edition phones**. This is not an emulator: the game's code, from the [turismo](https://github.com/virtualonno/turismo) decompilation, is compiled for the phone's ARM11 processor, and the PlayStation's graphics, geometry, sound, film, disc and memory card parts are replaced by code written for the phone.

There are two builds from the same source:

| Build | Phone | Screen |
|---|---|---|
| `GranTurismo_S60v3.sisx` | Nokia E72 and other S60 3rd Edition phones | 320x240 |
| `GranTurismo_E6_640x480.sisx` | Nokia E6 (Symbian^3) | 320x240 picture, enlarged to the full 640x480 screen by the graphics chip; touch launcher |

**No game data is included**, and no ready-made .sisx. You need your own disc image: US version 1.0 (SCUS-94194), 2352 byte sectors (`.bin` of a `.bin`/`.cue` pair).

## Features
- Software renderer in whole-number and ARM assembler code: no graphics chip or float unit needed on the E72
- Arcade and simulation mode, replays, films, music and sound effects
- The game's own saves, in a memory card file as PS1 emulators use it (`card1.mcr`)
- Launcher: 3D resolution, volume, FPS display, key settings
- 3D resolution 320x240, 288x216, 256x192 or 192x144: only the 3D part of a race gets smaller, instruments and text stay sharp
- When the phone is late, pictures are left out, so the race itself keeps its speed

## State
Version 1.0. The last build tried on a phone is 0.2, on a Nokia E72:

| 3D resolution | Race |
|---|---|
| 320x240 | 19 to 26 fps |
| 288x216 | 22 to 28 fps |
| 256x192 | 22 to 27 fps |
| 192x144 | 28 to 30 fps |

Version 1.0 adds shorter key delay in races and disc reading in the background. It has been tested on a PC build and an ARM11 emulator, not yet on a phone; neither has the E6 build.

In the title demo the cars move exactly as on the PlayStation: speed, steering and position of all six cars were compared with the original for 2617 steps without a difference.

Not tested yet: buying a car, licence tests, a whole championship, the credits, two players.

## Install
1. Make the folder `Data\gt` on the memory card (`E:\Data\gt`, on the E6 also the mass memory) and copy the `.bin` of your own disc into it. Any file name will do
2. Install the .sisx that fits the phone
3. Open "Gran Turismo" and choose PLAY GAME. Start skips the opening film

If something goes wrong, `log.txt` and `crash.txt` in `Data\gt` tell where.

## Keys (all can be changed in the launcher)
| Key | Action |
|---|---|
| D-pad | steer, menus |
| S or OK | gas, accept (X) |
| A, D or 0 | brake (Square) |
| E | hand brake (Circle) |
| Q or right soft key | reverse, back (Triangle) |
| W / R | gear down / up |
| T | view (Select) |
| Left soft key, P or Enter | pause (Start) |
| Call or H | FPS display |
| Volume keys | volume |
| Backspace | leave the game |

On the E6: P or Enter is pause, and Backspace twice within two seconds leaves the game.

## Build
Put turismo next to this folder as `../gtsrc`. It stays untouched: `tools/patches.py` holds every change, the changed copy goes to `build/gsrc`. Made with turismo at commit a835a11.

1. `git clone https://github.com/virtualonno/turismo ../gtsrc`
2. `tools/prepare.sh <disc.bin>` takes the pictures inside the programs from your own disc image
3. `python3 tools/art.py` draws the icon and the launcher pictures (nothing in them is from the game)
4. Put `SIGNKEY=<path of your .cer/.key without extension>` in `local.env`
5. `./build_symbian.sh` makes `dist/GranTurismo_S60v3.sisx`, `./build_symbian.sh e6` makes `dist/GranTurismo_E6_640x480.sisx`

Tools: GnuPoc with GCCE and the S60 3.2 SDK (`~/symbian/env.sh` sets the paths), clang of the Android NDK, Python 3 with Pillow, and the Unicorn library for the emulator in `pc/run.c`. The paths of the NDK and Unicorn are in `tools/build.py`, `pc/mk.sh` and `pc/arm.sh`.

## How it fits together
| Path | Contents |
|---|---|
| `tools/build.py`, `tools/patches.py` | compiles the game's five programs, and every change to them |
| `tools/asmc.py`, `tools/mips.py` | turn the MIPS assembler in the source into C |
| `src/layout/`, `tools/place.py` | the place of each variable: the game relies on neighbours |
| `src/hle.c` | interrupts, clock, pads, events, disc drive, memory card, change of program |
| `src/gpu.c` | graphics: display lists, triangles, low-resolution 3D |
| `src/gte.c` | geometry unit |
| `src/spu.c` | sound: voices, reverb, streamed music |
| `src/mdec.c` | films |
| `src/show.c` | picture to the screen |
| `symbian/src/main.cpp` | launcher, screen, sound output, keys, log |
| `symbian/src/e6gl.h` | Nokia E6: the graphics chip enlarges the picture |
| `pc/` | test program for Linux, random keys, ARM11 emulator with a time estimate |

A file `prof.on` in `Data\gt` switches a profiler on: it writes `prof.bin` after a race, and `tools/prof.py prof.bin <map file>` shows where the time went.

## License
turismo asks that work built on it carries its license: `LICENSE-VPL`. Headers from other projects: `THIRD_PARTY_NOTICES.md`.

Gran Turismo belongs to Sony Interactive Entertainment and Polyphony Digital. This is an unofficial fan project without any game files, not connected with them.
