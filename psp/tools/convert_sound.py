# convert_sound.py <folder of bake/sound> <out folder>: to 22050 Hz, 16 bit
import sys, os, glob, numpy as np; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from meshlib import File
R = 22050 / 48000; fo = File(); tot = 0
def conv(x, loop):
    n = int(round(len(x) * R)); pad = 256
    y = np.concatenate([x[-pad:], x, x[:pad]]) if loop else np.concatenate([np.zeros(pad), x, np.zeros(pad)])
    t = np.arange(n) * len(x) / n + pad; k = np.arange(-32, 33); b = np.floor(t).astype(int); f = t - b; o = np.zeros(n)
    fc = R * .92 # windowed sinc
    for j in k: d = j - f; w = np.where(np.abs(d) < 32, .5 + .5 * np.cos(np.pi * d / 32), 0); o += y[b + j] * np.sinc(d * fc) * fc * w
    return o
for f in sorted(glob.glob(sys.argv[1] + '/*.f32')):
    n = os.path.basename(f)[:-4]; x = np.fromfile(f, '<f4'); loop = n[:3] == 'eng' or n in ('squeal', 'scrub', 'music') or n[:6] == 'ground'
    y = conv(x, loop); pk = np.abs(y).max(); g = 1. if pk < 1 else 1 / pk
    if loop: y = np.append(y, y[0])
    fo.add(n, np.array([g and 1 / g], '<f4'), np.array([len(y)], '<i4'), np.clip(np.round(y * g * 32767), -32767, 32767).astype('<i2'))
    if n[:3] != 'eng' or n[-4:] in ('.0.1', '.4.1'): print(n, f'{len(y) / 22050:.2f} s, loudest {pk:.2f}, rms {np.sqrt((y ** 2).mean()):.3f}')
print('sound', fo.save(sys.argv[2] + '/sound.bin') >> 10, 'KB')
