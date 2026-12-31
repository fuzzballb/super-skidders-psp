// Sound: loops and bangs made beforehand by the PC game's own sound maker (bake/sound.c),
// mixed here at 22050 Hz on a thread of their own. The thread uses whole numbers for the loops
#define SR 22050
#define BLOCK 512
static volatile bool sound_on = true, snd_alive;
static File soundF;
typedef struct { const short *d; int n; float g; } Smp; // n without the extra sample at the end
static Smp smp_get(const char *k) { u8 *q = file_get(&soundF, k, 0); Smp s = { (short *)(q + 8), *(int *)(q + 4) - 1, *(float *)q }; return s; }
typedef struct { const char *kind; double idle, red, up; int nGear; double gears[6]; } Engine;
static const Engine ENGINES[] = {
    { "compact", 1000, 7400, 9, 5, { .24, .4, .58, .79, 1.1 } }, { "muscle", 780, 6200, 7, 4, { .29, .5, .77, 1.12 } }, { "formula", 2600, 12200, 16, 6, { .24, .37, .51, .66, .84, 1.08 } },
    { "twin", 1050, 6800, 10, 3, { .32, .6, 1.12 } }, { "six", 900, 7200, 9, 5, { .24, .4, .58, .79, 1.1 } },
};
static const float RN[5] = { 0, .3, .52, .75, 1 };
static int engine_kind(const char *shape, int cyl) { for (int i = 0; i < COUNT(ENGINES); i++) if (!strcmp(ENGINES[i].kind, shape)) return i; return cyl == 2 ? 3 : cyl == 6 ? 4 : cyl == 8 ? 1 : 0; }
static Smp engS[5][5][2], groundS[3], blastS[2], thudS, launchS;
static float engG[5][5][2];

// loops
typedef struct { const short *d; int n; float rate, l, r, pl, pr; u32 pos; int frac; } Loop; // l, r: wanted loudness; pl, pr: now
enum { L_ENG = 0, L_SQ = 20, L_SC = 22, L_TERR = 24, L_MUSIC, NLOOP };
static Loop loops[NLOOP];
static void loop_set(int i, const Smp *s, float rate, float l, float r) { Loop *q = &loops[i]; q->d = s->d; q->n = s->n; q->rate = rate; q->l = l; q->r = r; }
// one-off samples and beeps
typedef struct { const short *d; int n; volatile bool on; float rate, l, r, pos; } Hit;
static Hit hits[10]; static int hitAt;
typedef struct { volatile bool on; int type, delay, age; float ph, st, vol, dk; int len; } Beep;
static Beep beeps[16];
static u32 snd_us; static volatile int snd_peak;
static void hit_play(const Smp *s, double rate, double l, double r) { if (!snd_alive || l + r < 0.01) return; Hit *h = &hits[hitAt = (hitAt + 1) % COUNT(hits)]; h->on = false; h->d = s->d; h->n = s->n; h->rate = rate; h->l = l; h->r = r; h->pos = 0; h->on = true; }

static int mixL[BLOCK], mixR[BLOCK];
static short sndOut[2][BLOCK * 2] __attribute__((aligned(64)));
static void mix(short *out) {
    static float master;
    memset(mixL, 0, sizeof mixL); memset(mixR, 0, sizeof mixR);
    for (int i = 0; i < NLOOP; i++) {
        Loop *q = &loops[i];
        const short *d = q->d;
        int n = q->n;
        if (!d || (q->l + q->r < 0.002f && q->pl + q->pr < 0.002f)) { q->pl = q->pr = 0; continue; }
        if (q->pos >= (u32)n) q->pos = 0;
        // loudness glides in 32 small steps
        float l = q->pl, r = q->pr, dl = (q->l - l) / 32, dr = (q->r - r) / 32;
        int st = (int)(q->rate * 65536), p = q->pos, f = q->frac;
        for (int b = 0; b < BLOCK; b += 16) {
            l += dl; r += dr;
            int vl = (int)(l * 4096), vr = (int)(r * 4096);
            for (int k = b; k < b + 16; k++) {
                int s = d[p] + (((d[p + 1] - d[p]) * (f >> 6)) >> 10);
                mixL[k] += s * vl >> 12; mixR[k] += s * vr >> 12;
                f += st; p += f >> 16; f &= 0xffff;
                if (p >= n) p -= n;
            }
        }
        q->pos = p; q->frac = f; q->pl = q->l; q->pr = q->r;
    }
    for (int i = 0; i < COUNT(hits); i++) {
        Hit *h = &hits[i];
        if (!h->on) continue;
        int vl = (int)(h->l * 4096), vr = (int)(h->r * 4096);
        float p = h->pos;
        for (int k = 0; k < BLOCK; k++) { int q = (int)p; if (q >= h->n) { h->on = false; break; } int s = h->d[q]; mixL[k] += s * vl >> 12; mixR[k] += s * vr >> 12; p += h->rate; }
        h->pos = p;
    }
    for (int i = 0; i < COUNT(beeps); i++) {
        Beep *b = &beeps[i];
        if (!b->on) continue;
        int k = 0;
        if (b->delay >= BLOCK) { b->delay -= BLOCK; continue; }
        k = b->delay; b->delay = 0;
        for (; k < BLOCK; k++) {
            if (b->age++ >= b->len) { b->on = false; break; }
            float x = b->ph, w = b->type == TRIANGLE ? (x < 0.25f ? 4 * x : x < 0.75f ? 2 - 4 * x : 4 * x - 4) : x < 0.5f ? 0.8f : -0.8f;
            int s = (int)(w * b->vol);
            mixL[k] += s; mixR[k] += s;
            b->vol *= b->dk;
            if ((b->ph += b->st) >= 1) b->ph -= 1;
        }
    }
    float m1 = sound_on ? 1 : 0, dm = (m1 - master) / BLOCK;
    int pk = 0;
    for (int k = 0; k < BLOCK; k++) {
        master += dm;
        for (int c = 0; c < 2; c++) {
            // loud passages are bent gently instead of cut off
            float s = (c ? mixR[k] : mixL[k]) * master * (1 / 32768.f), a = s < 0 ? -s : s;
            if (a > 0.6f) { a = 0.6f + 0.4f * (a - 0.6f) / (a - 0.2f); s = s < 0 ? -a : a; }
            int v = (int)(s * 32767);
            out[k * 2 + c] = (short)v;
            if (v > pk) pk = v;
        }
    }
    if (pk > snd_peak) snd_peak = pk;
}
static short *snd_cap; static volatile int snd_capN; // tests record here
static int snd_thread(SceSize a, void *b) {
    (void)a; (void)b;
    pspFpuSetEnable(0);
    int n = 0;
    sceAudioSRCChReserve(BLOCK, SR, 2);
    for (;;) {
        u32 t = real_us();
        mix(sndOut[n]);
        sceKernelDcacheWritebackRange(sndOut[n], sizeof sndOut[n]);
        snd_us = real_us() - t;
        if (snd_capN >= BLOCK * 2) { memcpy(snd_cap, sndOut[n], sizeof sndOut[n]); snd_cap += BLOCK * 2; snd_capN -= BLOCK * 2; }
        if (sceAudioSRCOutputBlocking(PSP_AUDIO_VOLUME_MAX, sndOut[n]) < 0) sceKernelDelayThread(20000);
        n ^= 1;
    }
    return 0;
}
static void snd_init(void) {
    char k[20];
    file_load(&soundF, "data/sound.bin", 0, 0);
    for (int e = 0; e < 5; e++) for (int r = 0; r < 5; r++) for (int l = 0; l < 2; l++) {
        sprintf(k, "eng.%d.%d.%d", e, r, l);
        Smp s = engS[e][r][l] = smp_get(k);
        float q = 0;
        for (int i = 0; i < s.n; i += 4) { float v = s.d[i] / 32768.f; q += v * v; }
        engG[e][r][l] = (l ? 0.17f : 0.085f) / (sqrt(q / (s.n / 4)) + 0.001f); // the PC version evens these out with a compressor
    }
    for (int i = 0; i < 3; i++) { sprintf(k, "ground%d", i); groundS[i] = smp_get(k); }
    blastS[0] = smp_get("blast0"); blastS[1] = smp_get("blast1"); thudS = smp_get("thud"); launchS = smp_get("launch");
    Smp a = smp_get("squeal"), b = smp_get("scrub"), m = smp_get("music");
    for (int i = 0; i < 2; i++) { loop_set(L_SQ + i, &a, 1, 0, 0); loop_set(L_SC + i, &b, 1, 0, 0); }
    loops[L_SC + 1].pos = loops[L_SQ + 1].pos = 9000;
    loop_set(L_MUSIC, &m, 1, 0, 0);
    snd_alive = true;
    SceUID t = sceKernelCreateThread("sound", snd_thread, 0x12, 0x4000, PSP_THREAD_ATTR_USER, 0);
    if (t >= 0) sceKernelStartThread(t, 0, 0);
}
static void snd_beep(double f, double dur, int type, double vol, double delay) {
    if (!snd_alive || !(vol > 0.002)) return; // too far away to hear; the fade below cannot start from nothing
    int k = 0;
    for (int i = 0; i < COUNT(beeps); i++) { if (!beeps[i].on) { k = i; break; } if (beeps[i].age > beeps[k].age) k = i; }
    Beep *b = &beeps[k];
    b->on = false; b->type = type; b->delay = (int)(delay * SR); b->age = 0; b->ph = 0; b->st = f / SR; b->vol = vol * 0.6f * 32767; b->len = (int)(dur * SR); b->dk = pow(0.001f / vol, 1 / (dur * SR)); b->on = true;
}
static void snd_thud(double k) { if (k > 0.02) hit_play(&thudS, 1, k * 0.8, k * 0.8); }
static void snd_launch(double vol) { hit_play(&launchS, 1, vol * 0.7, vol * 0.7); }
static void snd_explosion(double vol, bool big) { hit_play(&blastS[big], (big ? 0.92 : 1.02) + rnd01() * 0.2, vol * 0.75, vol * 0.75); }
static void snd_move(void) { snd_beep(600, 0.06, TRIANGLE, 0.12, 0); }
static void snd_select(void) { snd_beep(880, 0.1, TRIANGLE, 0.15, 0); snd_beep(1320, 0.12, TRIANGLE, 0.1, 0.07); }
static void snd_fanfare(bool win) {
    static const int N[] = { 523, 659, 784, 1047, 784, 1047 };
    if (win) for (int i = 0; i < 6; i++) snd_beep(N[i], 0.18, TRIANGLE, 0.2, i * 0.13);
    else { snd_beep(523, 0.15, TRIANGLE, 0.18, 0); snd_beep(392, 0.3, TRIANGLE, 0.18, 0.16); }
}

// ── gearboxes, and what each engine should sound like now
typedef struct { int kind, gear; double rpm, cut, blip, load; bool set; } Drive;
static Drive drive[5];
static void quiet(int i) { loops[i].l = loops[i].r = 0; }
static void snd_silence(void) { for (int i = 0; i < L_MUSIC; i++) quiet(i); }
static void send_engine(int i, int kind, double rpm, double load, double vol, double pan) {
    const Engine *E = &ENGINES[kind];
    double x = clampd((rpm - E->idle) / (E->red - E->idle), 0, 1);
    int a = 0;
    while (a < 3 && x > RN[a + 1]) a++;
    double f = clampd((x - RN[a]) / (RN[a + 1] - RN[a]), 0, 1), L = sqrt(0.5 - 0.5 * pan), R = sqrt(0.5 + 0.5 * pan);
    static double was[5]; // the throttle opens and closes smoothly
    was[i] += (load - was[i]) * 0.35;
    for (int k = 0; k < 4; k++) {
        // the two nearest speeds, each with and without throttle; even and odd ones keep their own loop
        int r = (a & 1) == (k >> 1) ? a : a + 1, l = k & 1;
        double base = E->idle + (E->red - E->idle) * RN[r], v = vol * engG[kind][r][l] * sqrt(r == a ? 1 - f : f) * sqrt(l ? was[i] : 1 - was[i]);
        loop_set(L_ENG + i * 4 + k, &engS[kind][r][l], clampd(rpm / base, 0.4, 2.5), v * L, v * R);
    }
}
static void run_drive(Drive *d, int kind, double s, double gas, double slip, bool air, double dt) {
    const Engine *E = &ENGINES[kind];
    if (!d->set || d->kind != kind) { memset(d, 0, sizeof *d); d->set = true; d->kind = kind; d->rpm = E->idle; }
    if (!air && d->cut <= 0) {
        if (d->gear < E->nGear - 1 && s > E->gears[d->gear] * 0.94) { d->gear++; d->cut = 0.085; }
        else if (d->gear > 0 && s < E->gears[d->gear - 1] * 0.7) { d->gear--; d->blip = 0.13; }
    }
    d->cut -= dt; d->blip -= dt;
    double want = E->red * (s / E->gears[d->gear]);
    want += E->red * clampd(slip * 0.016, 0, 0.13) * gas;
    if (d->gear == 0) want = MAXV(want, E->idle + (E->red * 0.46 - E->idle) * gas);
    if (air) want = E->idle + (E->red - E->idle) * (0.3 + 0.7 * gas);
    if (want > E->red) want = E->red * (0.965 + rnd01() * 0.035);
    want = MAXV(want, E->idle);
    d->rpm += (want - d->rpm) * (1 - exp(-dt * E->up * (want < d->rpm ? 1.6 : 2)));
    d->load = d->cut > 0 ? 0.2 : d->blip > 0 ? 0.65 : gas;
}
static double introT = 9; static int introCar = -1;
static void snd_showroom(double dt) {
    int k = engine_kind(carTypes[ui.car].shape, carTypes[ui.car].cyl);
    const Engine *E = &ENGINES[k];
    Drive *P = &drive[0];
    if (introCar != ui.car) { introCar = ui.car; introT = -0.12; }
    introT += dt;
    snd_silence();
    if (introT > 0 && introT < 3.2) {
        bool gas = (introT > 0.35 && introT < 0.6) || (introT > 1 && introT < 1.5);
        if (!P->set || P->kind != k) { memset(P, 0, sizeof *P); P->set = true; P->kind = k; P->rpm = E->idle; }
        P->rpm += ((gas ? E->red * 0.85 : E->idle) - P->rpm) * (1 - exp(-dt * (gas ? 6 : 3.2)));
        send_engine(0, k, P->rpm, gas, 1.1 * clampd((3.2 - introT) / 1.1, 0, 1), 0);
    }
}
static void set_tyres(int k, double lv, double fast, double vol, double pan) {
    bool soft = look.wet || looseRoad;
    double push = lv * (0.45 + 0.55 * fast) * vol, sq = smoothd(0.12, 0.75, lv) * push * (soft ? 0.07 : 0.62), sc_ = push * (soft ? 0.7 : 0.42), l = sqrt(0.5 - 0.5 * pan), r = sqrt(0.5 + 0.5 * pan);
    Loop *a = &loops[L_SQ + k], *b = &loops[L_SC + k];
    a->rate = 0.74 + 0.24 * fast + 0.16 * lv; b->rate = 0.7 + 0.7 * fast;
    a->l = sq * l; a->r = sq * r; b->l = sc_ * l; b->r = sc_ * r;
}
static double pan_of(const Car *o) { double dx = o->col - cam.pos.x, dz = o->row - cam.pos.z; return clampd((dx * cam.right.x + dz * cam.right.z) / (hypot(dx, dz) + 4), -0.8, 0.8); }
static void snd_update(double dt) {
    bool racing = gameState == S_RACING, wait = racing && counting_down();
    introCar = -1;
    if (racing) {
        int k = engine_kind(car.shape, car.cyl);
        const Engine *E = &ENGINES[k];
        Drive *P = &drive[0];
        double gas = car.throttle;
        if (wait) {
            if (!P->set || P->kind != k) run_drive(P, k, 0, 0, 0, false, dt);
            P->gear = 0;
            P->rpm += ((gas ? E->red * (0.72 + 0.03 * sin(fmod(gtime * 20, PI * 2))) : E->idle) - P->rpm) * (1 - exp(-dt * (gas ? 7 : 4)));
            P->load = gas;
        } else run_drive(P, k, fabs(car.speed) / car.maxSpeed, gas * (car.handbrake && car.speed > 4 ? 0.35 : 1), car.slip, air_clearance(&car) > 0.4, dt);
        send_engine(0, k, P->rpm, P->load, car.wreck > 0 ? 0 : 1, 0);
    } else for (int i = 0; i < 4; i++) quiet(i);
    Car *ref = demo_focus();
    for (int i = 1; i < 5; i++) {
        if (i > nAi) { for (int k = 0; k < 4; k++) quiet(i * 4 + k); continue; }
        Car *a = &ai[i - 1];
        Drive *d = &drive[i];
        run_drive(d, engine_kind(a->shape, a->cyl), wait ? 0 : a->speed / a->maxSpeed, wait ? 0.12 : a->throttle, a->slip, air_clearance(a) > 0.4, dt);
        double near_ = hypot(a->col - ref->col, a->row - ref->row), f = clampd(near_ / 34, 0, 1), rv = near_ > 0.5 ? ((a->vx - ref->vx) * (a->col - ref->col) + (a->vy - ref->vy) * (a->row - ref->row)) / near_ : 0;
        send_engine(i, d->kind, d->rpm * (1 - clampd(rv * 1.5 / 343, -0.15, 0.15)), d->load, a->wreck > 0 ? 0 : (racing ? 0.6 : 0.5) * (1 - f) * sqrt(1 - f), pan_of(a));
    }
    if (!racing || race.finished || has_finished(&car) || wait) { quiet(L_TERR); set_tyres(0, 0, 0, 1, 0); set_tyres(1, 0, 0, 1, 0); return; }
    double rd = road_dist(car.col, car.row, car.pi), sf = fabs(car.speed) / car.maxSpeed;
    bool on = rd < halfW + 0.9, ground = car.airHeight <= 0;
    if (on && rd > halfW && ground && road_kerb(car.col, car.row, car.pi) > 0.5) loop_set(L_TERR, &groundS[0], 1, 0.5 * sf, 0.5 * sf);
    else if (!on && ground) { bool w = raw_height(car.col, car.row) < WATER_LEVEL; double v = (w ? 0.45 : 0.25) * sf; loop_set(L_TERR, &groundS[w ? 2 : 1], 1, v, v); }
    else quiet(L_TERR);
    set_tyres(0, on && air_clearance(&car) < 0.1 && !(car.wreck > 0) ? MAXV(car.skid, car.van ? 0.7 * car.van->skid : 0) : 0, clampd(fabs(car.speed) / 25, 0, 1), 1, 0);
    Car *b = 0;
    double bv = 0;
    for (int i = 0; i < nAi; i++) { double q = clampd(1 - hypot(ai[i].col - car.col, ai[i].row - car.row) / 30, 0, 1), v = (ai[i].wreck > 0 ? 0 : ai[i].skid) * q * sqrt(q); if (v > bv) { bv = v; b = &ai[i]; } }
    if (b) set_tyres(1, b->skid, clampd(b->speed / 25, 0, 1), bv / b->skid * 0.55, pan_of(b)); else set_tyres(1, 0, 0, 0, 0);
}
static void music_tick(void) {
    bool menus = gameState != S_LOADING && gameState != S_RACING && gameState != S_PAUSED;
    Loop *m = &loops[L_MUSIC];
    if (!menus && m->l) m->l = m->r = 0;
    else if (menus && !m->l) { m->pos = 0; m->l = m->r = 0.5; }
}
