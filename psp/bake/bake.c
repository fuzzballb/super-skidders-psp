// The PC game's own renderer, used once on a PC to paint what the PSP can't work out by itself:
//   ground.LEVEL   the land seen straight from above, with light and shadows
//   outer.LEVEL    the land outside the map
//   tree.LEVEL.K.V tree K seen from the race camera (V 0) and from the side (V 1), with alpha
// bake <skidders.dat> <output folder> <level>
#include "../../src/base.h"
#include "gen/pak.c"
#include "gen/gl.c"
#include "gen/track.c"
#include "gen/sim.c"
#include "gen/render.c"
#include "gen/view.c"
#include <EGL/egl.h>
#include <EGL/eglext.h>
static void snd_beep(double f, double dur, int type, double vol, double delay) {}
static void snd_thud(double k) {} static void snd_launch(double v) {} static void snd_explosion(double v, bool b) {} static void snd_silence(void) {} static void snd_fanfare(bool w) {}
static void rumble(double a, double b, double c) {} static void toast(const char *t, double ms) {} static void start_level(int L, int m) {} static void prefs_save(void) {}
static const char *nice(const char *s) { return s; } static void gpu_mark(int p) {}
static void egl_open(void) {
    PFNEGLQUERYDEVICESEXTPROC qd = (void *)eglGetProcAddress("eglQueryDevicesEXT");
    PFNEGLGETPLATFORMDISPLAYEXTPROC gp = (void *)eglGetProcAddress("eglGetPlatformDisplayEXT");
    EGLDeviceEXT dv[8]; EGLint n = 0;
    qd(8, dv, &n);
    for (int i = 0; i < n; i++) {
        EGLDisplay d = gp(EGL_PLATFORM_DEVICE_EXT, dv[i], 0);
        EGLint a, b, c;
        if (!eglInitialize(d, &a, &b)) continue;
        eglBindAPI(EGL_OPENGL_API);
        static const EGLint at[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_NONE }, ct[] = { EGL_CONTEXT_MAJOR_VERSION, 4, EGL_CONTEXT_MINOR_VERSION, 3, EGL_NONE };
        EGLConfig cf;
        if (!eglChooseConfig(d, at, &cf, 1, &c) || !c) continue;
        EGLContext x = eglCreateContext(d, cf, 0, ct);
        if (x && eglMakeCurrent(d, 0, 0, x)) { gl_load(); printf("%s\n", glGetString(GL_RENDERER)); return; }
    }
    die("no graphics chip to draw with");
}
// the last step of the PC game's picture: light to screen colours
static double pSat = 1; static float pLift[3];
static void tone(const float *c, float *o) {
    double v[3], a[3], q[3], k = look.expo * 1.55;
    static const double A[9] = { .59719, .07600, .02840, .35458, .90834, .13383, .04823, .01566, .83777 }, B[9] = { 1.60475, -.10208, -.00327, -.53108, 1.10813, -.07276, -.07367, -.00605, 1.07602 };
    for (int i = 0; i < 3; i++) v[i] = (A[i] * c[0] + A[3 + i] * c[1] + A[6 + i] * c[2]) * k;
    for (int i = 0; i < 3; i++) a[i] = (v[i] * (v[i] + .0245786) - .000090537) / (v[i] * (.983729 * v[i] + .4329510) + .238081);
    for (int i = 0; i < 3; i++) q[i] = pow(clampd(B[i] * a[0] + B[3 + i] * a[1] + B[6 + i] * a[2], 0, 1), 1 / 2.2);
    double l = q[0] * .2126 + q[1] * .7152 + q[2] * .0722;
    for (int i = 0; i < 3; i++) { double x = l + (q[i] - l) * pSat; x += (x * x * (3 - 2 * x) - x) * .22; x += pLift[i] * (1 - x) * (1 - l) * .5; o[i] = (float)clampd(x, 0, 1); }
}
static GLuint fbo, ctex, dtex; static int FS;
static void target(int s) {
    FS = s;
    glGenTextures(1, &ctex); glGenTextures(1, &dtex); glGenFramebuffers(1, &fbo);
    glActiveTexture(GL_TEXTURE0 + 15);
    glBindTexture(GL_TEXTURE_2D, ctex); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, s, s, 0, GL_RGBA, GL_FLOAT, 0); tex_params(GL_TEXTURE_2D, 0, 0, 0, 0);
    glBindTexture(GL_TEXTURE_2D, dtex); glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, s, s, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, 0); tex_params(GL_TEXTURE_2D, 0, 0, 0, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ctex, 0); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, dtex, 0);
}
static void begin(float a) { glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, FS, FS); st_reset(); glDepthMask(1); glClearColor(0, 0, 0, a); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); }
static Camera ortho_cam(V3 pos, V3 right, V3 up, V3 back, double rx, double ry, double n, double f) {
    Camera c = { pos, right, up, back };
    c.proj = m4_id();
    c.proj.m[0] = (float)(1 / rx); c.proj.m[5] = (float)(1 / ry); c.proj.m[10] = (float)(-2 / (f - n)); c.proj.m[14] = (float)(-(f + n) / (f - n));
    c.view = m4_view(pos, right, up, back); c.vp = m4_mul(&c.proj, &c.view); c.f = frustum_of(&c.vp);
    return c;
}
static bool is_wagon(Tree *t, int i) { while (i >= 0) { if (!strcmp(t->nodes[i].tag, "wagon") || !strcmp(t->nodes[i].tag, "wheels")) return true; i = t->nodes[i].parent; } return false; }
static void shadows(V3 at, double rad) {
    aim_sun(at, rad);
    stamp++; nItem = 0;
    collect(&side, &sun.f, sun.pos, true); collect(&bridge, &sun.f, sun.pos, true); collect(&nature, &sun.f, sun.pos, true);
    draw_shadows(sun.fbo, sun.size, &sun.vp);
    draw_ground_shadow();
    bind_tex(U_SHADOW, GL_TEXTURE_2D, sun.tex); bind_tex(U_ENV, GL_TEXTURE_2D, envTex);
}
static float *px;
static void save_tone(const char *path, int out, bool alpha) { // shrinks FS x FS to out x out
    int k = FS / out;
    u8 *o = xalloc(out * out * 4);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glPixelStorei(0x0D05, 1);
    glReadPixels(0, 0, FS, FS, GL_RGBA, GL_FLOAT, px);
#pragma omp parallel for
    for (int y = 0; y < out; y++) for (int x = 0; x < out; x++) {
        float s[4] = { 0 }, t[3];
        for (int j = 0; j < k; j++) for (int i = 0; i < k; i++) {
            float *q = px + (((size_t)(out - 1 - y) * k + j) * FS + x * k + i) * 4, a = alpha ? q[3] > 0.5f : 1;
            if (!a) continue;
            tone(q, t);
            s[0] += t[0]; s[1] += t[1]; s[2] += t[2]; s[3] += 1;
        }
        u8 *d = o + (y * out + x) * 4;
        for (int c = 0; c < 3; c++) d[c] = s[3] ? (u8)(s[c] / s[3] * 255 + 0.5f) : 0;
        d[3] = (u8)(s[3] / (k * k) * 255 + 0.5f);
    }
    FILE *f = fopen(path, "wb"); fwrite(o, 4, out * out, f); fclose(f); free(o);
}
int main(int n, char **v) {
    char p[400];
    int L = atoi(v[3]), S = 512;
    clock_init(); log_file = stderr;
    strcpy(save_dir, "/nonexistent");
    pak_open(v[1]);
    levels_info();
    egl_open(); glGetIntegerv(0x84FF, &anisoMax);
    winW = winH = 1024;
    render_init();
    { Uni *u = mat_uni(postMat[4], "sat"); if (u) pSat = u->d[0]; u = mat_uni(postMat[4], "lift"); if (u) memcpy(pLift, u->d, 12); printf("sat %g lift %g %g %g\n", pSat, pLift[0], pLift[1], pLift[2]); }
    qIdx = 4; targets_make();
    camOrtho = 1;
    track_load(L);
    { int c; char k[32]; sprintf(k, "L%d.track", L); double *t = arr_load(k, &c); if (c != SDF_N * SDF_N * 4) die("road map of %d numbers", c); for (int i = 0; i < c; i++) sdf[i] = (float)t[i]; free(t); } // the web game's own: it knows about the pit lane
    track_check();
    scenery_light(); scenery_ground();
    scenery_objects();
    Inst decal = level_tree("decal"); inst_update(&decal);
    nature = level_tree("nature"); inst_update(&nature);
    for (int i = 0; i < side.t->n; i++) if (side.t->nodes[i].inst) for (int k = 0; k < 5; k++) side.t->nodes[i].far[k] = side.t->nodes[i].inst;
    for (int i = 0; i < nature.t->n; i++) { Node *d = &nature.t->nodes[i]; int q = d->parent; if (d->inst) for (int k = 0; k < 5; k++) d->far[k] = d->inst; if (d->geo >= 0 && geos[d->geo].ixCount[0] == 6) nature.n[i].vis = 0; }
    for (int i = 0; i < bridge.t->n; i++) if (is_wagon(bridge.t, i)) bridge.n[i].vis = 0;
    slotBase = 2; // full shaders, no flash, no lamps
    env.fogD = 0; G.time = 0; G.see = 0; G.lodX = 1e6; G.lodY = 0; G.carPos = v3(0, -99, 0);
    target(2048); px = xalloc((size_t)FS * FS * 16);
    // the map in 10 by 10 squares of 20
    sprintf(p, "%s/ground.%d", v[2], L);
    FILE *all = fopen(p, "wb");
    for (int ty = 0; ty < 10; ty++) for (int tx = 0; tx < 10; tx++) {
        double x = tx * 20 + 10, z = ty * 20 + 10;
        V3 at = v3(x, world_y(x, z), z);
        shadows(at, 34);
        cam = ortho_cam(v3(x, at.y + 24, z), v3(1, 0, 0), v3(0, 0, -1), v3(0, 1, 0), 10, 10, -300, 300);
        G.focus = at;
        begin(1);
        nItem = 0; collect(&outer, &cam.f, cam.pos, false);
        draw_ground();
        if (!getenv("NOGRASS")) draw_grass();
        draw_items(1000, 1005);
        nItem = 0; collect(&decal, &cam.f, cam.pos, false); draw_items(0, 1000);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo); glPixelStorei(0x0D05, 1); glReadPixels(0, 0, FS, FS, GL_RGBA, GL_FLOAT, px);
        { static u8 *o; int k = FS / S; if (!o) o = xalloc(S * S * 3); 
#pragma omp parallel for
            for (int j = 0; j < S; j++) for (int i = 0; i < S; i++) { float s[3] = { 0 }, t[3]; for (int b = 0; b < k; b++) for (int a = 0; a < k; a++) { tone(px + (((size_t)(S - 1 - j) * k + b) * FS + i * k + a) * 4, t); for (int c = 0; c < 3; c++) s[c] += t[c]; } for (int c = 0; c < 3; c++) o[(j * S + i) * 3 + c] = (u8)(s[c] / (k * k) * 255 + 0.5f); } fwrite(o, 3, S * S, all); }
    }
    fclose(all);
    // everything around it, 1200 across
    aim_sun(v3(100, 5, 100), 160); stamp++; nItem = 0; draw_shadows(sun.fbo, sun.size, &sun.vp);
    bind_tex(U_SHADOW, GL_TEXTURE_2D, sun.tex); bind_tex(U_ENV, GL_TEXTURE_2D, envTex);
    double R = atof(v[4]);
    cam = ortho_cam(v3(100, 60, 100), v3(1, 0, 0), v3(0, 0, -1), v3(0, 1, 0), R, R, -900, 900);
    begin(1);
    nItem = 0; collect(&outer, &cam.f, cam.pos, false);
    draw_items(0, 1000); draw_ground(); draw_items(1000, 1005);
    sprintf(p, "%s/outer.%d", v[2], L); save_tone(p, 1024, false);
    // trees: lines of "k cx cy cz halfwidth halfheight view n geo mat geo mat ..." from convert.py
    sprintf(p, "%s/trees.%d.txt", v[2], L);
    FILE *f = fopen(p, "r");
    int k, view, m;
    double cx, cy, cz, hw, hh;
    static float ID[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    GLuint idv; glGenBuffers(1, &idv); glBindBuffer(GL_ARRAY_BUFFER, idv);
    M4 far_ = m4_trans(0, 500, 0); // well away from everything's shadow
    glBufferData(GL_ARRAY_BUFFER, 64, far_.m, GL_STATIC_DRAW); (void)ID;
    while (f && fscanf(f, "%d %lf %lf %lf %lf %lf %d %d", &k, &cx, &cy, &cz, &hw, &hh, &view, &m) == 8) {
        Tree t = { m, xalloc(m * sizeof(Node)) };
        for (int i = 0; i < m; i++) {
            Node *d = &t.nodes[i];
            d->parent = -1; d->local = m4_id(); d->flags = 3; d->inst = 1; d->instBlob = d->colBlob = -1; d->instVbo = idv; d->sph[3] = -1;
            for (int q = 0; q < 5; q++) d->far[q] = 1;
            if (fscanf(f, "%d %d", &d->geo, &d->mat) != 2) break;
        }
        Inst s = inst_new(&t); inst_update(&s);
        V3 c = v3(cx, cy + 500, cz);
        aim_sun(c, 12); stamp++; nItem = 0;
        for (int i = 0; i < m; i++) { Item it = { &s, i, 0, 0 }; items[nItem++] = it; }
        draw_shadows(sun.fbo, sun.size, &sun.vp); bind_tex(U_SHADOW, GL_TEXTURE_2D, sun.tex); bind_tex(U_ENV, GL_TEXTURE_2D, envTex);
        double el = view ? 0.12 : 0.74, az = PI / 4;
        V3 b = v3(cos(el) * cos(az), sin(el), cos(el) * sin(az)), r = vnorm(vcross(v3(0, 1, 0), b)), u = vcross(b, r);
        cam = ortho_cam(vadd(c, vmul(b, 24)), r, u, b, hw, hh, -100, 200);
        begin(0);
        for (int i = 0; i < nItem; i++) draw_item(&items[i], &cam);
        sprintf(p, "%s/tree.%d.%d.%d", v[2], L, k, view); save_tone(p, 256, true);
    }
    printf("level %d done, GL error %x\n", L, glGetError());
    return 0;
}
