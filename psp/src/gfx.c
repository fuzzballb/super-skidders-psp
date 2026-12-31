#undef mips // the compiler defines this word
// Files, pictures, meshes and the PSP's graphics chip
typedef struct { char name[16]; u32 at, len; } Chunk;
typedef struct { u8 *d; Chunk *c; int n; } File;
static void load_tick(u32 bytes);
static void *file_get(const File *f, const char *name, int *len) {
    for (int i = 0; i < f->n; i++) if (!strncmp(f->c[i].name, name, 16)) { if (len) *len = f->c[i].len; return f->d + f->c[i].at; }
    die("Missing in the game data: %s", name);
    return 0;
}
static bool file_has(const File *f, const char *name) { for (int i = 0; i < f->n; i++) if (!strncmp(f->c[i].name, name, 16)) return true; return false; }
static void read_all(SceUID q, u8 *o, u32 n, const char *path) { while (n) { u32 k = MINV(n, 512 << 10); if (sceIoRead(q, o, k) != (int)k) die("Can't read %s", path); o += k; n -= k; load_tick(k); } }
static void file_free(File *f) { free(f->d); free(f->c); memset(f, 0, sizeof *f); }
// apart: one piece that is only loaded if there is memory to spare, into *extra
static void file_load(File *f, const char *path, const char *apart, u8 **extra) {
    u32 h[4], end;
    SceUID q = sceIoOpen(path, PSP_O_RDONLY, 0777);
    if (q < 0 || sceIoRead(q, h, 16) != 16 || memcmp(h, "SKPS", 4)) die("Can't read %s\nCopy the whole game folder to the PSP.", path);
    f->n = h[1]; end = h[2];
    f->c = xalloc(f->n * sizeof(Chunk));
    sceIoRead(q, f->c, f->n * sizeof(Chunk));
    Chunk *a = 0;
    for (int i = 0; apart && i < f->n; i++) if (!strncmp(f->c[i].name, apart, 16)) a = &f->c[i];
    u32 cut = a ? a->at : end, back = a ? (a->at + a->len + 63) & ~63 : end;
    if (back > end) back = end;
    f->d = memalign(64, cut + end - back + 64);
    if (!f->d) die("Out of memory for %s", path);
    sceIoLseek32(q, 0, PSP_SEEK_SET);
    read_all(q, f->d, cut, path);
    if (back < end) { sceIoLseek32(q, back, PSP_SEEK_SET); read_all(q, f->d + cut, end - back, path); }
    for (int i = 0; i < f->n; i++) if (&f->c[i] != a && f->c[i].at >= back && a) f->c[i].at -= back - cut;
    if (a) {
        void *volatile spare = malloc(a->len + (4 << 20)); // room for the cars and the rest of the game
        *extra = 0;
        if (spare) { free(spare); *extra = memalign(64, a->len); }
        if (*extra) { sceIoLseek32(q, cut, PSP_SEEK_SET); read_all(q, *extra, a->len, path); }
        a->len = 0;
    }
    sceIoClose(q);
}

// ── the screen: two pictures of 16 bits and the depths in video memory, the rest is for textures
#define SW 480
#define SH 272
#define VRAM ((u8 *)0x04000000)
#define VTEX (512 * 272 * 2 * 3)
static u32 __attribute__((aligned(64))) gu_list[(512 << 10) / 4];
static u32 vram_at = VTEX, vram_keep = VTEX;
static void *vram_put(const void *d, u32 n) { // falls back on normal memory when full
    n = (n + 63) & ~63;
    if (vram_at + n > 2 << 20) return (void *)d;
    u8 *o = VRAM + vram_at;
    memcpy((void *)((u32)o | 0x40000000), d, n);
    vram_at += n;
    return o;
}
static bool cull_now = true;
static u32 clip_us; // time spent cutting, for tests
static struct { u32 tris, draws, list, part[8]; } stat; // part: triangles per layer, for tests
static u32 part_us[8], part_t;
#define PART(k) (stat.part[k] = stat.tris, part_us[k] += real_us() - part_t, part_t = real_us())
static double detail = 1;
static int trying; // for measuring on a real PSP: 1 no crew, 2 plain ground, 3 simple scenery
 // goes down when a picture threatens to come late, see main.c
static int drawn; // which of the two pictures is being drawn

typedef struct { u8 psm, mips; u16 w, h; const u8 *px, *fine; const u32 *clut; } Pic; // fine: a biggest size kept apart
static const Pic *tex_now;
static float tex_scale_now;
static void tex_bind(const Pic *p, float us) {
    if (p == tex_now && us == tex_scale_now) return;
    if (!p) { sceGuDisable(GU_TEXTURE_2D); tex_now = 0; return; }
    if (!tex_now) sceGuEnable(GU_TEXTURE_2D);
    if (p != tex_now) {
        if (p->psm == GU_PSM_T8) { sceGuClutMode(GU_PSM_8888, 0, 0xff, 0); sceGuClutLoad(32, p->clut); sceGuTexMode(GU_PSM_T8, 0, 0, 1); sceGuTexFilter(GU_LINEAR, GU_LINEAR); sceGuTexImage(0, p->w, p->h, p->w, p->px); }
        else {
            const u8 *q = p->px;
            int w = p->w, h = p->h;
            sceGuTexMode(p->psm, p->mips - 1, 0, 0);
            sceGuTexFilter(p->mips > 1 ? GU_LINEAR_MIPMAP_NEAREST : GU_LINEAR, GU_LINEAR);
            if (p->mips > 1) sceGuTexLevelMode(GU_TEXTURE_AUTO, -0.9f); // sharper: the road is always seen at a low angle
            for (int i = 0; i < p->mips; i++) { const u8 *a = i || !p->fine ? q : p->fine; sceGuTexImage(i, w, h, w, a); if (a == q) q += w * h / 2; w /= 2; h /= 2; }
        }
    }
    sceGuTexScale(us, us);
    tex_now = p; tex_scale_now = us;
}
static Pic pic8(int w, int h, const u8 *d, bool fast) { if (fast) d = vram_put(d, 1024 + w * h); Pic p = { GU_PSM_T8, 1, w, h, d + 1024, 0, (const u32 *)d }; return p; }

// ── cameras
typedef struct { V3 pos, right, up, back; double fov, aspect, near_, far_; M4 view, proj, vp; Frustum f; } Camera;
static Camera cam = { { 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, 40, (float)SW / SH, 1, 600 };
static void cam_look(Camera *c, V3 at) { c->back = vnorm(vsub(c->pos, at)); c->right = vnorm(vcross(v3(0, 1, 0), c->back)); c->up = vcross(c->back, c->right); }
static void cam_update(Camera *c, double shift) {
    double t = tan(c->fov * PI / 360) * c->near_, r = t * c->aspect;
    c->view = m4_view(c->pos, c->right, c->up, c->back);
    c->proj = m4_frustum(-r * (1 + shift), r * (1 - shift), -t, t, c->near_, c->far_);
    c->vp = m4_mul(&c->proj, &c->view);
    c->f = frustum_of(&c->vp);
}
static double cam_depth(V3 p) { return -vdot(cam.back, vsub(p, cam.pos)); }
static void set_model(const M4 *m) { sceGuSetMatrix(GU_MODEL, (const ScePspFMatrix4 *)m->m); }
static void use_cam(const Camera *c) { sceGuSetMatrix(GU_PROJECTION, (const ScePspFMatrix4 *)c->proj.m); sceGuSetMatrix(GU_VIEW, (const ScePspFMatrix4 *)c->view.m); }
static u32 bgr(V3 c) { return 0xff000000 | (u32)(clampd(c.z, 0, 1) * 255) << 16 | (u32)(clampd(c.y, 0, 1) * 255) << 8 | (u32)(clampd(c.x, 0, 1) * 255); }

static void gfx_init(void) {
    sceGuInit();
    sceGuStart(GU_DIRECT, gu_list);
    sceGuDrawBuffer(GU_PSM_5650, (void *)0, 512);
    sceGuDispBuffer(SW, SH, (void *)(512 * 272 * 2), 512);
    sceGuDepthBuffer((void *)(512 * 272 * 4), 512);
    sceGuOffset(2048 - SW / 2, 2048 - SH / 2);
    sceGuViewport(2048, 2048, SW, SH);
    sceGuDepthRange(65535, 0);
    sceGuDepthFunc(GU_GEQUAL);
    sceGuScissor(0, 0, SW, SH);
    sceGuEnable(GU_SCISSOR_TEST); sceGuEnable(GU_CLIP_PLANES); sceGuEnable(GU_DITHER);
    static const ScePspIMatrix4 D = { { -4, 0, -3, 1 }, { 2, -2, 3, -1 }, { -3, 1, -4, 0 }, { 3, -1, 2, -2 } };
    sceGuSetDither(&D);
    sceGuShadeModel(GU_SMOOTH);
    sceGuFrontFace(GU_CCW);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexOffset(0, 0);
    sceGuClearColor(0); sceGuClearDepth(0); sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
}
static void frame_begin(u32 clear) {
    sceGuStart(GU_DIRECT, gu_list);
    sceGuDepthMask(GU_FALSE);
    sceGuClearColor(clear); sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);
    sceGuEnable(GU_TEXTURE_2D); sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_BLEND); sceGuDisable(GU_ALPHA_TEST); sceGuDisable(GU_LIGHTING); sceGuDisable(GU_FOG);
    sceGuEnable(GU_DEPTH_TEST); sceGuEnable(GU_CULL_FACE);
    tex_now = 0; tex_scale_now = 0; cull_now = true; part_t = real_us();
    memset(&stat, 0, sizeof stat);
}
static void blend(int kind) { // 0 off, 1 see-through, 2 glow
    if (!kind) { sceGuDisable(GU_BLEND); sceGuEnable(GU_DITHER); return; }
    sceGuEnable(GU_BLEND); sceGuDisable(GU_DITHER); // or every layer of smoke adds the pattern again
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, kind == 1 ? GU_ONE_MINUS_SRC_ALPHA : GU_FIX, 0, 0xffffff);
}

// ── meshes: groups of triangles with 16 bit points
typedef struct { short tex; u8 kind, flags; u32 v, i, n; u16 nv, stride; float us; } Group; // flags: 1 both sides, 2 strip, 4 lit
typedef struct { Group *g; int n; u8 *v; u16 *i; } Mesh;
static Mesh mesh_get(const File *f, const char *n) { char k[20]; int l; Mesh m; sprintf(k, "%s.g", n); m.g = file_get(f, k, &l); m.n = l / sizeof(Group); sprintf(k, "%s.v", n); m.v = file_get(f, k, 0); sprintf(k, "%s.i", n); m.i = file_get(f, k, 0); return m; }
static int group_type(const Group *g) { return (g->tex >= 0 ? GU_TEXTURE_16BIT : 0) | GU_COLOR_5650 | (g->flags & 4 ? GU_NORMAL_8BIT : 0) | GU_VERTEX_16BIT | GU_INDEX_16BIT | GU_TRANSFORM_3D; }
static void set_cull(bool on) { if (on == cull_now) return; cull_now = on; if (on) sceGuEnable(GU_CULL_FACE); else sceGuDisable(GU_CULL_FACE); }

// The chip drops triangles that reach far outside the picture, so big ones close to the
// camera are cut here first. pos, colour: where they sit in a point; uv always comes first
#define CLIPV 8192
#define NEWV 3000
static float clipP[CLIPV][4] __attribute__((aligned(16))); static u8 clipC[CLIPV];
static u8 clipN[NEWV * 12] __attribute__((aligned(16)));
typedef struct { float x, y, w, a[8]; } CV;
static void clip_draw_(const u8 *v, const u16 *ix, int n, int nv, int stride, bool strip, int col, int pos, int type, const M4 *model) {
    M4 m = m4_mul(&cam.vp, model);
    const float GX = 4, GY = 6, NW = cam.near_ * 1.02f;
    int any = 0, all = 31, prim = strip ? GU_TRIANGLE_STRIP : GU_TRIANGLES;
    if (nv > CLIPV) { sceGuDrawArray(prim, type, n, ix, v); return; }
    // where each point lands, and outside which of the five planes it is, on the vector unit
    M4 __attribute__((aligned(16))) a = m, b;
    for (int c = 0; c < 4; c++) { float x = m.m[c * 4], y = m.m[c * 4 + 1], w = m.m[c * 4 + 3]; b.m[c * 4] = GX * w - x; b.m[c * 4 + 1] = GX * w + x; b.m[c * 4 + 2] = GY * w - y; b.m[c * 4 + 3] = GY * w + y; }
    __asm__ volatile("lv.q C000, 0(%0)\nlv.q C010, 16(%0)\nlv.q C020, 32(%0)\nlv.q C030, 48(%0)\nlv.q C100, 0(%1)\nlv.q C110, 16(%1)\nlv.q C120, 32(%1)\nlv.q C130, 48(%1)\nmtv %2, S232\nvzero.q C220\n" :: "r"(&a), "r"(&b), "r"(NW), "m"(a), "m"(b));
    const u8 *s = v + pos;
    float *to = clipP[0];
    for (int i = 0; i < nv; i++, s += stride, to += 4) {
        u32 xy = *(const u16 *)s | (u32)*(const u16 *)(s + 2) << 16, z = *(const u16 *)(s + 4), c, d;
        __asm__ volatile("mtv %2, S200\nmtv %3, S201\nvs2i.p C210, C200\nvi2f.q C210, C210, 31\nvhtfm4.q C300, E000, C210\nvhtfm4.q C310, E100, C210\nsv.q C300, 0(%4)\nvcmp.q LT, C310, C220\nvnop\nmfvc %0, $131\nvcmp.s LT, S303, S232\nvnop\nmfvc %1, $131\n" : "=&r"(c), "=&r"(d) : "r"(xy), "r"(z), "r"(to) : "memory");
        c = (c & 15) << 1 | (d & 1);
        clipC[i] = c; any |= c; all &= c;
    }
    if (all) return;
    if (!any) { sceGuDrawArray(prim, type, n, ix, v); return; }
    // the chip draws them all; the ones it would drop are drawn once more, in pieces that fit
    sceGuDrawArray(prim, type, n, ix, v);
    int nn = 0, step = strip ? 1 : 3;
    for (int i = 0; i + 2 < n; i += step) {
        int a = ix[i], b = ix[i + 1], c = ix[i + 2];
        if (!(clipC[a] | clipC[b] | clipC[c]) || (clipC[a] & clipC[b] & clipC[c])) continue;
        if (strip) { if (a == b || b == c || a == c) continue; if (i & 1) { int t = a; a = b; b = t; } }
        int ca = clipC[a], cb = clipC[b], cc = clipC[c];
        CV P[2][10]; int cnt = 3, id[3] = { a, b, c }, side = 0;
        for (int q = 0; q < 3; q++) {
            const u8 *s = v + id[q] * stride; const short *p = (const short *)(s + pos); const u16 *t = (const u16 *)s; CV *o = &P[0][q];
            o->x = clipP[id[q]][0]; o->y = clipP[id[q]][1]; o->w = clipP[id[q]][3];
            o->a[0] = p[0]; o->a[1] = p[1]; o->a[2] = p[2]; o->a[3] = pos >= 4 ? t[0] : 0; o->a[4] = pos >= 4 ? t[1] : 0;
            u32 cl = col >= 0 ? *(const u16 *)(s + col) : 0; o->a[5] = cl & 31; o->a[6] = cl >> 5 & 63; o->a[7] = cl >> 11;
        }
        for (int e = 0; e < 5 && cnt; e++) {
            if (!((ca | cb | cc) >> e & 1)) continue;
            CV *in_ = P[side], *o = P[side ^ 1]; int m_ = 0;
#define DIST(c) (e == 0 ? (c)->w - NW : e == 1 ? GX * (c)->w - (c)->x : e == 2 ? GX * (c)->w + (c)->x : e == 3 ? GY * (c)->w - (c)->y : GY * (c)->w + (c)->y)
            for (int q = 0; q < cnt; q++) {
                CV *s = &in_[q], *t = &in_[q + 1 == cnt ? 0 : q + 1]; float d0 = DIST(s), d1 = DIST(t);
                if (d0 >= 0) o[m_++] = *s;
                if ((d0 >= 0) != (d1 >= 0)) { float f = d0 / (d0 - d1), *x = (float *)s, *y = (float *)t, *z = (float *)&o[m_++]; for (int j = 0; j < 11; j++) z[j] = x[j] + (y[j] - x[j]) * f; }
            }
            cnt = m_; side ^= 1;
        }
        for (int q = 1; q + 1 < cnt && nn + 3 <= NEWV; q++) for (int j = 0; j < 3; j++) {
            CV *s = &P[side][j ? q + j - 1 : 0]; u8 *o = clipN + nn++ * stride; short *p = (short *)(o + pos); u16 *t = (u16 *)o;
            if (pos >= 4) { t[0] = (u16)s->a[3]; t[1] = (u16)s->a[4]; }
            if (col >= 0) *(u16 *)(o + col) = (u16)((int)s->a[5] | (int)s->a[6] << 5 | (int)s->a[7] << 11);
            for (int r = 0; r < 3; r++) p[r] = (short)floorf(s->a[r] + 0.5f);
        }
    }
    if (nn) { u8 *o = sceGuGetMemory(nn * stride); memcpy(o, clipN, nn * stride); sceGuDrawArray(GU_TRIANGLES, type & ~GU_INDEX_16BIT, nn, 0, o); }
}
static void clip_draw(const u8 *v, const u16 *ix, int n, int nv, int stride, bool strip, int col, int pos, int type, const M4 *model) {
    if (clock_fake < 0) { clip_draw_(v, ix, n, nv, stride, strip, col, pos, type, model); return; }
    u32 t = real_us();
    clip_draw_(v, ix, n, nv, stride, strip, col, pos, type, model);
    clip_us += real_us() - t;
}
static void draw_group(const Mesh *m, const Group *g, const Pic *tex, const M4 *model, bool close) {
    tex_bind(g->tex >= 0 ? &tex[g->tex] : 0, g->us);
    set_cull(!(g->flags & 1));
    if (close) clip_draw(m->v + g->v, (u16 *)((u8 *)m->i + g->i), g->n, g->nv, g->stride, g->flags & 2, g->tex >= 0 ? 4 : 0, g->tex >= 0 ? 6 : 2, group_type(g), model);
    else sceGuDrawArray(g->flags & 2 ? GU_TRIANGLE_STRIP : GU_TRIANGLES, group_type(g), g->n, (u8 *)m->i + g->i, m->v + g->v);
    stat.tris += g->flags & 2 ? g->n - 2 : g->n / 3; stat.draws++;
}

// ── soft shapes for shadows, smoke, lamps and light beams, drawn once at the start
static u8 fxPx[1024 + 64 * 64] __attribute__((aligned(64)));
static Pic fxPic, uiPic;
static u32 ramp[256] __attribute__((aligned(64))); // white, from clear to solid
static void fx_picture(void) {
    static u8 a[64][64];
    for (int i = 0; i < 256; i++) ramp[i] = 0xffffff | (u32)i << 24;
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        float u = (x + 0.5f) / 16 - 1, v = (y + 0.5f) / 16 - 1, r = hypot(u, v), dx = MAXV(0, fabs(u) - 0.55f) / 0.4f, dy = MAXV(0, fabs(v) - 0.45f) / 0.5f;
        a[y][x] = (u8)(255 * (1 - smoothd(0.05f, 1, hypot(dx, dy))));                          // shadow of a car
        a[y][x + 32] = (u8)(255 * (1 - smoothd(0.15f, 0.97f, r + 0.1f * sin(u * 7) * sin(v * 6)))); // smoke
        a[y + 32][x] = (u8)(255 * (1 - smoothd(0.7f, 0.95f, r)));                              // dot
        a[y + 32][x + 32] = (u8)(255 * (1 - smoothd(0.1f, 0.95f, fabs(u))) * smoothd(0, 0.25f, (y + 0.5f) / 32) * (1 - smoothd(0.25f, 1, (y + 0.5f) / 32))); // beam
    }
    memcpy(fxPx, ramp, 1024);
    u8 *o = fxPx + 1024;
    for (int y = 0; y < 64; y += 8) for (int x = 0; x < 64; x += 16) for (int r = 0; r < 8; r++, o += 16) memcpy(o, &a[y + r][x], 16);
    fxPic = pic8(64, 64, fxPx, true);
}
