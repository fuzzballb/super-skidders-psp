# Super Skidders for the PSP

The same game as the Windows version, rebuilt for the PSP: twelve tracks, ten cars, quick races, two championships and a time trial, pit stops, weapons, caravans and all three cameras. The driving is the PC game's own code (`../src/sim.c`). The picture, sound and menus were made anew, because the PC version's would need far more than a 333 MHz machine with 2 MB of video memory.

## Playing

You need a PSP with custom firmware, or the PPSSPP emulator. Copy the `PSP` folder from the zip to the root of the memory stick and start Super Skidders under Game. It works on every model; those with 64 MB of memory show sharper ground.

| Button | |
|---|---|
| Stick or arrows | Steer |
| R | Accelerate |
| L | Brake and reverse |
| ✕ | Handbrake |
| △ | Change camera |
| ○ | Fire (with weapons on) |
| □ | Next weapon (with weapons on) |
| START | Pause |

Settings and lap records are kept in `settings.txt` next to the game.

## Building

With the [PSP toolchain](https://github.com/pspdev/pspdev) installed: `make` builds `EBOOT.PBP`, and `make zip` packs it with the data. `tools/make_data.sh` makes everything in `data/` again from an export of the web version; how to make that export, and what else it needs, is at its top. The tracks' light is painted into their pictures there, so a change in the game's looks means running it again.

`tools/run_test.sh` runs a script of commands in PPSSPP without a window, and saves pictures and timings. The commands are in `src/test.c`.

## Smoothness

The game aims for 60 pictures a second. When one threatens to come late, nearby scenery switches to its simpler shapes sooner until it fits again. PPSSPP does not imitate the speed of a real PSP's graphics chip and memory. To measure on a real one, put an empty file `measure.txt` next to the game: every race then leaves a file such as `speed-track1-camera0.txt` with the times for each 20 metres. Laps 3 to 6 leave things out one at a time, to see what they cost.
