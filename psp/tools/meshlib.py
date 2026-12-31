# Mesh, light and texture helpers for the PSP converter
import ctypes, os, struct, numpy as np
from PIL import Image, ImageFilter
_l = ctypes.CDLL(os.environ.get('MESHOPT', os.path.expanduser('~/psp-tools/libmeshopt.so')))
S = ctypes.c_size_t; P = ctypes.c_void_p; F = ctypes.c_float
for f in ('simplifyWithAttributes', 'simplifySloppy', 'stripify', 'stripifyBound', 'optimizeVertexCache'): getattr(_l, 'meshopt_' + f).restype = S
def _p(a): return a.ctypes.data_as(P)
class Mesh:
    # pos, nrm, col (linear), uv; triangles as indices
    def __init__(s, pos, nrm, col, uv, ix): s.pos, s.nrm, s.col, s.uv, s.ix = [np.ascontiguousarray(a, 'f4') for a in (pos, nrm, col, uv)] + [np.ascontiguousarray(ix, 'u4').reshape(-1)]
    @property
    def tris(s): return len(s.ix) // 3
    def copy(s): return Mesh(s.pos.copy(), s.nrm.copy(), s.col.copy(), s.uv.copy(), s.ix.copy())
    def pack(s): # drop unused points
        u, i = np.unique(s.ix, return_inverse=True)
        return Mesh(s.pos[u], s.nrm[u], s.col[u], s.uv[u], i.reshape(-1))
    def weld(s, q=1e-4):
        k = np.concatenate([np.round(s.pos / q), np.round(s.nrm * 50), np.round(s.col * 255), np.round(s.uv * 4096)], 1).astype('i8')
        _, a, b = np.unique(k, axis=0, return_index=True, return_inverse=True); b = b.reshape(-1)
        return Mesh(s.pos[a], s.nrm[a], s.col[a], s.uv[a], b[s.ix])
    def at(s, m):
        a = m[:3, :3]; n = s.nrm @ np.linalg.pinv(a) if abs(np.linalg.det(a)) > 1e-12 else s.nrm
        n = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
        ix = s.ix.reshape(-1, 3)
        if np.linalg.det(a) < 0: ix = ix[:, ::-1]
        return Mesh(s.pos @ a.T + m[:3, 3], n, s.col, s.uv, ix)
    def flipped(s): return Mesh(s.pos, -s.nrm, s.col, s.uv, s.ix.reshape(-1, 3)[:, ::-1])
    def simplify(s, tris, err=1e9, wn=.3, wc=.5, wuv=1., sloppy=False, absolute=True, flags=0):
        s = s.weld()
        if s.tris <= tris: return s.pack()
        out = np.zeros(len(s.ix), 'u4'); e = F()
        if not sloppy:
            at = np.concatenate([s.nrm, s.col, s.uv], 1).astype('f4'); ext = float((s.pos.max(0) - s.pos.min(0)).max())
            w = np.array([wn] * 3 + [wc] * 3 + [wuv] * 2, 'f4') * (ext if absolute else 1) * .1
            n = _l.meshopt_simplifyWithAttributes(_p(out), _p(s.ix), S(len(s.ix)), _p(s.pos), S(len(s.pos)), S(12), _p(at), S(32), _p(w), S(8), None, S(int(tris) * 3), F(err), 4 | 8 | 32 | flags, ctypes.byref(e))
        if sloppy or (n > tris * 3 * 1.5 and err > 1e8):
            n = _l.meshopt_simplifySloppy(_p(out), _p(s.ix), S(len(s.ix)), _p(s.pos), S(len(s.pos)), S(12), None, S(int(tris) * 3), F(1.), ctypes.byref(e))
        return Mesh(s.pos, s.nrm, s.col, s.uv, out[:n].copy()).pack()
def join(l):
    l = [m for m in l if len(m.ix)]
    if not l: return None
    o = np.cumsum([0] + [len(m.pos) for m in l])
    return Mesh(*[np.concatenate([getattr(m, k) for m in l]) for k in ('pos', 'nrm', 'col', 'uv')], np.concatenate([m.ix + b for m, b in zip(l, o)]))
def strip(ix, nv):
    ix = np.ascontiguousarray(ix, 'u4'); out = np.zeros(len(ix) * 2 + 16, 'u4'); t = np.zeros_like(ix)
    _l.meshopt_optimizeVertexCacheStrip(_p(t), _p(ix), S(len(ix)), S(nv))
    n = _l.meshopt_stripify(_p(out), _p(t), S(len(ix)), S(nv), 0)
    return (out[:n].copy(), 1) if n < len(ix) * .92 else (t, 0)

# ── light, as in the PC game: sun, sky, then the film-like curve
def lin(c): c = np.asarray(c, 'f8'); return np.where(c <= .04045, c / 12.92, ((c + .055) / 1.055) ** 2.4)
def srgb(c): c = np.clip(c, 0, None); return np.where(c <= .0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - .055)
_A = np.array([[.59719, .35458, .04823], [.07600, .90834, .01566], [.02840, .13383, .83777]]); _B = np.array([[1.60475, -.53108, -.07367], [-.10208, 1.10813, -.00605], [-.00327, -.07276, 1.07602]])
def tone(c, expo):
    v = np.asarray(c, 'f8') @ _A.T * expo * 1.55
    q = np.clip((v * (v + .0245786) - .000090537) / (v * (.983729 * v + .4329510) + .238081) @ _B.T, 0, 1) ** (1 / 2.2)
    l = q @ np.array([.2126, .7152, .0722]); l = l[..., None]
    x = l + (q - l) * 1.1; x = x + (x * x * (3 - 2 * x) - x) * .22
    return np.clip(x + np.array([0, .006, .016]) * (1 - x) * (1 - l) * .5, 0, 1)
class Look:
    def __init__(s, a):
        s.sun, s.sunCol, s.sunI, s.zen, s.hor, s.cloud, s.fog, s.fogD, s.envI, s.lights, s.wet, s.expo = a[0:3], a[3:6], a[6], a[7:10], a[10:13], a[13], a[14:17], a[17], a[18], a[19], a[20], a[21]
        k = np.arange(1024) + .5; y = 1 - 2 * k / 1024; r = np.sqrt(1 - y * y); f = k * np.pi * (1 + 5 ** .5); d = np.stack([r * np.cos(f), y, r * np.sin(f)], 1)
        c = np.minimum(s.sky(d, True), 6)
        t = np.arange(642) + .5; ty = 1 - 2 * t / 642; tr = np.sqrt(1 - ty * ty); tf = t * np.pi * (1 + 5 ** .5); s.nd = np.stack([tr * np.cos(tf), ty, tr * np.sin(tf)], 1)
        s.ne = np.maximum(s.nd @ d.T, 0) @ c * 4 / 1024 # light from the sky, over pi
    def sky(s, d, env=False):
        d = d / np.linalg.norm(d, axis=-1, keepdims=True); mu = np.maximum(d @ s.sun, 0)[..., None]; Y = d[..., 1:2]; y = np.maximum(Y, 0)
        mix = lambda a, b, t: a + (b - a) * t
        ss = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))
        c = mix(s.hor, s.zen, 1 - np.exp(-y * 3.6)); c = c + s.sunCol * (mu ** 6 * .16 + mu ** 40 * .3) * (.45 + np.exp(-y * 7))
        g = np.array([-.86, .12, .51]); g = g / np.linalg.norm(g)
        c = mix(c, s.hor * mix(np.ones(3), np.array([1.55, 1.22, .92]), np.maximum(d @ g, 0)[..., None] ** 5), np.exp(-y * 22))
        fr = lambda x: x - np.floor(x)
        def h(p): p = fr(p * np.array([123.34, 456.21])); p = p + (p * (p + 45.32)).sum(-1, keepdims=True); return fr(p[..., :1] * p[..., 1:])
        def vn(p):
            i = np.floor(p); f = p - i; f = f * f * f * (f * (f * 6 - 15) + 10); u, v = f[..., :1], f[..., 1:]
            return mix(mix(h(i), h(i + [1, 0]), u), mix(h(i + [0, 1]), h(i + [1, 1]), u), v)
        def fbm(p, n):
            a, o = .5, 0
            for _ in range(n): o = o + a * vn(p); p = np.stack([1.6 * p[..., 0] - 1.2 * p[..., 1], 1.2 * p[..., 0] + 1.6 * p[..., 1]], -1); a *= .5
            return o
        p = d[..., [0, 2]] / (np.maximum(Y, .015) + .09) * .85; w = fbm(p * .7 + 3, 4) * .9; n = fbm(p + w, 6); th = 1 - s.cloud
        a = ss(th * .82, th * .82 + .24, n); lit = np.clip(.62 + (n - fbm(p + w + s.sun[[0, 2]] * .16, 5)) * 3.2, .12, 1.25)
        cl = (mix(s.hor, s.zen, .35) * 1.05 + .06) * (1.05 - a * .38) + s.sunCol * lit * .62 * (1 - a * .32) + s.sunCol * mu ** 9 * (1 - a) * 1.7
        c = np.where(Y > .015, mix(c, cl, a * ss(.015, .16, Y) * .94), c)
        if not env and not getattr(s, 'stars', 0): c = c + s.sunCol * (ss(.9993, .9998, mu) * 30 + mu ** 900 * 2.5) * (1 - a * .96)
        return np.where(Y < 0, mix(c, s.hor * .32, ss(0, .25, -Y)), c) if env else c
    def light(s, n, shade=1.): # what a white surface facing n sends back
        n = np.asarray(n, 'f8').reshape(-1, 3); o = np.zeros_like(n)
        for i in range(0, len(n), 4096):
            w = np.maximum(n[i:i + 4096] @ s.nd.T, 0) ** 40; o[i:i + 4096] = w @ s.ne / np.maximum(w.sum(1, keepdims=True), 1e-9)
        if getattr(s, 'stars', 0) and shade: o = o + s.lamps * (.6 + .4 * n[:, 1:2]) * .3 / s.envI # street lamps, everywhere alike
        return o * s.envI + s.sunCol * s.sunI / np.pi * np.maximum(n @ s.sun, 0)[:, None] * shade
    def tone(s, c): return tone(c, s.expo)

# ── PSP textures
def swizzle(b, wb, h): # 16 byte wide, 8 high blocks
    return np.frombuffer(b, 'u1').reshape(h // 8, 8, wb // 16, 16).transpose(0, 2, 1, 3).tobytes()
def clut8(img, clear=0): # rgba u8 → 256 colours (8888) and swizzled pixels. clear: colours kept for see-through points
    h, w = img.shape[:2]; a = img[..., 3]
    if clear:
        solid = a > 100; n = 256 - clear
        q = lambda m, k: Image.fromarray(img[..., :3][m].reshape(1, -1, 3)).quantize(k, 0)
        o = np.zeros((h, w), 'u1'); pal = np.zeros((256, 4), 'u1')
        for m, k, base, al in ((solid, n, 0, 255), (~solid, clear, n, 0)):
            if m.any(): i = q(m, k); p = np.array(i.getpalette()[:k * 3], 'u1').reshape(-1, 3); pal[base:base + len(p), :3] = p; o[m] = np.array(i).reshape(-1) + base
            pal[base:base + k, 3] = al
    elif (a == 255).all():
        i = Image.fromarray(img[..., :3]).quantize(256, 0, 2); p = np.array(i.getpalette()[:768], 'u1').reshape(-1, 3); pal = np.full((256, 4), 255, 'u1'); pal[:len(p), :3] = p; o = np.array(i)
    else:
        i = Image.fromarray(img).quantize(256, 2); p = np.frombuffer(bytes(i.palette.palette), 'u1').reshape(-1, 4); pal = np.zeros((256, 4), 'u1'); pal[:len(p)] = p; o = np.array(i)
    return pal.tobytes() + swizzle(o.tobytes(), w, h)
def dxt1(img): # rgb u8
    h, w = img.shape[:2]; b = img.reshape(h // 4, 4, w // 4, 4, 3).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 3).astype('f4')
    m = b.mean(1, keepdims=True); d = b - m; c = np.einsum('nki,nkj->nij', d, d); v = np.full((len(b), 3), .577, 'f4') * [1, 1.01, .99]
    for _ in range(6): v = np.einsum('nij,nj->ni', c, v) + 1e-6; v /= np.linalg.norm(v, axis=1, keepdims=True)
    t = np.einsum('nki,ni->nk', d, v); hi, lo = t.max(1), t.min(1); g = (hi - lo) / 20
    A = m[:, 0] + v * (hi - g)[:, None]; B = m[:, 0] + v * (lo + g)[:, None]
    def fit(A, B):
        q = lambda x: (np.clip(np.round(x[:, 0] * 31 / 255), 0, 31).astype('i4') << 11) | (np.clip(np.round(x[:, 1] * 63 / 255), 0, 63).astype('i4') << 5) | np.clip(np.round(x[:, 2] * 31 / 255), 0, 31).astype('i4')
        a, c = q(A), q(B); s = a < c; a, c = np.where(s, c, a), np.where(s, a, c)
        u = lambda x: np.stack([(x >> 11) * 255 / 31, (x >> 5 & 63) * 255 / 63, (x & 31) * 255 / 31], 1)
        p, r = u(a), u(c); pal = np.stack([p, r, (2 * p + r) / 3, (p + 2 * r) / 3], 1)
        e = ((b[:, :, None] - pal[:, None]) ** 2).sum(-1); i = e.argmin(2); i[a == c] = 0
        return a, c, i, e.min(2).sum(1)
    a, c, i, e = fit(A, B)
    # one round of least squares on the chosen weights
    w_ = np.array([1, 0, 2 / 3, 1 / 3])[i]; x, y = (w_ ** 2).sum(1), ((1 - w_) ** 2).sum(1); z = (w_ * (1 - w_)).sum(1); D = x * y - z * z; ok = D > 1e-3; D = np.where(ok, D, 1)
    p = np.einsum('nk,nki->ni', w_, b); r = np.einsum('nk,nki->ni', 1 - w_, b)
    a2, c2, i2, e2 = fit(np.where(ok[:, None], (p * y[:, None] - r * z[:, None]) / D[:, None], A), np.where(ok[:, None], (r * x[:, None] - p * z[:, None]) / D[:, None], B))
    k = e2 < e; a, c, i = np.where(k, a2, a), np.where(k, c2, c), np.where(k[:, None], i2, i)
    o = np.zeros(len(b), [('l', '<u4'), ('a', '<u2'), ('b', '<u2')]); o['l'] = (i.astype('u4') << (np.arange(16) * 2).astype('u4')).sum(1); o['a'] = a; o['b'] = c
    return o.tobytes()
def mips(img, least=32):
    o = [img]
    while o[-1].shape[0] > least: q = o[-1].astype('f4'); o.append(((q[::2, ::2] + q[1::2, ::2] + q[::2, 1::2] + q[1::2, 1::2]) / 4 + .5).astype('u1'))
    return o
def shrink(img, w, h, alpha=False):
    if alpha:
        a = np.asarray(img, 'f4'); al = a[..., 3:] / 255; r = lambda x: np.stack([np.array(Image.fromarray(x[..., i]).resize((w, h), Image.BOX)) for i in range(x.shape[-1])], -1)
        q = r(al); c = r(a[..., :3] * al) / np.maximum(q, 1e-4); return np.concatenate([c, q * 255], -1).clip(0, 255).round().astype('u1')
    return np.array(Image.fromarray(img).resize((w, h), Image.BOX))
def bleed(img, n=12): # colour spreads into see-through points, so edges don't go dark
    a = img.astype('f4'); m = (img[..., 3] > 100).astype('f4'); c = a[..., :3] * m[..., None]
    for _ in range(n):
        s = sum(np.roll(c, d, (0, 1)) for d in ((0, 1), (0, -1), (1, 0), (-1, 0))); k = sum(np.roll(m, d, (0, 1)) for d in ((0, 1), (0, -1), (1, 0), (-1, 0))); f = (m == 0) & (k > 0)
        c[f] = s[f] / k[f][:, None]; m = np.where(f, 1, m)
    return np.concatenate([c.clip(0, 255).astype('u1'), img[..., 3:]], -1)

# ── files: a list of named pieces
class File:
    def __init__(s): s.c = []
    def add(s, name, *data): s.c.append((name, b''.join(d if isinstance(d, (bytes, bytearray)) else np.ascontiguousarray(d).tobytes() for d in data)))
    def save(s, path):
        o = 16 + 24 * len(s.c); t = b''; b = []
        for n, d in s.c: o = (o + 63) & ~63; t += struct.pack('<16sII', n.encode(), o, len(d)); b.append((o, d)); o += len(d)
        with open(path, 'wb') as f:
            f.write(struct.pack('<4sIII', b'SKPS', len(s.c), o, 0) + t)
            for q, d in b: f.write(b'\0' * (q - f.tell())); f.write(d)
        return o
SC = 32. # points are stored as parts of 32 units around the middle of their piece
def c565(c): c = (np.clip(c, 0, 1) * [31, 63, 31] + .5).astype('u2'); return c[:, 0] | c[:, 1] << 5 | c[:, 2] << 11
class Pool: # vertex and index data of many small meshes
    def __init__(s): s.v = bytearray(); s.i = bytearray(); s.g = []; s.tris = 0
    def group(s, m, mid, tex=-1, kind=0, light=None, lit=False, sc=SC, nocull=0, uvs=1.):
        # tex < 0: points without texture. lit: normals for the PSP's own light
        q = np.round((m.pos - mid) / sc * 32768); assert np.abs(q).max() <= 32767, np.abs(q).max()
        f = [] if tex < 0 else [('uv', '<u2', 2)]
        f += [('c', '<u2')] + ([('n', 'i1', 3)] if lit else []) + ([('x', 'u1')] if lit else []) + [('p', '<i2', 3)]
        a = np.zeros(len(q), f); a['p'] = q; a['c'] = c565(light if light is not None else m.col)
        if tex >= 0: a['uv'] = np.clip(np.round(m.uv / uvs * 32768), 0, 65535)
        if lit: a['n'] = np.round(m.nrm * 127)
        u, k = np.unique(a, return_inverse=True); ix = k.reshape(-1)[m.ix].reshape(-1, 3)
        ix = ix[(ix[:, 0] != ix[:, 1]) & (ix[:, 1] != ix[:, 2]) & (ix[:, 0] != ix[:, 2])]
        if not len(ix): return
        ix, st = strip(ix.reshape(-1), len(u))
        while len(s.v) % 16: s.v += b'\0'
        while len(s.i) % 16: s.i += b'\0'
        s.g.append(struct.pack('<hBBIIIHHf', tex, kind, nocull | st << 1 | lit << 2, len(s.v), len(s.i), len(ix), len(u), u.dtype.itemsize, uvs)); s.tris += m.tris
        s.v += u.tobytes(); s.i += ix.astype('<u2').tobytes()
    def add(s, f, n): f.add(n + '.g', *s.g); f.add(n + '.v', bytes(s.v)); f.add(n + '.i', bytes(s.i))
def shapes(m):
    # the loose shapes a part was put together from, with their corners joined
    k = np.round(np.concatenate([m.pos, m.nrm * .1, m.col], 1) * 2000).astype('i8'); _, f, inv = np.unique(k, axis=0, return_index=True, return_inverse=True); t = inv.reshape(-1)[m.ix].reshape(-1, 3)
    _, at = np.unique(k[f][:, [0, 1, 2, 6, 7, 8]], axis=0, return_inverse=True); at = at.reshape(-1); own = np.arange(at.max() + 1) # joined where place and colour are the same
    while True:
        low = own[at[t]].min(1); new = own.copy(); np.minimum.at(new, at[t].reshape(-1), np.repeat(low, 3))
        if (new == own).all(): break
        own = new
    o = own[at[t[:, 0]]]; return [Mesh(m.pos[f], m.nrm[f], m.col[f], m.uv[f] * 0, t[o == g]).pack() for g in np.unique(o)]
def boxed(m):
    c = m.pos.mean(0); u = np.linalg.svd(m.pos - c, full_matrices=False)[2]; u = u if np.linalg.det(u) > 0 else u * [[1], [1], [-1]]; q = (m.pos - c) @ u.T; lo, hi = q.min(0) * .9, q.max(0) * .9
    P = [np.array([(lo, hi)[k >> a & 1][a] for a in range(3)]) @ u + c for k in range(8)]; N = [np.array([(k >> a & 1) * 2 - 1 for a in range(3)]) / 3 ** .5 @ u for k in range(8)]; I = [] # eight shared corners: on a PSP every corner costs time
    for a in range(3):
        b, d = 1 << (a + 1) % 3, 1 << (a + 2) % 3
        for s in (0, 1): q = [s << a, (s << a) + b, (s << a) + b + d, (s << a) + d]; I += [q[0], q[1], q[2], q[0], q[2], q[3]] if s else [q[0], q[2], q[1], q[0], q[3], q[2]]
    cl = m.col[np.argmin(np.abs(m.col - np.median(m.col, 0)).sum(1))]; return Mesh(np.array(P), np.array(N), np.tile(cl, (8, 1)), np.zeros((8, 2)), np.array(I))
