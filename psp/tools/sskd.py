# Reads the PC game's skidders.dat (same layout as src/pak.c)
import struct, zlib, numpy as np
class Rd:
    def __init__(s, b, p=0): s.b, s.p = b, p
    def i(s): v = struct.unpack_from('<i', s.b, s.p)[0]; s.p += 4; return v
    def f(s): v = struct.unpack_from('<f', s.b, s.p)[0]; s.p += 4; return v
    def s(s): n = s.i(); v = s.b[s.p:s.p + n].decode('utf8', 'replace'); s.p += n; return v
    def n(s, k, t='<f4'): v = np.frombuffer(s.b, t, k, s.p).copy(); s.p += v.nbytes; return v
class D(dict):
    __getattr__ = dict.__getitem__
    __setattr__ = dict.__setitem__
KIND = {1: 'tree', 2: 'arr', 3: 'mat', 4: 'tex', 5: 'text'}
GLT = {0x1400: 'i1', 0x1401: 'u1', 0x1402: '<i2', 0x1403: '<u2', 0x1405: '<u4', 0x1406: '<f4'}
class Pak:
    def __init__(s, path):
        s.b = open(path, 'rb').read(); assert s.b[:4] == b'SSKD'
        s.nblob, meta = struct.unpack_from('<2I', s.b, 4)
        s.cache = {}
        r = Rd(s.blob(meta)); assert r.i() == 0x434b5353
        s.texs = [D(zip('w h layers fmt wrapS wrapT magN minN mips aniso blob'.split(), r.n(11, '<i4').tolist())) for _ in range(r.i())]
        s.geos = []
        for _ in range(r.i()):
            g = D(at=D(), ix=[])
            for _ in range(r.i()):
                n = r.s(); g.at[n] = D(zip('size type norm inst count blob'.split(), [r.i() for _ in range(6)]))
            g.ix = [D(type=r.i(), count=r.i(), blob=r.i()) for _ in range(2)]
            g.sph = r.n(4); s.geos.append(g)
        s.progs = [(r.i(), r.i()) for _ in range(r.i())]
        s.mats = []
        for _ in range(r.i()):
            m = D(type=r.s())
            for k in 'transparent depthWrite depthTest side blend shadowSide onePass'.split(): m[k] = r.i()
            for k in 'poF poU alphaTest'.split(): m[k] = r.f()
            m.color = r.n(3); m.emissive = r.n(3); m.emisI = r.f(); m.opacity = r.f(); m.map = r.i(); m.prog = r.n(10, '<i4').tolist()
            m.uni = D()
            for _ in range(r.i()):
                n = r.s(); t, sz, c = r.i(), r.i(), r.i(); m.uni[n] = r.n(c)
            m.samp = D()
            for _ in range(r.i()): n = r.s(); m.samp[n] = r.i()
            s.mats.append(m)
        r.n(4, '<i4')
        s.ents = {}
        for _ in range(r.i()):
            k = KIND[r.i()]; n = r.s(); l = r.i(); s.ents[k, n] = Rd(r.b[r.p:r.p + l]); r.p += l
    def blob(s, i):
        if i in s.cache: return s.cache[i]
        o, c, n, f = struct.unpack_from('<4I', s.b, 16 + i * 16)
        d = zlib.decompress(s.b[o:o + c], -15); assert len(d) == n
        a = np.frombuffer(d, 'u1')
        st = 1 if f > 100 else f
        if st:
            m = n // st * st; q = np.zeros(n, 'u1')
            q[:m] = np.cumsum(a[:m].reshape(-1, st), 0, dtype='u1').reshape(-1)
            for j in range(m, n): q[j] = (int(a[j]) + int(q[j - st])) & 255
            a = q
        if f > 100:
            k = f - 100; c = n // k; q = a.copy(); q[:c * k] = a[:c * k].reshape(k, c).T.reshape(-1); a = q
        s.cache[i] = a.tobytes()
        return s.cache[i]
    def arr(s, n):
        r = Rd(s.ents['arr', n].b); w, c, b = r.i(), r.i(), r.i()
        return np.frombuffer(s.blob(b), '<f8' if w == 8 else '<f4', c).astype('f8')
    def tree(s, n):
        r = Rd(s.ents['tree', n].b); o = []
        for _ in range(r.i()):
            d = D(parent=r.i(), tag=r.s()); d.local = r.n(16).reshape(4, 4).T; d.pos = r.n(3); d.flags = r.i(); d.order = r.f()
            d.geo, d.mat, d.inst, d.instBlob, d.colBlob = [r.i() for _ in range(5)]; d.far = [r.i() for _ in range(5)]; d.sph = r.n(4); o.append(d)
        return o
    def mat(s, n): r = Rd(s.ents['mat', n].b); return r.i(), r.i()
    def tex(s, n): return Rd(s.ents['tex', n].b).i()
    def attr(s, g, n):
        a = s.geos[g].at.get(n)
        if a is None: return None
        t = GLT[a.type]; v = np.frombuffer(s.blob(a.blob), t).reshape(a.count, -1)[:, :a.size].astype('f4')
        if a.norm: v = np.maximum(v / np.iinfo(np.dtype(t)).max, -1)
        return v
    def index(s, g, k=0):
        x = s.geos[g].ix[k]
        if not x.count: x = s.geos[g].ix[0]
        if not x.count: return np.arange(s.geos[g].at.position.count)
        return np.frombuffer(s.blob(x.blob), GLT[x.type], x.count).astype('i4')
