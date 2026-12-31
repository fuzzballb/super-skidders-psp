#!/bin/sh
# DAT=/path/to/psp.dat make_data.sh [out folder]: makes everything in data/ from an export of the web version and the PC game's sources.
# Make that export first (about 120 MB, so it is not kept here). It needs node, Chrome and a copy of the web version:
#   node tools/export.js /path/to/super-skidders-3d /path/to/psp.dat psp
# build/skidders.dat will not do: it is the PC game's, without the pit lanes, the crew and the six newer tracks.
# Needs gcc, OpenGL with EGL, python3 with numpy and Pillow, and meshoptimizer as a shared library:
#   MESHOPT=/path/to/libmeshopt.so
set -e
dat=$(realpath "${DAT:?set DAT to the export, see the top of this file}"); cd "$(dirname "$0")/.."; out=${1:-data}; w=$(mktemp -d); trap 'rm -rf "$w"' EXIT
mkdir -p "$out" bake/gen; sh bake/build.sh
# the PC game's sound maker, without the parts that need Windows
{ echo 'static bool snd_alive = true, sound_on = true; static int snd_cs;'; sed -n '6,7p;10,269p' ../src/audio.c | sed 's/look\.wet/look_wet/'; } > bake/gen/audio_part.c
gcc -w -O2 -std=gnu17 -Ibake -o bake/gen/sound bake/sound.c -lm
mkdir "$w/s"; (bake/gen/sound "$w/s" && python3 tools/convert_sound.py "$w/s" "$out") > "$w/sound.log" 2>&1 & a=$!
python3 tools/convert_common.py "$dat" "$out" src ui > "$w/ui.log" 2>&1 & b=$!
p=; for k in 0 1 2 3; do python3 tools/convert_common.py "$dat" "$out" src cars $k 4 > "$w/cars$k.log" 2>&1 & p="$p $!"; done
for q in $a $b $p; do wait $q || { cat "$w"/*.log; exit 1; }; done
for g in '0 1 2' '3 4 5' '6 7 8' '9 10 11'; do p=; for l in $g; do (python3 tools/convert_track.py "$dat" "$w" "$out" $l trees && OMP_NUM_THREADS=${T:-4} bake/gen/bake "$dat" "$w" $l 500 && python3 tools/convert_track.py "$dat" "$w" "$out" $l pack) > "$w/track$l.log" 2>&1 & p="$p $!"; done
for q in $p; do wait $q || { cat "$w"/track*.log; exit 1; }; done; done
tail -qn1 "$w"/track*.log
