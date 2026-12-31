// sound <out folder>: plays the PC game's sound maker into files, which the PSP then only has to mix
#include "windows.h"
#include "../../src/base.h"
static double look_wet;
enum { SINE, TRIANGLE, SQUARE, SAW };
#define EnterCriticalSection(x)
#define LeaveCriticalSection(x)
#define MemoryBarrier()
#include "gen/audio_part.c"
static const char *dir;
static void out(const char *name, const float *d, int n) { char f[300]; sprintf(f, "%s/%s.f32", dir, name); FILE *q = fopen(f, "wb"); fwrite(d, 4, n, q); fclose(q); }
static void flat(Snd *s, const char *name, int count, double sec) { // one or more one-off sounds in one file
    int N = (int)(sec * SR) / BLOCK * BLOCK; float *L = xalloc(N * 4), *R = xalloc(N * 4);
    for (int k = 0; k < count; k++) { s[k].on = true; for (int o = 0; o < N && s[k].on; o += BLOCK) snd_render(&s[k], L + o, R + o, BLOCK); }
    out(name, L, N);
}
int main(int c, char **v) {
    dir = v[1]; (void)c;
    for (int i = 0; i < SR; i++) noiseBuf[i] = anoise();
    char n[60];
    static const double RN[] = { 0, .3, .52, .75, 1 };
    for (int k = 0; k < COUNT(ENGINES); k++) for (int r = 0; r < 5; r++) for (int l = 0; l < 2; l++) {
        const Engine *E = &ENGINES[k]; Voice V; memset(&V, 0, sizeof V);
        double rpm = E->idle + (E->red - E->idle) * RN[r], cyc = 120 / rpm; int nc = MAXV(2, (int)(0.62 / cyc + .5)), N = (int)(nc * cyc * SR + .5), F = (int)(cyc * SR * MAXV(1, (int)(.08 / cyc))), warm = SR / 2;
        V.t.kind = k; V.t.rpm = V.rpm = (float)rpm; V.t.red = (float)E->red; V.t.load = V.load = (float)(l ? 1 : .04); V.t.vol = V.vol = 1;
        voice_kind(&V, k); V.wasLoad = (float)l;
        int T = (warm + N + F + BLOCK - 1) / BLOCK * BLOCK; float *L = xalloc(T * 4), *R = xalloc(T * 4); static Biq hp, wm, pr;
        biq_set(&hp, F_HIGH, 32, 1, 0); biq_set(&wm, F_SHELF, 110, 1, 3); biq_set(&pr, F_PEAK, 2400, 0.8, 1.5);
        for (int o = 0; o < T; o += BLOCK) { V.drift = 0; voice_render(&V, L + o, R + o, BLOCK); }
        for (int i = 0; i < T; i++) L[i] = biq_run(&pr, biq_run(&wm, biq_run(&hp, L[i])));
        float *x = L + warm; for (int i = 0; i < F; i++) { float a = (float)i / F; x[i] = x[i] * a + x[N + i] * (1 - a); }
        sprintf(n, "eng.%d.%d.%d", k, r, l); out(n, x, N);
    }
    make_tyres(); make_blast(0); make_blast(1);
    out("squeal", squeal.d, squeal.n); out("scrub", scrub.d, scrub.n);
    for (int b = 0; b < 2; b++) { float *m = xalloc(blast[b].n * 4); for (int i = 0; i < blast[b].n; i++) m[i] = (blast[b].d[0][i] + blast[b].d[1][i]) * .5f; out(b ? "blast1" : "blast0", m, blast[b].n); }
    static const double TG[3][2] = { { 1200, 2 }, { 2000, 1 }, { 600, .5 } };
    for (int k = 0; k < 3; k++) { Biq q = { 0 }; int N = SR, F = SR / 5; float *x = xalloc((N + F) * 4); biq_set(&q, F_BAND, TG[k][0], TG[k][1], 0); for (int i = 0; i < N + F; i++) x[i] = biq_run(&q, anoise()); for (int i = 0; i < F; i++) { float a = (float)i / F; x[i] = x[i] * sqrtf(a) + x[N + i] * sqrtf(1 - a); } sprintf(n, "ground%d", k); out(n, x, N); }
    { Snd s[] = { { .wave = SINE, .f0 = 90, .f1 = 35, .ft = 0.12, .vol = .5f, .dur = 0.18f }, { .wave = W_NOISE, .rate = 1, .vol = .25f, .dur = .1f, .ftype = F_LOW, .fc0 = 900, .fq = 1 } }; flat(s, "thud", 2, .25); }
    { Snd s = { .wave = W_NOISE, .rate = 1, .vol = .55f, .dur = .55f, .ftype = F_BAND, .fc0 = 2600, .fc1 = 500, .fq = .8 }; flat(&s, "launch", 1, .6); }
    // the menu tune: four bars of two seconds, played twice so the end runs over into the start
    static const struct { int root, third; } BARS[] = { { 45, 3 }, { 41, 4 }, { 36, 4 }, { 43, 4 } };
    static const int ARP[] = { 0, 1, 2, 3, 2, 1, 0, 2, 1, 3, 2, 1, 0, 1, 2, 3 };
    int N = 8 * SR; float *L = xalloc((N * 2 + SR) * 4), *R = xalloc((N * 2 + SR) * 4);
    for (int st = 0; st < 128; st++) {
        int s = st % 16, root = BARS[st / 16 % 4].root, ch[] = { root + 12, root + 12 + BARS[st / 16 % 4].third, root + 19, root + 24 }, k = 0, at = st * SR / 8;
        Snd q[4]; memset(q, 0, sizeof q);
#define NOTE(m, d, w, v_) do { Snd z = { .wave = w, .f0 = 440 * pow(2, ((m) - 69) / 12.), .vol = (float)(v_), .dur = (float)(d), .att = .012f, .ftype = F_LOW, .fc0 = w == SAW ? 700 + 500 * sin(st % 64 / 64. * 2 * PI) : 420, .fc1 = 220, .fq = 3 }; q[k++] = z; } while (0)
        if (s % 2 == 0) NOTE(root + (s == 14 ? 12 : 0), .22, TRIANGLE, .5);
        NOTE(ch[ARP[s]], .24, SAW, .075);
        if (s % 4 == 2) { Snd z = { .wave = W_NOISE, .rate = 2, .vol = .1f, .dur = .04f, .ftype = F_HIGH, .fc0 = 6500, .fq = 1 }; q[k++] = z; }
        if (s % 4 == 0) { Snd z = { .wave = SINE, .f0 = 110, .f1 = 40, .ft = .1, .vol = .45f, .dur = .12f }; q[k++] = z; }
        for (int i = 0; i < k; i++) { q[i].on = true; for (int o = at; q[i].on && o + BLOCK < N * 2 + SR; o += BLOCK) snd_render(&q[i], L + o, R + o, BLOCK); }
    }
    out("music", L + N, N);
    return 0;
}
