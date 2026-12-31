// What the web game got later: slipstreams, the time trial with a ghost, and the best place on each track.
// The driving in ../src/sim.c calls these when EXTRAS is on

// ── slipstream: a tow in the hole another car punches in the air
static const struct { double near_, far_, wide, top, pull, build, fade; } DRAFT = { 4.5, 15, 1.5, 0.07, 0.3, 1.5, 0.8 }; // map units; extra top speed and acceleration; per second
static const struct { double top, pull, seek, pass; } RIVAL_TOW = { 0.13, 0.45, 19, 1.5 }; // rivals gain more, and hunt for it from this far back
static double find_tow(Car *o, Car **f, int n) { // how strongly o sits in somebody's wake, and whose
    o->towedBy = 0;
    if (o->speed < 9 || o->wreck > 0 || o->airborne) return 0;
    double c = cos(o->angle), s = sin(o->angle), best = 0;
    for (int i = 0; i < n; i++) {
        Car *t = f[i];
        if (t == o || t->wreck > 0 || t->speed < 9) continue;
        Car *tail = t->van ? t->van : t;
        double dx = tail->col - o->col, dy = tail->row - o->row, fw = dx * c + dy * s, l = fabs(-dx * s + dy * c);
        if (fw < 1.8 || fw > DRAFT.far_ || l > DRAFT.wide || cos(t->angle - o->angle) < 0.85) continue;
        // strongest right behind; swing out to pass and it is gone
        double k = (1 - smoothd(DRAFT.near_, DRAFT.far_, fw)) * (1 - smoothd(DRAFT.wide * 0.45, DRAFT.wide, l)) * smoothd(9, 17, o->speed);
        if (k > best && fabs(altitude(t) - altitude(o)) <= 3) { best = k; o->towedBy = t; }
    }
    return best;
}
static void update_drafts(double dt) {
    Car *f[5];
    int n = on_road(f);
    for (int i = 0; i < n; i++) {
        Car *o = f[i];
        double want = find_tow(o, f, n), d = o->draft;
        // builds up in the wake, and carries you a moment longer when you pull out
        o->draft = want > d ? MINV(want, d + DRAFT.build * dt) : MAXV(want, d - DRAFT.fade * dt);
        o->wake += (want - o->wake) * MINV(1, dt * 5);
        if (o->towedBy) o->lastTow = o->towedBy;
    }
}
static double tow_top(const Car *o) { return 1 + (o == &car ? DRAFT.top : RIVAL_TOW.top * DIFF[opt.diff].tow) * o->draft; }
static double tow_pull(const Car *o) { return 1 + (o == &car ? DRAFT.pull : RIVAL_TOW.pull * DIFF[opt.diff].tow) * o->draft; }
// Rivals: on a straight, tuck in behind the car ahead, charge up, then swing out. Gives the lane to aim for
static bool hunt_tow(Car *a, Car **f, int nf, double g, double dt, double *want) {
    a->passing = MAXV(0, a->passing - dt);
    if (a->speed < 12 || dazed(a)) return false;
    double c = cos(a->angle), s = sin(a->angle);
    for (int i = 0; i < nf; i++) { // door to door: leave room until one of us is clear
        Car *t = f[i];
        double dx = t->col - a->col, dy = t->row - a->row, l = -dx * s + dy * c;
        if (t != a && fabs(dx * c + dy * s) < 3 && fabs(l) > 0.9 && fabs(l) < 2.6) { *want = clampd(a->lane + (l > 0 ? -0.8 : 0.8), -3.2, 3.2); return true; }
    }
    Car *best = 0;
    double gap = RIVAL_TOW.seek;
    for (int i = 0; i < nf; i++) {
        Car *t = f[i];
        if (t == a || t->wreck > 0 || t->speed < a->speed * 0.75 || fabs(t->w) > halfW) continue;
        Car *tail = t->van ? t->van : t;
        double dx = tail->col - a->col, dy = tail->row - a->row, fw = dx * c + dy * s, l = -dx * s + dy * c;
        if (fw > 1.5 && fw < gap && fabs(l) < 5 && cos(t->angle - a->angle) >= 0.9) { best = t; gap = fw; }
    }
    if (!best) return false;
    for (int u = 0; u < 34; u += 3) if (lineSpeed[(a->pathIdx + (int)(u / pathStep + 0.5)) % pathCount] * g < a->maxSpeed * 0.92) return false;
    // close enough, or closing too fast to stay behind: out to the side with the most room
    if (!a->passing && gap < 3.8 + MAXV(0, a->speed - best->speed) * 0.45) { a->passing = RIVAL_TOW.pass; a->passSide = best->w > 0 ? -1 : 1; }
    *want = best->w - raceLine[a->pathIdx] + (a->passing ? a->passSide * 2.7 : 0);
    return true;
}

// ── saving, in the background: a memory stick can take longer than a picture lasts
static struct { char name[300]; void *d; int n; } saves[4];
static void full_path(char *o, const char *n) { if (!getcwd(o, 256)) *o = 0; int l = strlen(o); if (l && o[l - 1] != '/') o[l++] = '/'; strcpy(o + l, n); } // a thread of its own doesn't know our folder
static volatile int saveIn, saveOut; static SceUID saveSem = -1;
static int save_thread(SceSize a, void *b) {
    (void)a; (void)b;
    for (;;) {
        sceKernelWaitSema(saveSem, 1, 0);
        int k = saveOut & 3;
        SceUID f = sceIoOpen(saves[k].name, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
        if (f >= 0) { sceIoWrite(f, saves[k].d, saves[k].n); sceIoClose(f); }
        free(saves[k].d);
        saveOut++;
    }
    return 0;
}
static void save_wait(void) { for (int i = 0; i < 300 && saveOut != saveIn; i++) sceKernelDelayThread(10000); }
static void save_file(const char *name, const void *d, int n) {
    if (saveSem < 0) {
        saveSem = sceKernelCreateSema("save", 0, 0, 4, 0);
        SceUID t = sceKernelCreateThread("save", save_thread, 0x40, 0x4000, PSP_THREAD_ATTR_USER, 0);
        if (t >= 0) sceKernelStartThread(t, 0, 0);
    }
    if (saveIn - saveOut >= 4) save_wait();
    void *c = malloc(n);
    if (!c || saveIn - saveOut >= 4) { free(c); return; }
    memcpy(c, d, n);
    int k = saveIn & 3;
    full_path(saves[k].name, name); saves[k].d = c; saves[k].n = n;
    saveIn++;
    sceKernelSignalSema(saveSem, 1);
}

// ── time trial: alone against your own best lap
#define GHOST_EVERY 60 // ms between two moments
#define GHOST_MAX 5000
typedef struct { u32 t; short col, row, h, angle, s; signed char steer, pad; } Moment; // hundredths of a unit; thousandths of a radian; tenths along the lap
typedef struct { u32 magic; int len, time, car, n; Moment d[GHOST_MAX]; } Lap;
#define GHOST_MAGIC 0x31484753
static Lap laps[2]; static int bestLap = -1; // the lap to beat, or none; the other one is being driven
static struct { bool on, log, saving; int at; double gap; bool hasGap; } trialS;
static int ghostTimes[NLEVEL]; // ms, or 0
static Car ghostCar;
static void view_ghost(int model);
static void ghost_name(char *o, int L) { sprintf(o, "ghost%d.dat", L + 1); }
static bool ghost_read(int L, Lap *g, bool all) { // only the time, or the whole lap
    char n[24], p[300];
    ghost_name(n, L); full_path(p, n);
    save_wait();
    SceUID f = sceIoOpen(p, PSP_O_RDONLY, 0);
    if (f < 0) return false;
    enum { HEAD = offsetof(Lap, d) };
    bool ok = sceIoRead(f, g, HEAD) == HEAD && g->magic == GHOST_MAGIC && g->time > 0 && g->n > 1 && g->n <= GHOST_MAX && g->car >= 0 && g->car < nCarType && g->len == (int)(LEVEL_TABLE[L].len * 10);
    if (ok && all) {
        ok = sceIoRead(f, g->d, g->n * sizeof(Moment)) == (int)(g->n * sizeof(Moment)) && !g->d[0].t;
        for (int i = 1; ok && i < g->n; i++) ok = g->d[i].t >= g->d[i - 1].t;
    }
    sceIoClose(f);
    return ok;
}
static int ghostDue; // the track whose new ghost still has to be written, from 1
static void ghost_save(void) {
    if (!ghostDue || bestLap < 0) return;
    char n[24];
    Lap *l = &laps[bestLap];
    ghost_name(n, ghostDue - 1); ghostDue = 0;
    save_file(n, l, offsetof(Lap, d) + l->n * sizeof(Moment));
}
static void ghosts_load(void) { static Lap *g = &laps[0]; for (int i = 0; i < NLEVEL; i++) ghostTimes[i] = ghost_read(i, g, false) ? g->time : 0; bestLap = -1; }
static void reset_trial(void) {
    ghost_save();
    memset(&trialS, 0, sizeof trialS);
    bestLap = -1;
    if (!trial()) return;
    if (ghostTimes[level] && ghost_read(level, &laps[0], true)) bestLap = 0;
    view_ghost(bestLap < 0 ? -1 : laps[bestLap].car);
}
static Lap *run_lap(void) { return &laps[bestLap == 0 ? 1 : 0]; }
static void log_lap(double t, bool force) {
    Lap *l = run_lap();
    if (!trialS.log) return;
    if (t > 300000 || l->n >= GHOST_MAX) { trialS.log = false; return; } // parked somewhere: not a lap worth keeping
    if (!force && l->n && t - l->d[l->n - 1].t < GHOST_EVERY) return;
    double a = ang_diff(car.angle);
    Moment m = { (u32)MAXV(0, t), (short)(car.col * 100), (short)(car.row * 100), (short)(altitude(&car) * 100), (short)(a * 1000), (short)(car.s * 10), (signed char)(car.steer * 20), 0 };
    l->d[l->n++] = m;
}
static const char *lap_str(double ms) {
    static char b[4][24]; static int k;
    char *o = b[k = (k + 1) & 3];
    int d = (int)(ms / 10 + 0.5);
    sprintf(o, "%d:%02d.%02d", d / 6000, d / 100 % 60, d % 100);
    return o;
}
static void trial_line(double time) { // the car crosses the line: a lap ends (time given) and the next one starts
    if (time > 0) {
        char b[96];
        log_lap(time, true);
        bool had = bestLap >= 0, best = !had || time < laps[bestLap].time;
        double by = had ? (time - laps[bestLap].time) / 1000 : 0;
        if (best && trialS.log) {
            Lap *l = run_lap();
            l->magic = GHOST_MAGIC; l->time = (int)(time + 0.5); l->car = ui.car; l->len = (int)(LEVEL_TABLE[level].len * 10);
            bestLap = l - laps;
            ghostTimes[level] = l->time;
            ghostDue = level + 1;
            view_ghost(ui.car);
            snd_fanfare(true);
        } else { snd_beep(660, 0.1, TRIANGLE, 0.18, 0); snd_beep(990, 0.16, TRIANGLE, 0.18, 0.1); }
        if (!had) sprintf(b, "%s, the ghost will drive this lap", lap_str(time));
        else if (best) sprintf(b, "%s, new best by %.2f s", lap_str(time), -by);
        else sprintf(b, "%s, %.2f s behind your best", lap_str(time), by);
        toast(b, 3200);
    }
    run_lap()->n = 0;
    trialS.log = true; trialS.on = bestLap >= 0; trialS.at = 0; trialS.hasGap = false;
    log_lap(0, true);
}
// Distance from the line, forgiving a moment just before it
static double lap_dist(double s, double t, double whole) { return t < whole * 0.2 && s > trackLen * 0.8 ? s - trackLen : t > whole * 0.8 && s < trackLen * 0.2 ? s + trackLen : s; }
static double ghost_at(const Lap *g, int i) { return lap_dist(g->d[i].s / 10.f, g->d[i].t, g->time); }
static void update_trial(void) { // once a picture
    if (!trial() || gameState != S_RACING || !race.started) return;
    double t = now_ms() - race.lapStart;
    log_lap(t, false);
    if (!trialS.on) return;
    // how far ahead or behind: when was the ghost where you are now?
    const Lap *g = &laps[bestLap];
    double mine = lap_dist(car.s, playerPathIdx < pathCount / 2 && !race.passed ? 0 : g->time / 2, g->time);
    int k = trialS.at;
    while (k < g->n - 2 && ghost_at(g, k + 1) < mine) k++;
    while (k > 0 && ghost_at(g, k) > mine) k--;
    trialS.at = k;
    double a = ghost_at(g, k), b = ghost_at(g, k + 1), u = b > a ? clampd((mine - a) / (b - a), 0, 1) : 0;
    trialS.gap = (t - lerpd(g->d[k].t, g->d[k + 1].t, u)) / 1000; trialS.hasGap = true;
}
static bool place_ghost(void) { // puts ghostCar where it was at this moment of its lap
    static int i;
    if (!trial() || (gameState != S_RACING && gameState != S_PAUSED) || !trialS.on || !race.started) return false;
    const Lap *g = &laps[bestLap];
    double t = (gameState == S_PAUSED ? race.pausedAt : now_ms()) - race.lapStart;
    if (t < 0 || t > g->time) return false;
    if (i > g->n - 2 || g->d[i].t > t) i = 0;
    while (i < g->n - 2 && g->d[i + 1].t < t) i++;
    const Moment *p = &g->d[i], *q = p + 1;
    double span = MAXV(1, (double)(q->t - p->t)), u = clampd((t - p->t) / span, 0, 1), h = lerpd(p->h, q->h, u) / 100;
    Car *o = &ghostCar;
    o->col = lerpd(p->col, q->col, u) / 100; o->row = lerpd(p->row, q->row, u) / 100;
    o->angle = p->angle / 1000.f + ang_diff((q->angle - p->angle) / 1000.f) * u;
    o->steer = lerpd(p->steer, q->steer, u) / 20;
    o->speed = hypot(q->col - p->col, q->row - p->row) / 100 / span * 1000 / PACE;
    locate(o);
    o->airborne = h - ground_at(o) > 0.25; o->jumpBaseH = h; o->airHeight = 0;
    o->vertVel = (q->h - p->h) / 100.f / span * 1000 / PACE;
    return true;
}

// ── best finishing place on each track
#define CUP 6 // races in a championship: the first six tracks, or the new ones
static int places[NLEVEL];
static void save_place(int p) { if (!places[level] || p < places[level]) { places[level] = p; prefs_save(); } }

// Not waiting for the others at the end: who is still driving gets the time they were heading for
static bool can_skip(void) { // not right away: the button may still be down from the race
    if (gameState != S_RACING || race.finished || !(race.firstFinish > 0)) return false;
    for (int i = 0; i < race.nResult; i++) if (race.results[i].player) return now_ms() - race.startAbs - race.results[i].time > 1200;
    return false;
}
static void skip_wait(void) {
    if (!can_skip()) return;
    double now = now_ms() - race.startAbs, end = race.firstFinish + finish_window() - race.startAbs;
    for (int i = 0; i < nAi; i++) {
        Car *a = &ai[i];
        if (has_finished(a)) continue;
        double at = (double)a->pathIdx / pathCount, done = progress_of(a->pathIdx, a->lap);
        if (at < 0.1 && a->reachedFar) done += 1; else if (at > 0.9 && !a->reachedFar) done -= 1; // right at the line, where laps and places don't change at the same moment
        double t = done > 0.5 ? MAXV(now, now * race.totalLaps / done) : INFINITY;
        add_result(a, t < end ? t : INFINITY); // too late anyway
    }
    finalize_race();
}
