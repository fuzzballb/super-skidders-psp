# convert_common.py <skidders.dat> <out folder> <header folder> cars A B | ui
#   cars: models number A to B-1 of all cars, rivals and caravans.  ui: letters, icons, weapons, tables
import sys, os; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from sskd import *; from meshlib import *; from convert_track import world, tex_img, geo_mesh, tex_table, tex_data
p = Pak(sys.argv[1]); out, hdr, what = sys.argv[2:5]
f4 = lambda a: np.asarray(a, '<f4')
def g22(c): return np.clip(c, 0, 1) ** (1 / 2.2)
K_BODY, K_HUB, K_SPIN, K_HULK, K_TAIL, K_HEAD, K_BEA, K_TILT, K_PIECE = 0, 1, 5, 9, 10, 11, 12, 14, 20
texd = {}
class Tx: # pictures of one file
    def __init__(s): s.t = []; s.d = {}
    def get(s, m, big):
        if m not in s.d:
            im = tex_img(p, m); w, h = (256, 256) if big else (128, 64) if im.shape[1] > im.shape[0] * 1.8 else (64, 64)
            s.d[m] = len(s.t); s.t.append((w, h, clut8(bleed(shrink(im, w, h, True)) if im[..., 3].min() < 128 else shrink(im, w, h, True))))
        return s.d[m]
# 512 x 256 is the tyre's picture: only the showroom's wheels get that
def mean_col(m): im = tex_img(p, m)[::8, ::8]; a = im[..., 3:] / 255.; return (lin(im[..., :3] / 255) * a).sum((0, 1)) / max(a.sum(), 1e-3)
def add_parts(P_, tx, parts, kind, tris, sc, mid=(0, 0, 0), hi=True, dark=0):
    # parts: (mesh, material). Same picture goes in one group; triangles are shared out by size of the parts' surface
    by = {}
    for m, mt in parts:
        im = p.texs[mt.map] if mt.map >= 0 else None
        k = -1
        if im is not None and (im.w, im.h) != (512, 256) and tx is not None: k = tx.get(mt.map, im.w * im.h > 1.2e6 and im.h > 900 or im.w == im.h == 512)
        elif im is not None: m = Mesh(m.pos, m.nrm, m.col * mean_col(mt.map), m.uv, m.ix)
        col = g22(m.col + (mt.emissive * .5 if kind in (K_TAIL, K_HEAD) else 0)) + dark
        by.setdefault((k, mt.transparent), []).append((Mesh(m.pos, m.nrm, col, m.uv * (k >= 0), m.ix), mt))
    def area(m): f = m.pos[m.ix.reshape(-1, 3)]; return np.linalg.norm(np.cross(f[:, 1] - f[:, 0], f[:, 2] - f[:, 0]), axis=1).sum()
    al = [(k, m, mt) for k, l in by.items() for m, mt in l]; w = [np.sqrt(area(m)) * m.tris ** .35 for _, m, _ in al]; tot = sum(w) or 1; res = {}
    for (k, m, mt), q in zip(al, w):
        t = max(2, int(tris * q / tot))
        if m.tris > 12 or m.tris > t: m = m.simplify(t, wn=.4, wc=.4, wuv=1.5)
        if m.tris: res.setdefault(k, []).extend([m, m.flipped()] if mt.side == 2 else [m]) # both sides, each with its own light
    for (k, tr), l in sorted(res.items(), key=lambda x: x[0][1]):
        P_.group(join(l), mid, k, kind, None, lit=True, sc=sc, nocull=1 if tr else 0)
def show_wheel(P_, tx, parts): # for the showroom, where wheels are seen from close by: all of the rim, a round tyre with its own picture
    for m, mt in parts:
        k = -1
        if mt.map >= 0:
            k = tx.get(mt.map, True); m = m.simplify(m.tris // 2, wn=.4, wuv=.5); lo = np.floor(m.uv.min(0) + 1e-3); m = Mesh(m.pos, m.nrm, g22(m.col), m.uv - lo, m.ix)
        else: m = Mesh(m.pos, m.nrm, g22(m.col) * .62, m.uv * 0, m.ix) # bright metal would only turn white
        P_.group(m, (0, 0, 0), k, K_SPIN, None, lit=True, sc=1., uvs=float(max(1, np.ceil(m.uv.max() - 1e-3))))
def car(name, van):
    T = p.tree(name); W = world(T); tags = {d.tag: i for i, d in enumerate(T) if d.tag and d.tag not in ('tail', 'head')}
    info = p.arr(name + '.info'); fo = File(); tx = Tx(); P_ = Pool()
    def rel(i, base): return np.linalg.inv(W[base]) @ W[i]
    groups = {}
    for i, d in enumerate(T):
        if d.geo < 0: continue
        a = d.parent
        while a >= 0 and T[a].tag not in tags: a = T[a].parent
        own = d.tag; par = T[a].tag; m = geo_mesh(p, d.geo, d.mat); mt = p.mats[d.mat]
        if par[:4] == 'pool' or own[:4] == 'pool' : continue
        if par[:3] == 'bea': own = par; a = T[a].parent; par = T[a].tag
        k = K_BODY
        if par[:3] == 'hub': k = K_HUB + int(par[3])
        elif par[:4] == 'spin': k = K_SPIN + int(par[4])
        elif par == 'hulk': k = K_HULK
        elif own == 'tail': k = K_TAIL
        elif own == 'head': k = K_HEAD
        elif own[:3] == 'bea': k = K_BEA + int(own[3])
        elif par == 'tilt': k = K_TILT
        if k in (K_TAIL, K_HEAD) or K_BEA <= k < K_TILT: a = tags['body'] if 'body' in tags else a
        groups.setdefault(k, []).append((m.at(rel(i, a)), mt))
    body = np.concatenate([m.pos for m, _ in groups[K_BODY]]); lo, hi = body.min(0), body.max(0)
    sc = 2. if np.abs(body).max() < 1.99 else 4.
    B = {0: (1700 if not van else 900, 90, 14), 1: (420 if not van else 260, 36, 0)}
    rng = []; wh = []
    for lod in (0, 1):
        g0 = len(P_.g); t0 = P_.tris; nb, nw, nh = B[lod]
        for k in sorted(groups):
            if k == K_HULK or (K_HUB <= k < K_SPIN): continue
            if K_SPIN <= k < K_HULK: continue
            add_parts(P_, tx, groups[k], k, {K_BODY: nb, K_TAIL: 24 if lod == 0 else 8, K_HEAD: 32 if lod == 0 else 8}.get(k, 24 if lod == 0 else 8), sc)
        g1 = len(P_.g); seen = {}; w = []
        for i in range(4):
            if K_SPIN + i not in groups: w.append((0, 0)); continue
            key = tuple(sorted((m.tris, float(np.abs(m.pos).sum().round(3)), float(m.pos[:, 2].sum().round(2))) for m, _ in groups[K_SPIN + i]))
            if key not in seen: a = len(P_.g); add_parts(P_, None, groups[K_SPIN + i], K_SPIN, nw, 1.); seen[key] = (a, len(P_.g) - a)
            w.append(seen[key])
        rng.append((g0, g1 - g0)); wh.append(w)
        if lod == 0: hiT = P_.tris - t0
        else: loT = P_.tris - t0
    a = len(P_.g)
    if K_HULK in groups: add_parts(P_, None, groups[K_HULK], K_HULK, 170, sc, dark=.07)
    hulk = (a, len(P_.g) - a); pieces = []
    for q in range(int(info[8])):
        n = f'{name}.piece{q}'; a = len(P_.g)
        T2 = p.tree(n); W2 = world(T2); add_parts(P_, tx, [(geo_mesh(p, d.geo, d.mat).at(W2[i]), p.mats[d.mat]) for i, d in enumerate(T2) if d.geo >= 0], K_PIECE, 44, 4.); pieces.append((a, len(P_.g) - a))
    show = []; seen = {}
    for i in range(4 if name[:3] == 'car' and not van else 0):
        if K_SPIN + i not in groups: show += [0, 0]; continue
        key = tuple(sorted((m.tris, float(np.abs(m.pos).sum().round(3)), float(m.pos[:, 2].sum().round(2))) for m, _ in groups[K_SPIN + i]))
        if key not in seen: a = len(P_.g); show_wheel(P_, tx, groups[K_SPIN + i]); seen[key] = [a, len(P_.g) - a]
        show += seen[key]
    sp = []
    for i in range(4):
        if f'hub{i}' in tags: h = tags[f'hub{i}']; sp += [*T[h].pos, *rel(tags[f'spin{i}'], h).T.reshape(-1)]
        else: sp += [0] * 19
    M = T[tags['tilt']].local[0, 0]
    fo.add('info', f4([info[0], *info[1:8], info[8], info[10], M, sc, *lo, *hi]), f4(sp), f4(info[11:11 + int(info[8]) * 4]))
    fo.add('range', np.array([x for l in (0, 1) for x in (*rng[l], *[v for q in wh[l] for v in q])] + list(hulk) + [v for q in pieces for v in q], '<u2')); fo.add('show', np.array(show + [0] * (8 - len(show)), '<u2'))
    P_.add(fo, 'm'); fo.add('tx', *tex_table(tx.t)); fo.add('x', *tex_data(tx.t))
    n = fo.save(f'{out}/{name}.bin'); print(f'{name}: {hiT}/{loT} tris, {len(P_.g)} groups, {len(tx.t)} pictures, {n >> 10} KB', flush=True)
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
    P, N, I = [], [], []
    for a in range(3):
        for s in (0, 1):
            b, d = (a + 1) % 3, (a + 2) % 3; k = len(P)
            for x, y in ((0, 0), (1, 0), (1, 1), (0, 1)): v = np.zeros(3); v[a] = (lo, hi)[s][a]; v[b] = (lo, hi)[x][b]; v[d] = (lo, hi)[y][d]; P.append(v @ u + c); N.append(u[a] * (2 * s - 1))
            I += [k, k + 1, k + 2, k, k + 2, k + 3] if s else [k, k + 2, k + 1, k, k + 3, k + 2]
    cl = m.col[np.argmin(np.abs(m.col - np.median(m.col, 0)).sum(1))]; return Mesh(np.array(P), np.array(N), np.tile(cl, (24, 1)), np.zeros((24, 2)), np.array(I))
def names(): r = Rd(p.ents['text', 'cars'].b); return r
def cars_table():
    r = names(); c = []; d = []
    for _ in range(r.i()): c.append([r.s(), r.s(), r.s(), r.s(), r.i(), *[r.f() for _ in range(5)]])
    for _ in range(r.i()): d.append([r.s(), r.s(), r.s()])
    return c, d
def ui():
    c, d = cars_table(); L = []
    for i in range(12): r = Rd(p.ents['text', f'L{i}.text'].b); l = p.arr(f'L{i}.look'); L.append((r.s(), r.s(), l[28], int(l[29])))
    q = lambda s: '"' + s.replace('"', '\\"') + '"'; h = lambda s: '0x' + s[1:]
    A = np.zeros((512, 512), 'u1'); A[0:4, 0:4] = 255; shelf = [6, 0, 6]
    def place(im):
        hh, ww = im.shape
        if shelf[1] + ww + 1 > 512: shelf[0] += shelf[2] + 1; shelf[1] = 0; shelf[2] = 0
        x, y = shelf[1], shelf[0]; assert y + hh < 512, 'letters do not fit'; A[y:y + hh, x:x + ww] = im; shelf[1] += ww + 1; shelf[2] = max(shelf[2], hh); return x, y
    ARROW = [0x2190, 0x2192, 0x2191, 0x2193, 0x25c0, 0x25b6]; fonts = []
    for f, s, src in ((0, 11, 46), (0, 14, 46), (1, 11, 46), (2, 13, 76), (2, 18, 76), (2, 26, 128), (2, 46, 200)):
        nm = f"font.{['500', '600', '700i'][f]}."; src = max([s2 for s2 in (20, 30, 46, 76, 128, 200) if ('tex', nm + str(s2)) in p.ents and s2 <= src])
        t = p.texs[p.tex(nm + str(src))]; raw = np.frombuffer(p.blob(t.blob), 'u1'); ch = len(raw) // (t.w * t.h); im = raw[:t.w * t.h * ch].reshape(t.h, t.w, ch)[..., -1 if ch == 4 else 0].astype('f4'); m = p.arr(nm + str(src) + '.m').reshape(-1, 8); k = s / src; G = np.zeros((128, 7), 'f4')
        for r in sorted(m, key=lambda r: -r[4]):
            code = int(r[0]); code = ARROW.index(code) + 1 if code in ARROW else code
            if code >= 128 or (s == 46 and chr(code) not in '0123456789.!Go SKIDERSUPERCHAMPION') or (s == 26 and code < 32): continue
            x, y, w, hh, xo, yo, ad = r[1:]; ox, oy = xo * k, yo * k; X0, Y0 = int(np.floor(ox)) - 1, int(np.floor(oy)) - 1; X1, Y1 = int(np.ceil(ox + w * k)) + 1, int(np.ceil(oy + hh * k)) + 1
            if w * hh == 0: G[code] = [0, 0, 0, 0, 0, 0, ad * k]; continue
            Q = 8; W_, H_ = (X1 - X0) * Q, (Y1 - Y0) * Q; gx = ((np.arange(W_) + .5) / Q + X0 - ox) / k + x - .5; gy = ((np.arange(H_) + .5) / Q + Y0 - oy) / k + y - .5
            a = im[int(y):int(y + hh), int(x):int(x + w)]; a = np.pad(a, 1); gx = np.clip(gx - int(x) + 1, 0, a.shape[1] - 1.001); gy = np.clip(gy - int(y) + 1, 0, a.shape[0] - 1.001); ix, iy = gx.astype(int), gy.astype(int); u, v = gx - ix, (gy - iy)[:, None]
            b = (a[iy][:, ix] * (1 - u) + a[iy][:, ix + 1] * u) * (1 - v) + (a[iy + 1][:, ix] * (1 - u) + a[iy + 1][:, ix + 1] * u) * v; b = b.reshape(Y1 - Y0, Q, X1 - X0, Q).mean((1, 3)) / 255
            b = np.clip(b ** (.75 if s < 16 else .9) * (1.12 if s < 16 else 1), 0, 1)
            ink = b > .02
            if not ink.any(): G[code] = [0, 0, 0, 0, 0, 0, ad * k]; continue
            r_, c_ = np.where(ink.any(1))[0], np.where(ink.any(0))[0]; b = b[r_[0]:r_[-1] + 1, c_[0]:c_[-1] + 1]; Y0 += r_[0]; X0 += c_[0]; Y1 = Y0 + b.shape[0]; X1 = X0 + b.shape[1]
            px, py = place((b * 255 + .5).astype('u1')); G[code] = [px, py, X1 - X0, Y1 - Y0, X0, Y0, ad * k]
        fonts.append((s, G))
    pics = []
    def img(n, S, fn): # fn: distance to the drawing, in points of a grid four times as fine
        yy, xx = np.mgrid[0:S * 4, 0:S * 4] / 4 + .125; a = fn(xx, yy).reshape(S, 4, S, 4).mean((1, 3)); x, y = place((a * 255 + .5).astype('u1')); pics.append((n, x, y, S))
    def seg(xx, yy, a, b, c, d): ex, ey = c - a, d - b; l = ex * ex + ey * ey or 1e-9; t = np.clip(((xx - a) * ex + (yy - b) * ey) / l, 0, 1); return np.hypot(xx - a - ex * t, yy - b - ey * t)
    PI = np.pi
    IC = [[(0, 4, 12, 15, 12), (0, 15, 8, 21, 12), (0, 21, 12, 15, 16), (0, 15, 16, 15, 8), (0, 4, 9, 4, 15)], [(0, 20, 12, 9, 12), (0, 9, 8, 3, 12), (0, 3, 12, 9, 16), (0, 9, 16, 9, 8), (0, 20, 9, 20, 15)], [(1, 12, 12, 6.5, 0), (0, 12, 2.5, 12, 7.5), (0, 12, 16.5, 12, 21.5), (0, 2.5, 12, 7.5, 12), (0, 16.5, 12, 21.5, 12)], [(1, 12, 12, 8, 1), (2, 12, 12, 3.2, 0)], [(0, 4, 16.5, 20, 16.5), (0, 20, 16.5, 17, 11), (0, 17, 11, 7, 11), (0, 7, 11, 4, 16.5), (0, 12, 11, 12, 7.5), (2, 12, 5.5, 2.8, 0)]]
    for i, ic in enumerate(IC):
        def fn(x, y, ic=ic):
            x, y = x * 24 / 18, y * 24 / 18; d = np.full(x.shape, 99.)
            for t, a, b, c, e in ic:
                if t == 0: q = seg(x, y, a, b, c, e)
                elif t == 1: q = np.abs(np.hypot(x - a, y - b) - c); an = (np.arctan2(y - b, x - a) % (2 * PI)) * c; q = np.where(e and True, np.where(an % 12.5 > 9, 99, q), q) if e else q
                else: q = np.hypot(x - a, y - b) - c + 1
                d = np.minimum(d, q)
            return d < 1.15
        img(f'icon{i}', 18, fn)
    img('disc', 16, lambda x, y: np.hypot(x - 8, y - 8) < 7.6); maps = []
    for lv in range(12):
        P0 = p.arr(f'L{lv}.path').reshape(-1, 2); a, b = P0.min(0), P0.max(0)
        for S_, wd, mg in ((40, 2.6, 4), (68, 3.4, 8)):
            k = (S_ - mg) / (b - a).max(); o = S_ / 2 - (a + b) / 2 * k; Q = P0[::4] * k + o
            def fn(x, y): return np.minimum.reduce([seg(x, y, *Q[i], *Q[(i + 1) % len(Q)]) for i in range(len(Q))]) < wd / 2
            img(f'map{lv}', S_, fn)
        t = P0[4] - P0[0]; t /= np.hypot(*t); maps.append((k, *o, *P0[0], *t))
    fo = File(); fo.add('atlas', swizzle(A.tobytes(), 512, 512)); fo.save(f'{out}/ui.bin'); print('letters fill', shelf[0] + shelf[2], 'of 512 rows')
    f = lambda a: '{ ' + ', '.join(f'{float(v):.6f}f' for v in a) + ' }'
    with open(f'{hdr}/tables.h', 'w') as o:
        o.write('// Made by tools/convert_common.py\n#define NCAR %d\n#define NDRIVER %d\n' % (len(c), len(d)))
        o.write('static const CarType CAR_TABLE[] = {\n' + ''.join(f"    {{ {q(x[0].strip())}, {q(x[1])}, {q(x[2])}, {h(x[3])}, {x[4]}, {', '.join(f'{v:.4f}f' for v in x[5:])} }},\n" for x in c) + '};\n')
        o.write('static const Driver DRIVER_TABLE[] = { ' + ', '.join(f'{{ {q(x[0])}, {q(x[1])}, {h(x[2])} }}' for x in d) + ' };\n')
        o.write('static const struct { const char *name, *desc; float len; int laps; } LEVEL_TABLE[] = {\n' + ''.join(f'    {{ {q(a)}, {q(b)}, {l:.4f}f, {n} }},\n' for a, b, l, n in L) + '};\n')
        o.write('static const struct { int px; float g[128][7]; } FONT_TABLE[] = {\n' + ''.join(f'    {{ {s}, {{ ' + ', '.join('{ ' + ', '.join(f'{v:.4g}' for v in r) + ' }' for r in G) + ' } },\n' for s, G in fonts) + '};\n')
        o.write('enum { PIC_ICON = 0, PIC_DISC = 5, PIC_MAP = 6 };\nstatic const short PIC_TABLE[][3] = { ' + ', '.join(f'{{ {x}, {y}, {s} }}' for _, x, y, s in pics) + ' };\n')
        o.write('static const struct { float k, ox, oy, sx, sy, tx, ty; } MAP_TABLE[] = { ' + ', '.join(f(m) for m in maps) + ' };\n')
    # missiles and mines
    P_ = Pool(); r = []
    for n in ('shot.front', 'shot.homing', 'shot.orbit', 'mine'):
        T = p.tree(n); W = world(T); a = len(P_.g)
        for want, kind, tr in ((('',), 0, 140), (('flame', 'lamp'), 1, 24)):
            l = [(geo_mesh(p, d.geo, d.mat).at(W[i]), p.mats[d.mat]) for i, d in enumerate(T) if d.geo >= 0 and d.tag in want]
            for m, mt in l: m.col = np.clip(m.col + mt.emissive * .6, 0, 1); 
            if l: add_parts(P_, None, l, kind, tr, 2.)
        r += [a, len(P_.g) - a]
    fo = File(); fo.add('range', np.array(r, '<u2')); P_.add(fo, 'm'); fo.save(f'{out}/weapons.bin'); print('weapons', P_.tris, 'tris')
    # the pit crew: thirteen poses, each near and far. White cloth gets the team's colour in the game
    P_ = Pool()
    for i in range(13):
        T = p.tree(f'crew{i}'); W = world(T); l = [geo_mesh(p, d.geo, d.mat).at(W[j]) for j, d in enumerate(T) if d.geo >= 0]
        for near in (1, 0):
            # near by every shape is simplified by itself; from far away every part is a box round its points, along its own length
            if near:
                sh = [q for m in l for q in shapes(m)]; size = [np.sqrt(np.linalg.norm(np.cross(f[:, 1] - f[:, 0], f[:, 2] - f[:, 0]), axis=1).sum()) for f in (m.pos[m.ix.reshape(-1, 3)] for m in sh)]
                q = join([m.simplify(max(10, round(400 * s / sum(size)))) for m, s in zip(sh, size)])
            else: q = join([boxed(m) for m in l])
            c = g22(q.col); c[q.col.min(1) > .95] = 1
            P_.group(q, [0, 0, 0], -1, 0, c, lit=True, sc=4.)
    fo = File(); P_.add(fo, 'm'); fo.save(f'{out}/crew.bin'); print('crew', P_.tris, 'tris', len(P_.g), 'groups')
if what == 'ui': ui()
else:
    c, d = cars_table(); al = [n + v for n in [f'car{i}' for i in range(len(c))] + [f'ai{i}' for i in range(len(d))] for v in ('', '.van')]
    for n in al[int(sys.argv[5])::int(sys.argv[6])]:
        if ('tree', n) in p.ents: car(n, n.endswith('.van'))
