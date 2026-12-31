#!/bin/sh
# run_test.sh FOLDER [seconds]: runs FOLDER/test.txt in PPSSPP without a window. Set PPSSPP to the program.
# The log and pictures land in FOLDER/ms/PSP/GAME/SKID
here=$(cd "$(dirname "$0")/.." && pwd); d=$(realpath "$1"); g=$d/ms/PSP/GAME/SKID
rm -rf "$g"; mkdir -p "$g" "$d/ms/PSP/SYSTEM" "$d/home"
cp "$here/EBOOT.PBP" "$d/test.txt" "$g/"; ln -s "$here/data" "$g/data"
cat > "$d/ms/PSP/SYSTEM/ppsspp.ini" <<I
[General]
FirstRun = False
CheckForNewVersion = False
[Graphics]
SoftwareRenderer = ${SOFT:-True}
[SystemParam]
PSPModel = ${MODEL:-1}
[Sound]
Enable = False
I
HOME=$d/home XDG_CONFIG_HOME=$d/home SDL_VIDEODRIVER=offscreen SDL_VIDEO_DRIVER=offscreen SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy \
  timeout "${2:-60}" "${PPSSPP:-ppsspp}" --memstick="$d/ms" --pause-menu-exit "$g/EBOOT.PBP" > "$d/out.txt" 2>&1
echo "ended with $?"; cat "$g/log.txt"
for f in "$g"/*.raw; do [ -e "$f" ] && python3 - "$f" <<'P'
import sys, numpy as np
from PIL import Image
a = np.fromfile(sys.argv[1], '<u2').reshape(272, 480).astype(int)
Image.fromarray(np.stack([(a & 31) * 255 // 31, (a >> 5 & 63) * 255 // 63, (a >> 11) * 255 // 31], 2).astype('u1')).save(sys.argv[1][:-3] + 'png')
P
done
