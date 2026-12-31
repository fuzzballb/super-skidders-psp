# convert_track.py <skidders.dat> <baked folder> <out folder> <track 0-11> [trees|pack]
#   trees: lists the trees bake has to paint.  pack: makes the PSP file
import sys, os; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from sskd import *; from meshlib import *
HS, HN, WATER = .41, 501, 3.0
def mats_of(p, d): return np.frombuffer(p.blob(d.instBlob), '<f4').reshape(-1, 4, 4).transpose(0, 2, 1).astype('f8') if d.inst else np.eye(4)[None]
def world(T):
    o = []
    for d in T: o.append(d.local.astype('f8') if d.parent < 0 else o[d.parent] @ d.local)
    return o
def tex_img(p, i): t = p.texs[i]; return np.frombuffer(p.blob(t.blob), 'u1').reshape(t.h, t.w, 4)
def geo_mesh(p, g, m=None):
    pos = p.attr(g, 'position'); M = p.mats[m] if m is not None else None
    n = p.attr(g, 'normal'); uv = p.attr(g, 'uv'); c = p.attr(g, 'color')
    if n is None: n = np.tile([0, 1, 0], (len(pos), 1))
    c = np.ones((len(pos), 3)) if c is None else c[:, :3]
    if M is not None: c = c * (M.color if M.map < 0 or uv is None else M.color)
    if uv is None: uv = np.zeros((len(pos), 2))
    elif M is not None and 'mapTransform' in M.uni: t = M.uni['mapTransform'].reshape(3, 3).T; uv = (np.c_[uv, np.ones(len(uv))] @ t.T)[:, :2]
    q = Mesh(pos, n, c, uv, p.index(g))
    return arches(q, M.uni['uArch']) if M is not None and 'uArch' in M.uni else q
def arches(m, a): # the PC game's paint shader leaves out the paint around the wheels; here it is cut out of the shape
    p = m.pos; s = np.minimum(np.abs(p[:, 2]) - .47, a[3] - np.minimum(np.hypot(p[:, 0] - a[0], p[:, 1] - a[2]), np.hypot(p[:, 0] - a[1], p[:, 1] - a[2])))
    ix = m.ix.reshape(-1, 3); out = s[ix] > 0; n = out.sum(1); keep = [ix[n == 0]]; V = np.concatenate([m.pos, m.nrm, m.col, m.uv], 1); new = [V]; at = len(V)
    for k in (1, 2):
        t = ix[n == k]; o = out[n == k] if k == 1 else ~out[n == k]
        if not len(t): continue
        r = o.argmax(1); j = np.arange(len(t)); a0, b0, c0 = t[j, r], t[j, (r + 1) % 3], t[j, (r + 2) % 3] # a0 is alone on its side
        cut = lambda u, v: V[u] + (V[v] - V[u]) * (s[u] / (s[u] - s[v]))[:, None]
        new += [cut(a0, b0), cut(a0, c0)]; x = at + j; y = x + len(t); at += 2 * len(t)
        keep += [np.stack([x, b0, c0], 1), np.stack([x, c0, y], 1)] if k == 1 else [np.stack([a0, x, y], 1)]
    V = np.concatenate(new); return Mesh(V[:, :3], V[:, 3:6], V[:, 6:9], V[:, 9:], np.concatenate(keep)).pack()
def tree_kinds(p, L): # the trees with models: what they are made of, and where they stand
    T = p.tree(f'L{L}.nature'); W = world(T); K = {}; kids = {}
    for i, d in enumerate(T):
        if d.geo >= 0 and d.parent >= 0 and T[d.parent].tag in ('near', 'low'): kids.setdefault(d.parent, []).append(d)
    for q, l in kids.items():
        g = {}
        for d in l: M = mats_of(p, d); g.setdefault(M[:, :3, 3].tobytes(), []).append(d)
        for v in g.values(): K.setdefault((T[q].tag, tuple((d.geo, d.mat) for d in v)), []).append(W[q] @ mats_of(p, v[0]))
    return [(k, np.concatenate(v)) for k, v in sorted(K.items(), key=lambda x: x[0][0], reverse=True)]
def kind_box(p, k):
    q = np.concatenate([p.attr(g, 'position') for g, _ in k[1]]); r = np.hypot(q[:, 0], q[:, 2]).max(); return r, q[:, 1].min(), q[:, 1].max()
def view_box(p, k, v): r, a, b = kind_box(p, k); el = .12 if v else .74; return r, (b - a) / 2 * np.cos(el) + r * np.sin(el), (a + b) / 2
def main():
    p = Pak(sys.argv[1]); bk, out, L, what = sys.argv[2], sys.argv[3], int(sys.argv[4]), sys.argv[5]
    kinds = tree_kinds(p, L)
    if what == 'trees':
        with open(f'{bk}/trees.{L}.txt', 'w') as f:
            for i, (k, _) in enumerate(kinds):
                for v in (0, 1): hw, hh, cy = view_box(p, k, v); f.write(f"{i} 0 {cy} 0 {hw} {hh} {v} {len(k[1])} " + ' '.join(f'{g} {m}' for g, m in k[1]) + '\n')
        return
    A = lambda n: p.arr(f'L{L}.{n}'); look = Look(A('look')); look.stars = A('extra')[1]; look.lamps = A('extra')[4:7]; fo = File(); say = [f'track {L + 1}:']
    f4 = lambda a: np.asarray(a, '<f4')
    for n in 'path pathN pathT curv kerb elev line speed deck bridge ramps rail gates flags look pit extra'.split(): fo.add(n, f4(A(n)))
    h = A('height'); fo.add('height', np.round((h + 16) * 512).astype('<u2'))
    hw = np.maximum(h, WATER).reshape(HN, HN) * HS; ww = A('look')[-1] if A('look')[-1] > .5 else 0
    wy = float([d for d in p.tree(f'L{L}.outer') if d.tag == 'water'][0].local[1, 3])
    hw = np.maximum(h.reshape(HN, HN) * HS, wy)
    halfW, wall = A('look')[25], A('look')[26]
    ground(p, L, bk, fo, hw, A, halfW, say)
    sky(look, fo); fog = look.tone(look.fog); amb = look.tone(look.light([[0, 1, 0], [0, -1, 0], [1, 0, 0], [0, 0, 1]], 0) + (look.lamps * .25 if look.stars else 0)); full = look.tone(look.light([look.sun]))
    g3 = np.memmap(f'{bk}/ground.{L}', 'u1', 'r', shape=(10, 10, 512, 512, 3))[:, :, ::32, ::32].mean((0, 1, 2, 3)) / 255
    fo.add('light', f4(np.concatenate([fog, amb[0], amb[1], full[0], look.sun, [look.fogD], g3])))
    props(p, L, look, fo, say, wall)
    if ('tree', f'L{L}.city') in p.ents: city(p, L, look, fo, say, A('extra')[3])
    trees(p, L, bk, look, kinds, fo, say)
    n = fo.save(f'{out}/track{L + 1}.bin')
    print(' '.join(say), f'| {n / 1e6:.1f} MB:', ', '.join(f'{k} {len(d) >> 10}K' for k, d in fo.c if len(d) > 60000), flush=True)
def ground(p, L, bk, fo, hw, A, halfW, say):
    ys, xs = np.mgrid[0:HN, 0:HN]; pos = np.stack([xs * .4, hw, ys * .4], -1).reshape(-1, 3).astype('f4')
    k = (ys[:-1, :-1] * HN + xs[:-1, :-1]).reshape(-1); ix = np.stack([k, k + HN, k + 1, k + 1, k + HN, k + HN + 1], 1).astype('u4')
    z = np.zeros_like(pos); one = np.zeros((len(pos), 2), 'f4')
    lods = []
    path = A('path').reshape(-1, 2); near = np.zeros((100, 100), bool)
    dk = A('deck')
    d = np.full((400, 400), 99.); gy, gx = np.mgrid[0:400, 0:400] * .5 + .25
    for q, e in zip(path[::2], dk[::2]):
        if not e: d = np.minimum(d, np.hypot(gx - q[0], gy - q[1]))
    if len(A('pit')): # the pit lane is looked at from close by too
        s0, side = A('pit'); N = A('pathN').reshape(-1, 2); st = A('look')[27]
        for s in np.arange(4, 72, 1.): i = int((s0 + s) / st) % len(path); q = path[i] + N[i] * side * (A('look')[26] + 4.4); d = np.minimum(d, np.hypot(gx - q[0], gy - q[1]))
    for err in (.045, .16):
        m = Mesh(pos, z, z, one, ix); o = np.zeros(ix.size, 'u4'); e = F(); w = np.zeros(1, 'f4')
        # land far from the road may be rougher: its heights count for less
        n = _simp(m, o, err); t = o[:n].reshape(-1, 3); lods.append(pos[t]) # triangles as points
    tiles = []; V = bytearray(); I = bytearray(); X = bytearray(); X2 = bytearray(); cnt = [0, 0]; big = 0
    T = [[cut(t, 20.) for t in (l,)][0] for l in lods]
    g = np.memmap(f'{bk}/ground.{L}', 'u1', 'r', shape=(10, 10, 512, 512, 3))
    for ty in range(10):
        for tx in range(10):
            c = np.array([tx * 20 + 10, 0, ty * 20 + 10.]); lo = min(q[ty * 10 + tx][..., 1].min() for q in T); hi = max(q[ty * 10 + tx][..., 1].max() for q in T); c[1] = (lo + hi) / 2
            r = float(np.sqrt(200 + (hi - lo) ** 2 / 4)); rec = []
            for li, q in enumerate(T):
                t = q[ty * 10 + tx]; v = t.reshape(-1, 3)
                a = np.zeros(len(v), [('uv', '<u2', 2), ('p', '<i2', 3)]); a['p'] = np.round((v - c) / SC * 32768); a['uv'] = np.round(np.clip((v[:, [0, 2]] - [tx * 20, ty * 20]) / 20, 0, 1) * 32768)
                u, k = np.unique(a, return_inverse=True); j = k.reshape(-1, 3); j = j[(j[:, 0] != j[:, 1]) & (j[:, 1] != j[:, 2]) & (j[:, 0] != j[:, 2])]; cnt[li] += len(j)
                j, st = strip(j.reshape(-1), len(u))
                while len(V) % 16: V += b'\0'
                while len(I) % 16: I += b'\0'
                rec += [len(V), len(I), len(j), st | len(u) << 1]; V += u.tobytes(); I += j.astype('<u2').tobytes()
            sz = 512 if d[ty * 40:ty * 40 + 40, tx * 40:tx * 40 + 40].min() < halfW + 1.5 else 256; big += sz == 512
            im = np.ascontiguousarray(g[ty, tx])
            fine = 0xffffffff
            if sz == 512: fine = len(X2); X2 += dxt1(im)
            im = mips(im, 256)[-1]
            while len(X) % 64: X += b'\0'
            tiles.append(struct.pack('<4f8III', *c, r, *rec, len(X), fine)); X += b''.join(dxt1(q) for q in mips(im, 32))
    fo.add('ground.t', *tiles); fo.add('ground.v', bytes(V)); fo.add('ground.i', bytes(I)); fo.add('ground.x', bytes(X)); fo.add('ground.hi', bytes(X2)); say.append(f'ground {cnt} tris, {big} fine tiles;')
    # the land around the map, with a hole where the map is
    t = []
    for q in p.tree(f'L{L}.outer'):
        if q.tag == 'water': continue
        v = p.attr(q.geo, 'position'); j = p.index(q.geo).reshape(-1, 3); v = v @ q.local[:3, :3].T + q.local[:3, 3]; t.append(v[j])
    t = np.concatenate(t); wy = hw.min(); wy = float([d for d in p.tree(f'L{L}.outer') if d.tag == 'water'][0].local[1, 3]); t[..., 1] = np.maximum(t[..., 1], wy)
    c = t.mean(1); keep = (np.abs(c[:, [0, 2]] - 100).max(1) < 620) & ~(np.abs(c[:, [0, 2]] - 100).max(1) < 96); t = t[keep]; t[..., 1] -= .25 * (np.abs(t[..., [0, 2]] - 100).max(-1) < 101)
    m = Mesh(t.reshape(-1, 3), np.zeros((len(t) * 3, 3)), np.zeros((len(t) * 3, 3)), np.zeros((len(t) * 3, 2)), np.arange(len(t) * 3)).weld(1e-3)
    o = np.zeros(len(m.ix), 'u4'); n = _simp(m, o, 1e9, 1500); m.ix = o[:n].copy(); m = m.pack()
    q = np.clip((m.pos[:, [0, 2]] - 100) / 1000 + .5, .001, .999); c = m.pos[m.ix.reshape(-1, 3)].mean(1); quad = (c[:, 0] > 100) + 2 * (c[:, 2] > 100)
    P_ = Pool(); m.uv = q.astype('f4')
    for k in range(4): a = Mesh(m.pos, m.nrm, m.col * 0 + 1, m.uv, m.ix.reshape(-1, 3)[quad == k]).pack(); P_.group(a, [100, 0, 100], 0, sc=1024.)
    P_.add(fo, 'outer'); say.append(f'around {P_.tris};')
    im = np.fromfile(f'{bk}/outer.{L}', 'u1').reshape(1024, 1024, 4)[..., :3].astype('f4')
    # the land outside was painted without grass: near the map it takes over the colour of the map's own edge
    e = g[:, :, ::16, ::16].transpose(0, 2, 1, 3, 4).reshape(320, 320, 3).astype('f4'); yy, xx = np.mgrid[0:1024, 0:1024]; X, Z = (xx + .5) / 1.024 - 400, (yy + .5) / 1.024 - 400; far = np.maximum(np.maximum(-X, X - 200), np.maximum(-Z, Z - 200))
    ex, ez = (np.clip(v * 1.6, 0, 319).astype(int) for v in (X, Z)); soft = np.array(Image.fromarray(e.astype('u1')).filter(ImageFilter.BoxBlur(9)), 'f4'); near = (far > -3) & (far < 70)
    own = np.array(Image.fromarray(im.astype('u1')).filter(ImageFilter.BoxBlur(9)), 'f4') # colours just outside, at the nearest point of the edge
    cx, cz = (np.clip(np.where((v > 0) & (v < 200), v, np.where(v <= 0, -10, 210)) * 1.024 + 409.6, 0, 1023).astype(int) for v in (X, Z)); k = np.clip(soft[ez, ex] / np.maximum(own[cz, cx], 4), .5, 2); w = np.clip(1 - np.maximum(far, 0) / 70, 0, 1)[..., None] ** 1.5
    im = np.where(near[..., None], im * (1 + (k - 1) * w), im); im = np.clip(im, 0, 255).astype('u1'); fo.add('outer.x', *[dxt1(q) for q in mips(mips(np.ascontiguousarray(im), 512)[-1], 32)])
def _simp(m, o, err, target=0, rim=None):
    e = F(); w = np.zeros(1, 'f4'); a = np.zeros((len(m.pos), 1), 'f4')
    import meshlib
    return meshlib._l.meshopt_simplifyWithAttributes(_q(o), _q(m.ix), S(len(m.ix)), _q(m.pos), S(len(m.pos)), S(12), _q(a), S(4), _q(w), S(1), None if rim is None else _q(rim.astype('u1')), S(target * 3), F(err), 4, ctypes.byref(e))
def _q(a): return a.ctypes.data_as(P)
def cut(t, s): # triangles cut along the lines of a 10 by 10 grid
    for ax in (0, 2):
        for g in np.arange(1, 10) * s:
            x = t[..., ax] - g; sp = (x.min(1) < -1e-4) & (x.max(1) > 1e-4); keep = t[~sp]; new = []
            for q, d in zip(t[sp], x[sp]):
                for sg in (1, -1):
                    pl = []
                    for i in range(3):
                        a, b, da, db = q[i], q[(i + 1) % 3], d[i] * sg, d[(i + 1) % 3] * sg
                        if da >= 0: pl.append(a)
                        if (da > 0 > db) or (da < 0 < db):
                            # the same point whichever way round the edge is walked
                            if tuple(a) > tuple(b): a, b, da, db = b, a, db, da
                            r = a + (b - a) * (da / (da - db)); r[ax] = g; pl.append(r)
                    for i in range(1, len(pl) - 1): new.append([pl[0], pl[i], pl[i + 1]])
            t = np.concatenate([keep, np.array(new, t.dtype).reshape(-1, 3, 3)])
    c = np.clip((t.mean(1)[:, [0, 2]] / s).astype(int), 0, 9); k = c[:, 1] * 10 + c[:, 0]
    return [t[k == i] for i in range(100)]
def sky(look, fo):
    W, H = 512, 128; a = (np.arange(W) + .5) / W * 2 * np.pi; e = ((np.arange(H) + .5) / H) ** 1.5 * np.pi / 2
    d = np.stack([np.cos(e)[:, None] * np.cos(a), np.repeat(np.sin(e)[:, None], W, 1), np.cos(e)[:, None] * np.sin(a)], -1)
    fo.add('sky', dxt1((look.tone(look.sky(d)) * 255 + .5).astype('u1')))
def city(p, L, look, fo, say, lit): # houses beyond the map, in eight directions. Their windows are one small repeating picture
    d = next(d for d in p.tree(f'L{L}.city') if d.geo >= 0); cols = np.frombuffer(p.blob(d.colBlob), '<f4').reshape(-1, 3); r = np.random.default_rng(L); by = {}
    g = geo_mesh(p, d.geo, d.mat); ix = g.ix.reshape(-1, 3); g.ix = ix[g.nrm[ix[:, 0], 1] > -.5].reshape(-1).copy() # nobody sees the bottom
    for M, c in zip(mats_of(p, d), cols):
        s = np.linalg.norm(M[:3, :3], axis=0); m = g.at(M); w = np.where(np.abs(g.nrm[:, 0]) > .5, s[2], s[0])
        m.uv = np.where(np.abs(g.nrm[:, 1:2]) < .5, g.uv * np.round(np.c_[w / 1.9, np.full(len(w), s[1] / 2.1)]) / 8, .004).astype('f4')
        m.col = np.clip(.62 + .38 * np.tile(c / c.max(), (len(m.pos), 1)), 0, 1); by.setdefault(int((np.arctan2(M[2, 3] - 100, M[0, 3] - 100) / np.pi + 1) * 4) % 8, []).append(m)
    P_ = Pool(); wall = look.tone((look.light([[1, 0, 0]], 0)) * .2)[0]; im = np.tile(wall, (64, 64, 1)); dark = look.tone(look.zen * .5 + .004); n = []
    for y in range(8):
        for x in range(8): im[y * 8 + 2:y * 8 + 6, x * 8 + 2:x * 8 + 6] = look.tone(np.array([1, .68, .34] if r.random() < .72 else [.75, .88, 1.]) * (.35 + .9 * r.random())) if r.random() < lit else dark
    for q in range(8):
        a = len(P_.g)
        if q in by: m = join(by[q]); P_.group(m, [100, 0, 100], 0, 0, m.col, sc=1024., uvs=float(np.ceil(m.uv.max())))
        n += [a, len(P_.g) - a]
    P_.add(fo, 'city'); fo.add('city.r', np.array(n, '<u2')); fo.add('city.x', clut8(np.concatenate([(im * 255 + .5).astype('u1'), np.full((64, 64, 1), 255, 'u1')], -1))); say.append(f'city {P_.tris};')
RICH = {13: (256, 256), 14: (128, 64), 15: (64, 32), 89: (32, 64), 90: (64, 64), 87: (32, 32), 86: (64, 64), 20: (256, 128), 94: (256, 128), 126: (256, 128), 93: (128, 256), 17: (64, 64)} # maps worth keeping on a PSP; the rest become plain colours
def props(p, L, look, fo, say, wall):
    ref = look.light([look.sun])[0]; tex = []; texd = {}
    def tex_id(m):
        if m not in texd:
            w, h = RICH.get(m, (512, 32)); im = shrink(tex_img(p, m), w, h, True); rgb = look.tone(lin(im[..., :3] / 255) * ref); im = np.concatenate([(rgb * 255 + .5).astype('u1'), im[..., 3:]], -1)
            texd[m] = len(tex); tex.append((w, h, clut8(im)))
        return texd[m]
    mean = {}
    def mean_col(m):
        if m not in mean: im = tex_img(p, m)[::4, ::4]; a = im[..., 3:] / 255.; mean[m] = (lin(im[..., :3] / 255) * a).sum((0, 1)) / max(a.sum(), 1e-3)
        return mean[m]
    cells = {}; stats = {}; lo_cells = {}; fade = {}; lamps = []; flags = []; wag = []
    def put(store, mid, M, m, mt):
        # shares triangles out over the squares, keyed by texture and two-sidedness
        keep = mt.map in RICH or (mt.map >= 0 and p.texs[mt.map].h == 160)
        if keep: k = tex_id(mt.map); us = max(1., np.ceil(m.uv.max())); m = Mesh(m.pos, m.nrm, m.col, m.uv - np.floor(m.uv.min(0) + 1e-3), m.ix)
        else:
            k = -1
            if mt.map >= 0: m = Mesh(m.pos, m.nrm, m.col * mean_col(mt.map), m.uv, m.ix)
        c = m.pos[m.ix.reshape(-1, 3)].mean(1); t = np.clip(c[:, [0, 2]] // 20, 0, 9).astype(int); t = t[:, 1] * 10 + t[:, 0]
        for q in np.unique(t): store.setdefault((int(q), k, int(mt.side == 2)), []).append((Mesh(m.pos, m.nrm, m.col, m.uv, m.ix.reshape(-1, 3)[t == q]).pack(), mt))
    def level(g, mt, n): # target triangles near and far, by what it is
        if n == 224: return 14, 6      # tyre
        if n == 368: return 18, 6      # spectator
        if n == 440: return 0, 0       # start lamps are drawn by the game
        if n == 500: return 40, 14     # rock
        if n <= 12: return n, 0 if mt.map < 0 and n == 12 else n
        return None
    for tr in ('side', 'bridges', 'nature'):
        T = p.tree(f'L{L}.{tr}'); W = world(T)
        for i, d in enumerate(T):
            if d.geo < 0: continue
            mt = p.mats[d.mat]; n = len(p.index(d.geo)) // 3; par = T[d.parent].tag if d.parent >= 0 else ''
            if tr == 'nature' and (par in ('near', 'low', 'far') or n == 2): continue
            if d.tag[:3] == 'red' or d.tag[:5] == 'green':
                q = p.attr(d.geo, 'position'); c = (q.max(0) + q.min(0)) / 2; lamps.append([*(W[i] @ [*c, 1])[:3], np.abs(q - c).max(), float(d.tag[-1]) + (0 if d.tag[0] == 'r' else 10)]); continue
            m = geo_mesh(p, d.geo, d.mat); Ms = W[i] @ mats_of(p, d)
            if d.tag == 'wheels': wheel = (m.simplify(20), mt); continue
            if par == 'wagon':
                if len(wag) == 0 or wag[-1][0] != d.parent: wag.append((d.parent, []))
                wag[-1][1].append((m.simplify(max(4, min(90, n // 36))).at(d.local.astype('f8')) if n > 60 else m.at(d.local.astype('f8')), mt, T[d.parent].local)); continue
            if d.tag == 'flags': flags = [(m.simplify(24).at(M), mt) for M in Ms]; continue
            lv = level(d.geo, mt, n); sl = lv is not None and n in (224, 368)
            if n > 700 and mt.map < 0 and len(Ms) == 1 and len(sh := shapes(m)) >= 4 and n / len(sh) > 90: # the gear behind the pit wall is one big object: every tyre and drum by itself, it is never seen from close by
                hi, lo = join([q.simplify(16) for q in sh]), join([boxed(q) for q in sh]); say.append(f'gear {n} > {hi.tris}/{lo.tris} in {len(sh)};')
            elif lv is None: hi, lo = m.simplify(max(60, n // 4), .04, absolute=False), m.simplify(max(6, n // 26), .35, absolute=False)
            elif n <= 12:
                if n == 12 and max(np.ptp(m.pos[:, 0]), np.ptp(m.pos[:, 2])) < .15 and np.ptp(m.pos[:, 1]) > .5: f = m.pos[m.ix.reshape(-1, 3)]; g = np.cross(f[:, 1] - f[:, 0], f[:, 2] - f[:, 0]); m = Mesh(m.pos, m.nrm, m.col, m.uv, m.ix.reshape(-1, 3)[np.abs(g[:, 1]) < .5 * np.linalg.norm(g, axis=1)]).pack() # posts: nobody sees the ends
                hi, lo = m, m if lv[1] else None
            else: hi, lo = m.simplify(lv[0], sloppy=False), m.simplify(lv[1], sloppy=True)
            col = np.frombuffer(p.blob(d.colBlob), '<f4').reshape(-1, 3) if d.colBlob >= 0 else None
            if n == 224 and np.abs(Ms[:, 1, 1]).min() > .9: # tyres stand in stacks: one shape for each, and only one where the PC game has two in the same place
                c = Ms[:, :3, 3]; cut = np.where(np.r_[True, np.hypot(*(c[1:] - c[:-1])[:, [0, 2]].T) > .15, True] | np.r_[False, c[1:, 1] < c[:-1, 1], False])[0]; C = [c[a:b] for a, b in zip(cut, cut[1:])]; keep = []; seen = {}
                for j, c in enumerate(q[0] for q in C):
                    k = np.floor(c[[0, 2]] / .4).astype(int); near = [w for a in (-1, 0, 1) for b in (-1, 0, 1) for w in seen.get((k[0] + a, k[1] + b), [])]
                    if any(np.hypot(*(w - c[[0, 2]])) < .27 for w in near): continue
                    seen.setdefault(tuple(k), []).append(c[[0, 2]]); keep.append(j)
                cs = [(col if col is not None else np.ones((len(c), 3)))[a:b] for a, b in zip(cut, cut[1:])]; c = None; h = np.ptp(m.pos[:, 1])
                put(cells, None, None, join([stack(C[j], cs[j] * m.col.mean(0), .26, h, 5, True) for j in keep]), mt); put(lo_cells, None, None, join([stack(C[j], cs[j] * m.col.mean(0), .26, h, 4, False) for j in keep]), mt)
                stats.setdefault((n, True), [0, 11, 3])[0] += sum(len(C[j]) for j in keep); continue
            st = stats.setdefault((n, len(Ms) > 1), [0, hi.tris, lo.tris if lo else 0]); st[0] += len(Ms)
            for store, q in ((cells, hi), (lo_cells, lo)):
                if q is None or not len(q.ix): continue
                a = [q.at(M) for M in Ms]
                if col is not None:
                    for b, c in zip(a, col): b.col = b.col * c
                put(fade if d.tag == 'fade' else store, None, None, join(a), mt)
                if d.tag == 'fade': break
    def lights(m, mt, textured):
        lt = look.light(m.nrm)
        if textured: return look.tone(m.col * lt * .4) / look.tone(ref * .4) # over the tone the texture already has
        return look.tone(m.col * lt + mt.emissive * .6)
    P_ = Pool(); rec = []; vis = np.zeros((2, 100), int)
    def emit(store, q, mid, sc, kind=0):
        a = len(P_.g)
        for (c, k, two), l in sorted(store.items(), key=lambda x: (x[0][0], x[0][1], x[0][2])):
            if c != q: continue
            mt = l[0][1]
            for m_, mt_ in l: m_.light = lights(m_, mt_, k >= 0)
            m = join([m for m, _ in l]); lt = np.concatenate([m_.light for m_, _ in l if len(m_.ix)])
            us = float(max(1, np.ceil(m.uv.max() - 1e-3))) if k >= 0 else 1.
            for part, sel in chunks(m, lt): P_.group(part, mid, k, kind, sel, nocull=two, uvs=us, sc=sc)
        return a, len(P_.g) - a
    tl = []
    for q in range(100):
        ps = [m.pos for s in (cells, lo_cells, fade) for (c, _, _), l in s.items() if c == q for m, _ in l]
        if not ps: tl.append(struct.pack('<5f6H', 0, 0, 0, 0, 0, *[0] * 6)); continue
        ps = np.concatenate(ps); mid = (ps.max(0) + ps.min(0)) / 2; r = np.linalg.norm(ps - mid, axis=1).max(); t0 = P_.tris; e = np.abs(ps - mid).max(); sc = next(x for x in (16., 32., 64., 128., 256.) if e < x * .999)
        a = emit(cells, q, mid, sc); t1 = P_.tris; b = emit(lo_cells, q, mid, sc); vis[0, q] = t1 - t0; vis[1, q] = P_.tris - t1; c = emit(fade, q, mid, sc, 1)
        tl.append(struct.pack('<5f6H', *mid, r, sc, *a, *b, *c))
    fo.add('props.t', *tl); P_.add(fo, 'props')
    fo.add('props.tx', *tex_table(tex)); fo.add('props.x', *tex_data(tex)); fo.add('lamps', np.asarray(lamps, '<f4'))
    say.append(f'props {vis[0].sum()}+{vis[1].sum()} tris, busiest square {vis[0].max()}/{vis[1].max()}, {len(P_.g)} groups, {len(tex)} pictures;')
    if os.environ.get('V'): print(stats, 'per square', np.sort(vis[0])[::-1][:12])
    # flags change colour when passed, wagons move
    P2 = Pool(); fl = []
    for m, mt in flags:
        mid = (m.pos.max(0) + m.pos.min(0)) / 2; m.pos -= mid.astype('f4'); fl.append(mid)
        for c in ([.3, .012, .012], [.55, .3, .012]): P2.group(m, [0, 0, 0], -1, 0, look.tone(np.array(c) * m.col * look.light(m.nrm)), nocull=1, sc=8.)
    P2.add(fo, 'flag'); fo.add('flag.p', np.asarray(fl, '<f4'))
    P3 = Pool(); wr = []
    r = p.arr(f'L{L}.rail')
    for _, l in wag:
        a = len(P3.g); loc = l[0][2]; base = np.eye(4); base[:3, :3] = loc[:3, :3]; base[:2, 3] = loc[:2, 3]
        ms = [(m.at(base), mt) for m, mt, _ in l]
        for e in (-1, 1):
            for g in (-1, 1): M = np.eye(4); M[:3, 3] = [r[5], r[6], e * 2.5 + g * .5]; ms.append((wheel[0].at(M), wheel[1]))
        mid = np.array([loc[0, 3], loc[1, 3], 0]); by = {}
        for m, mt in ms: by.setdefault(tex_id2(mt), []).append((m, mt))
        for k, q in by.items():
            q = [(Mesh(m.pos, m.nrm, m.col * (mean_col(mt.map) if mt.map >= 0 else 1), m.uv, m.ix), mt) for m, mt in q]
            m = join([a for a, _ in q]); P3.group(m, mid, -1, 0, np.concatenate([lights(a, mt, False) for a, mt in q]))
        wr.append(struct.pack('<3f2H', *mid, a, len(P3.g) - a))
    fo.add('train.t', *wr); P3.add(fo, 'train'); say.append(f'flags {P2.tris // 2}, train {P3.tris};')
def tex_id2(mt): return 0
def chunks(m, lt): # no more than 65535 points in one piece
    if len(m.pos) < 60000: yield m, lt; return
    raise SystemExit('too many points in one square')
def stack(c, col, r, h, k, bands): # three tyres on top of each other: a k-sided tube, in the tyres' colours when seen from nearby
    a = np.arange(k + 1) / k * 2 * np.pi + (c[0, 0] * 7) % 1; d = np.stack([np.cos(a), np.zeros(k + 1), np.sin(a)], 1); P0, N0, C0, I0 = [], [], [], []
    def ring(o, y, ny, cl): P0.append(o * [1, 0, 1] + [0, y, 0] + d * r); N0.append((d + [0, ny, 0]) / np.hypot(1, ny)); C0.append(np.tile(cl, (k + 1, 1))); return (len(P0) - 1) * (k + 1)
    for i in range(len(c) if bands else 1):
        cl = col[i] if bands else col.mean(0); q = ring(c[i], c[i, 1] - h / 2, -.5, cl); w = ring(c[i if bands else -1], (c[i] if bands else c[-1])[1] + h / 2, .6, cl)
        for j in range(k): I0 += [[q + j, w + j, w + j + 1], [q + j, w + j + 1, q + j + 1]]
    P0.append(P0[-1]); N0.append(np.tile([0, 1., 0], (k + 1, 1))); C0.append(C0[-1] * .6); t = (len(P0) - 1) * (k + 1); I0 += [[t, t + j + 1, t + j] for j in range(1, k - 1)]
    n = np.concatenate(P0); return Mesh(n, np.concatenate(N0), np.concatenate(C0), np.zeros((len(n), 2)), np.array(I0))
def tex_table(tex):
    o = 0; r = []
    for w, h, d in tex: r.append(struct.pack('<HHI', w, h, o)); o += (len(d) + 63) & ~63
    return r
def tex_data(tex): return [d + b'\0' * (-len(d) % 64) for _, _, d in tex]
def trees(p, L, bk, look, kinds, fo, say):
    # every kind has two pictures side by side: from the race camera and from the side
    atl = np.zeros((512, 512, 4), 'u1'); info = []; rows = []
    slots = [(x, y) for y in range(4) for x in range(4)]
    for i, (k, M) in enumerate(kinds):
        r = kind_box(p, k)
        for v in (0, 1):
            im = np.fromfile(f'{bk}/tree.{L}.{i}.{v}', 'u1').reshape(256, 256, 4); im = bleed(shrink(im, 128, 128, True)); x, y = slots[i * 2 + v]; atl[y * 128:y * 128 + 128, x * 128:x * 128 + 128] = im
        a, b, c = view_box(p, k, 0); d = view_box(p, k, 1); info.append([a, b, d[1], c, i * 2, 0, 0, 0])
        for m in M: s = np.linalg.norm(m[:3, 1]); rows.append((m[0, 3], m[1, 3] , m[2, 3], s, i, 0))
    n = len(rows); kn = len(kinds)
    # the forest outside the map: cards of the PC version, matched to the painted trees by their picture
    T = p.tree(f'L{L}.nature'); far = {}
    for q in T:
        if q.geo >= 0 and q.parent >= 0 and T[q.parent].tag == 'far': far.setdefault(T[q.parent].parent, []).append(q)
    pos = {}
    for i, (k, M) in enumerate(kinds):
        for m in M: pos[tuple(np.round(m[[0, 2], 3], 1))] = i
    mk = {}
    for q in T:
        if q.geo >= 0 and q.parent >= 0 and T[q.parent].tag == 'far':
            m = mats_of(p, q)[0]; mk.setdefault(q.mat, pos.get(tuple(np.round(m[[0, 2], 3], 1))))
    out = 0
    for q in T:
        if q.geo >= 0 and q.parent < 0 or (q.geo >= 0 and q.parent >= 0 and T[q.parent].tag == ''):
            if len(p.index(q.geo)) != 6 or mk.get(q.mat) is None: continue
            for m in mats_of(p, q)[:max(q.far[1], q.inst // 5)]:
                if np.abs(m[[0, 2], 3] - 100).max() < 330: rows.append((m[0, 3], m[1, 3], m[2, 3], np.linalg.norm(m[:3, 1]), mk[q.mat], 1)); out += 1
    # in squares, so whole groups can be skipped
    a = np.array(rows, 'f8').reshape(-1, 6); cz = np.where(a[:, 5] > 0, 60, 20); key = np.floor(a[:, 0] / cz) * 1000 + np.floor(a[:, 2] / cz) + a[:, 5] * 1e7; o = np.argsort(key, kind='stable'); a, key = a[o], key[o]
    cells = []
    for k in np.unique(key):
        i = np.where(key == k)[0]; q = a[i]; lo, hi = q[:, :3].min(0), q[:, :3].max(0); mid = (lo + hi) / 2; H = max(info[int(t)][3] * 2 * s for t, s in zip(q[:, 4], q[:, 3])); mid[1] += H / 2
        cells.append(struct.pack('<4fHHI', *mid, float(np.linalg.norm(hi - lo) / 2 + H * .75), i[0], len(i), int(q[0, 5])))
    t = np.zeros(len(a), [('p', '<f4', 3), ('s', '<f4'), ('k', '<i4')]); t['p'] = a[:, :3]; t['s'] = a[:, 3]; t['k'] = a[:, 4]
    fo.add('trees', t); fo.add('trees.c', *cells); fo.add('trees.k', np.asarray(info, '<f4')); fo.add('trees.x', clut8(atl, 40)); say.append(f'trees {n} of {kn} kinds, {out} outside')
if __name__ == "__main__": main()
