// Super Skidders for the PSP. The driving is the PC game's own (../src/sim.c); this folder holds
// the picture, the sound and the menus, made anew for a 333 MHz machine with 2 MB of video memory
#include "base.h"
#define nice nice_ // a system function has this name
#include "gfx.c"
#include "track.c"
#define EXTRAS 1
#include "gen_sim.c"
#include "tables.h"
#include "extras.c"
#include "pit.c"
#include "view.c"
#include "audio.c"
#include "ui.c"
PSP_MODULE_INFO("SuperSkidders", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU);
PSP_MAIN_THREAD_STACK_SIZE_KB(256);
PSP_HEAP_SIZE_KB(-1024);

static bool testing, tight; // tight: a PSP-1000, with 32 MB
static u32 usSim, usDraw, usWait;
static void die(const char *fmt, ...) {
    char b[600];
    va_list a;
    va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    logf_("FATAL %s", b);
    if (log_file) fclose(log_file);
    if (testing) sceKernelExitGame();
    pspDebugScreenInit();
    pspDebugScreenPrintf("\n\n  Super Skidders has to stop.\n\n  %s\n\n  Press HOME to leave.", b);
    for (;;) sceDisplayWaitVblankStart();
}
static void rumble(double a, double b, double c) { (void)a; (void)b; (void)c; }

// ── settings
static bool testSave;
static bool prefsDue; // nothing is written while you drive: a memory stick may hold up the game
static bool driving(void) { return gameState == S_RACING && !race.finished; }
static void prefs_save(void) {
    if (driving()) { prefsDue = true; return; }
    prefsDue = false;
    if (testing && !testSave) return;
    char b[1400], *q = b;
    q += sprintf(q, "sound %d\nweapons %d\ncaravans %d\npits %d\nrivals %d\ncamera %d\ncar %d\n", sound_on, opt.weapons, opt.caravans, opt.pits, opt.diff, camMode, ui.car);
    for (int i = 0; i < NLEVEL; i++) {
        if (isfinite(opt.records[i])) q += sprintf(q, "record%d %d\n", i + 1, (int)opt.records[i]);
        if (places[i]) q += sprintf(q, "place%d %d\n", i + 1, places[i]);
    }
    save_file("settings.txt", b, q - b);
}
static void prefs_load(void) {
    char k[40];
    int n;
    opt.diff = 2; opt.pits = true;
    for (int i = 0; i < NLEVEL; i++) opt.records[i] = INFINITY;
    FILE *q = testing && !testSave ? 0 : fopen("settings.txt", "r");
    if (!q) return;
    while (fscanf(q, "%39s %d", k, &n) == 2) {
        if (!strcmp(k, "sound")) sound_on = n != 0;
        else if (!strcmp(k, "weapons")) opt.weapons = n != 0;
        else if (!strcmp(k, "caravans")) opt.caravans = n != 0;
        else if (!strcmp(k, "pits")) opt.pits = n != 0;
        else if (!strcmp(k, "difficulty")) opt.diff = (int)clampd(n, 0, 2) + 1; // from before there was a Very easy
        else if (!strcmp(k, "rivals")) opt.diff = (int)clampd(n, 0, COUNT(DIFF) - 1);
        else if (!strncmp(k, "place", 5) && atoi(k + 5) >= 1 && atoi(k + 5) <= NLEVEL) places[atoi(k + 5) - 1] = (int)clampd(n, 0, 4);
        else if (!strcmp(k, "camera")) camMode = (int)clampd(n, 0, 2);
        else if (!strcmp(k, "car")) ui.car = (int)clampd(n, 0, nCarType - 1);
        else if (!strncmp(k, "record", 6) && atoi(k + 6) >= 1 && atoi(k + 6) <= NLEVEL && n > 0) opt.records[atoi(k + 6) - 1] = n;
    }
    fclose(q);
}
static void save_due(void) { if (prefsDue) prefs_save(); ghost_save(); } // what had to wait
static void toggle_sound(void) { sound_on = !sound_on; prefs_save(); }

// ── showing pictures: the chip draws one while the next step of the game is worked out
static bool pending; static u32 lastVb;
static double frame_show(void) { // finishes the picture and says how long the one before was visible
    if (pending) {
        u32 t = real_us();
        sceGuSync(0, 0);
        usWait = real_us() - t;
        pending = false;
        if ((!testing || clock_fake < 0) && sceDisplayGetVcount() == lastVb) sceDisplayWaitVblankStart();
        sceGuSwapBuffers();
        drawn ^= 1;
    }
    u32 v = sceDisplayGetVcount(), n = v - lastVb;
    lastVb = v;
    return clampd(n, 1, 6) / 59.94f;
}
static void load_tick(u32 bytes) {
    static u32 last;
    if (gameState == S_LOADING) loading.f = MINV(0.6, loading.f + bytes / 38e6f);
    if (!uiPic.px || gameState != S_LOADING || real_us() - last < 120000) return;
    last = real_us();
    frame_show();
    frame_begin(0xff000000);
    ui_begin(); draw_loading(); ui_flush();
    sceGuFinish(); pending = true;
    frame_show();
}

// ── loading
static struct { int step, level; bool demo; } load;
static int demoLevel;
static void queue_load(int lv, bool demo) { load.level = lv; load.demo = demo; load.step = 0; gameState = S_LOADING; loading.label = "Laying the tarmac"; loading.f = 0.05; snd_silence(); }
static void start_level(int L, int mode) { raceMode = mode; ui.track = L; queue_load(L, false); }
static void enter_title(void) { raceMode = M_QUICK; queue_load(demoLevel++ % NLEVEL, true); }
static void load_now(void) {
    if (load.step++ == 0) return; // the loading picture comes first
    u32 t = real_us();
    if (level != load.level || !trackF.d) {
        char p[40];
        models_free(); track_free();
        sprintf(p, "data/track%d.bin", load.level + 1);
        loading.f = 0.15; load_tick(0);
        file_load(&trackF, p, "ground.hi", &groundFine);
        track_data(load.level);
        loading.label = "Planting trees"; loading.f = 0.6; load_tick(0);
        scenery_load();
    }
    loading.label = "Rolling out the grid"; loading.f = 0.8; load_tick(0);
    if (!load.demo) { nView = 0; clock_base = real_us(); toastS.until = 0; fade = 1; }
    if (load.demo) show_demo(); else { init_car(); init_ai(false); view_race_cars(); crew_dress(); reset_race(); view_cut(); }
    loading.f = 1;
    gameState = load.demo ? S_TITLE : S_RACING;
    if (!load.demo) countdown.start = now_ms();
    logf_("track %d ready in %u ms, %s ground, %d KB free in a heap of %d KB, %d KB video memory in use", level + 1, (unsigned)(real_us() - t) / 1000, groundFine ? "fine" : "plain", (int)(mallinfo().fordblks) >> 10, (int)mallinfo().arena >> 10, (int)vram_at >> 10);
    lastVb = sceDisplayGetVcount();
}

// ── buttons
static void cycle_camera(void) { char b[40]; if (gameState != S_RACING) return; camMode = (camMode + 1) % 3; prefs_save(); view_cut(); sprintf(b, "Camera: %s", CAMS[camMode]); toast(b, 1500); }
static int diffStep = 1; static bool diffPick; // changed with left and right
static void menu_pick(void) {
    snd_select();
    switch (ui.idx) {
    case 0: raceMode = M_QUICK; gameState = S_CARSEL; break;
    case 1: if (diffPick) { ui.cup ^= 1; break; } raceMode = M_CHAMP; gameState = S_CARSEL; break;
    case 2: raceMode = M_TRIAL; gameState = S_CARSEL; break;
    case 3: raceMode = M_RANDOM; gameState = S_CARSEL; break;
    case 4: opt.diff = (opt.diff + diffStep + COUNT(DIFF)) % COUNT(DIFF); prefs_save(); break;
    case 5: opt.weapons = !opt.weapons; prefs_save(); break;
    case 6: opt.caravans = !opt.caravans; prefs_save(); for (int i = 0; i < nAi; i++) hitch_up(&ai[i], &vans[i + 1]); view_race_cars(); break;
    case 7: opt.pits = !opt.pits; prefs_save(); if (opt.pits) reset_crew(); crew_dress(); break;
    case 8: gameState = S_HOWTO; break;
    case 9: toggle_sound(); break;
    }
    if (gameState == S_CARSEL) snd_silence();
}
static void ui_key(int k) {
    bool ok = k == K_ENTER, up = k == K_UP, down = k == K_DOWN, left = k == K_LEFT, right = k == K_RIGHT, esc = k == K_ESC;
    switch (gameState) {
    case S_TITLE: if (ok) { snd_select(); ui.idx = 0; gameState = S_MENU; } break;
    case S_MENU: {
        const char *t[12], *v[12];
        int n = menu_items(t, v);
        if (up || down) { ui.idx = (ui.idx + (up ? n - 1 : 1)) % n; snd_move(); } else if (ok || ((left || right) && v[ui.idx])) { diffStep = left ? -1 : 1; diffPick = !ok; menu_pick(); } else if (esc) { snd_move(); gameState = S_TITLE; }
        break;
    }
    case S_CARSEL:
        if (left || right) { ui.car = (ui.car + (left ? nCarType - 1 : 1)) % nCarType; snd_move(); }
        else if (ok) { snd_select(); prefs_save(); if (raceMode == M_CHAMP) { memset(&champ, 0, sizeof champ); start_level(ui.cup * CUP, M_CHAMP); } else if (raceMode == M_RANDOM) start_level((int)(rnd01() * NLEVEL), M_QUICK); else gameState = S_TRACKSEL; }
        else if (esc) { snd_move(); gameState = S_MENU; }
        break;
    case S_TRACKSEL:
        if (left || right) { ui.track = (ui.track + (left ? NLEVEL - 1 : 1)) % NLEVEL; snd_move(); }
        else if (up || down) { ui.track = (ui.track + (up ? NLEVEL - 4 : 4)) % NLEVEL; snd_move(); }
        else if (ok) { snd_select(); start_level(ui.track, trial() ? M_TRIAL : M_QUICK); }
        else if (esc) { snd_move(); gameState = S_CARSEL; }
        break;
    case S_HOWTO: if (ok || esc) { snd_move(); gameState = S_MENU; } break;
    case S_STANDINGS: if (ok) { snd_select(); if (++champ.raceIdx >= CUP) { champ.raceIdx = CUP - 1; show_demo(); gameState = S_CHAMPION; } else start_level(ui.cup * CUP + champ.raceIdx, M_CHAMP); } break;
    case S_CHAMPION: if (ok || esc) enter_title(); break;
    case S_PAUSED:
        if (esc || k == K_PAUSE) { resume_pause(); snd_move(); }
        if (up || down) { ui.pause = (ui.pause + (up ? 2 : 1)) % 3; snd_move(); }
        if (ok) { snd_select(); if (ui.pause == 0) resume_pause(); else if (ui.pause == 1) start_level(level, raceMode); else enter_title(); }
        break;
    case S_RACING:
        if (race.finished) {
            if (now_ms() - race.finishedAt < 1200) return; // nobody means the button they were still holding
            if (ok) { snd_select(); if (raceMode == M_CHAMP) gameState = S_STANDINGS; else { show_demo(); gameState = S_TRACKSEL; } }
            else if (k == K_NEXT && raceMode != M_CHAMP) { snd_select(); start_level(level, raceMode); }
            return;
        }
        if (k == K_PAUSE) { enter_pause(); snd_move(); }
        break;
    }
}
static void pad_use(SceCtrlData p) {
    static u32 was; static int held; static bool first = true;
    u32 b = p.Buttons;
    double x = (p.Lx - 127.5f) / 127.5f, y = (p.Ly - 127.5f) / 127.5f, m = MAXV(0, fabs(x) - 0.22) / 0.74;
    bool inRace = gameState == S_RACING && !race.finished;
    in.pad = true;
    in.psteer = signd(x) * MINV(1, m * sqrt(m));
    in.left = b & PSP_CTRL_LEFT; in.right = b & PSP_CTRL_RIGHT;
    if (in.left || in.right) in.psteer = 0;
    in.up = b & PSP_CTRL_RTRIGGER; in.down = b & PSP_CTRL_LTRIGGER; in.space = b & PSP_CTRL_CROSS;
    if (!inRace) {
        if (y < -0.65) b |= PSP_CTRL_UP;
        if (y > 0.65) b |= PSP_CTRL_DOWN;
        if (x < -0.65) b |= PSP_CTRL_LEFT;
        if (x > 0.65) b |= PSP_CTRL_RIGHT;
    }
    if (first) { was = b; first = false; }
    u32 e = b & ~was, arrows = PSP_CTRL_UP | PSP_CTRL_DOWN | PSP_CTRL_LEFT | PSP_CTRL_RIGHT;
    was = b;
    if (b & arrows) { if (++held > 22 && held % 7 == 0) e |= b & arrows; } else held = 0; // arrows repeat when held
    if (inRace) {
        if (e & PSP_CTRL_TRIANGLE) cycle_camera();
        if (e & PSP_CTRL_CIRCLE) fire_weapon(&car, car.weapon);
        if (e & PSP_CTRL_SQUARE) cycle_weapon(1, -1);
        if (e & PSP_CTRL_CROSS) skip_wait();
        if (e & PSP_CTRL_START) ui_key(K_PAUSE);
        return;
    }
    if (e & PSP_CTRL_UP) ui_key(K_UP);
    if (e & PSP_CTRL_DOWN) ui_key(K_DOWN);
    if (e & PSP_CTRL_LEFT) ui_key(K_LEFT);
    if (e & PSP_CTRL_RIGHT) ui_key(K_RIGHT);
    if (e & PSP_CTRL_CROSS) ui_key(K_ENTER);
    else if (e & PSP_CTRL_START) ui_key(gameState == S_PAUSED ? K_PAUSE : K_ENTER);
    if (e & PSP_CTRL_CIRCLE) ui_key(K_ESC);
    if (e & PSP_CTRL_TRIANGLE) ui_key(K_NEXT);
}

static void pad_read(void) { SceCtrlData p; sceCtrlPeekBufferPositive(&p, 1); pad_use(p); }

// ── one picture
static bool wake; // the PSP slept: the clock jumped
static void draw_frame(double dt) {
    u32 t = real_us();
    bool show = gameState == S_CARSEL;
    if (show) model_get(ui.car, false); // may have to wait for the chip, which can't be done halfway through a picture
    frame_begin(show || gameState == S_LOADING ? 0xff0a0807 : bgr(light.ground));
    if (show) draw_showroom(dt);
    else if (gameState != S_LOADING) draw_world(gameState == S_PAUSED ? 0 : dt);
    ui_begin();
    draw_hud(dt);
    draw_menus();
    ui_flush();
    stat.list = sceGuFinish();
    pending = true;
    usDraw = real_us() - t;
}
static u32 late; // pictures that missed their turn
static void step_game(double dt) {
    u32 t = real_us();
    music_tick();
    if (gameState == S_LOADING) load_now();
    else if (gameState == S_CARSEL) snd_showroom(dt);
    else if (gameState != S_PAUSED) { simulate(dt); update_trial(); snd_update(dt); }
    usSim = real_us() - t;
}
// With a file measure.txt next to the game, every race leaves in speed-track1-camera0.txt (and so on) where on the lap pictures came late, and what took the time
static bool measure;
typedef struct { u32 n, late, sim, drw, wt, most; float det; } Spd;
static Spd spd[5][64]; // laps 1 and 2 as usual; then with one thing left out at a time: nothing, crew, sharp ground, scenery close by
static int spd_lap(void) { return race.lap < 2 ? 0 : MINV(race.lap - 1, 4); }
static void speed_note(double dt) {
    Spd *q = &spd[spd_lap()][(int)(car.s / 20) & 63];
    q->n++; q->late += dt > 0.02f; q->sim += usSim; q->drw += usDraw; q->wt += usWait; q->most = MAXV(q->most, usSim + usDraw + usWait); q->det += detail;
}
static void speed_save(void) {
    static const char *WHAT[] = { "laps 1 and 2, as usual", "lap 3, detail fixed", "lap 4, no crew", "lap 5, plain ground", "lap 6, simple scenery" };
    static char b[18000];
    int n = sprintf(b, "track %d camera %d weapons %d caravans %d pits %d, %s ground\nmetres: pictures, late; average us of game, drawing, chip; most of a picture; detail\n", level + 1, camMode, opt.weapons, opt.caravans, opt.pits, groundFine ? "fine" : "plain");
    for (int j = 0; j < 5; j++) {
        n += sprintf(b + n, "%s\n", WHAT[j]);
        for (int k = 0; k < 64; k++) { const Spd *q = &spd[j][k]; if (q->n) n += sprintf(b + n, "%4d: %u, %u; %u %u %u; %u; %.2f\n", k * 20, (unsigned)q->n, (unsigned)q->late, (unsigned)(q->sim / q->n), (unsigned)(q->drw / q->n), (unsigned)(q->wt / q->n), (unsigned)q->most, q->det / q->n); }
    }
    memset(spd, 0, sizeof spd);
    char f[40];
    sprintf(f, "speed-track%d-camera%d.txt", level + 1, camMode);
    save_file(f, b, n);
}
// Remembers per piece of the lap how simple things had to be, and is ready for it the next time round
static float spotDet[64]; static int tightOn = -1;
static void mind_detail(u32 busy) {
    int k = (int)(car.s / 20) & 63, last = (int)(trackLen / 20);
    if (tightOn != level * 3 + camMode) { tightOn = level * 3 + camMode; for (int i = 0; i < 64; i++) spotDet[i] = 1; }
    detail = clampd(detail - (busy > 14800 ? 0.03f + (busy - 14800) / 16000.f : busy < 12500 ? -0.003f : 0), 0.3, 1);
    if (gameState != S_RACING) return;
    if (busy > 14800) spotDet[k] = MINV(spotDet[k], detail); else if (busy < 12500) spotDet[k] = MINV(1, spotDet[k] + 0.002f);
    for (int i = 1; i <= 2; i++) detail = MINV(detail, MAXV(detail - 0.02f, spotDet[(k + i) % MINV(64, last + 1)]));
}
static void play(int frames) { // the game itself: forever, or a number of pictures for tests
    lastVb = sceDisplayGetVcount();
    double dt = 1 / 60.f;
    static bool was;
    FILE *mf = fopen("measure.txt", "r");
    if (mf) { measure = true; fclose(mf); }
    for (int i = 0; !frames || i < frames; i++) {
        pad_read();
        draw_frame(dt);
        step_game(dt);
        dt = frame_show();
        if (!driving()) save_due();
        if (measure) { bool d = driving(); if (d && !counting_down()) speed_note(dt); if (was && !d) speed_save(); was = d; }
        if (dt > 0.02f) late++;
        // near the limit of 1/60 s? Then nearby things turn into their simple versions sooner, until it fits again: far over means a big step at once
        u32 busy = usSim + usDraw + usWait;
        if (gameState == S_RACING || gameState == S_TITLE) mind_detail(busy);
        trying = measure && driving() ? MAXV(0, spd_lap() - 1) : 0;
        if (measure && driving() && spd_lap()) detail = 0.7f;
        if (wake) { wake = false; scePowerSetClockFrequency(333, 333, 166); if (gameState == S_RACING && !race.finished) enter_pause(); }
    }
}
#include "test.c"

static int on_exit_(int a, int b, void *c) { (void)a; (void)b; (void)c; if (driving()) gameState = S_PAUSED; save_due(); save_wait(); sceKernelExitGame(); return 0; }
static int on_power(int a, int info, void *c) { (void)a; (void)c; if (info & PSP_POWER_CB_RESUME_COMPLETE) wake = true; return 0; }
static int callbacks(SceSize a, void *b) {
    (void)a; (void)b;
    sceKernelRegisterExitCallback(sceKernelCreateCallback("exit", on_exit_, 0));
    scePowerRegisterCallback(-1, sceKernelCreateCallback("power", on_power, 0));
    sceKernelSleepThreadCB();
    return 0;
}
int main(int argc, char **argv) {
    pspFpuSetEnable(0); // dividing by zero gives infinity, as on a PC, instead of a crash
    scePowerSetClockFrequency(333, 333, 166);
    if (argc > 0 && argv[0]) { char p[256]; strncpy(p, argv[0], 255); p[255] = 0; char *s = strrchr(p, '/'); if (s) { *s = 0; chdir(p); } }
    SceUID th = sceKernelCreateThread("callbacks", callbacks, 0x11, 0xFA0, PSP_THREAD_ATTR_USER, 0);
    if (th >= 0) sceKernelStartThread(th, 0, 0);
    FILE *tf = fopen("test.txt", "r");
    if (tf) { testing = true; log_file = fopen("log.txt", "w"); }
    clock_base = real_us();
    sceRtcGetCurrentTick((u64 *)&(u64){ 0 });
    rnd_state = (real_us() * 2654435761u) | 1;
    sceCtrlSetSamplingCycle(0); sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    nCarType = NCAR; memcpy(carTypes, CAR_TABLE, sizeof CAR_TABLE);
    nDriver = NDRIVER; memcpy(drivers, DRIVER_TABLE, sizeof DRIVER_TABLE);
    prefs_load(); ghosts_load();
    gfx_init(); fx_picture();
    static File uiF;
    file_load(&uiF, "data/ui.bin", 0, 0);
    u8 *at = memalign(64, 1024 + 512 * 512);
    memcpy(at, ramp, 1024); memcpy(at + 1024, file_get(&uiF, "atlas", 0), 512 * 512);
    uiPic = pic8(512, 512, at, true);
    if (uiPic.px != at + 1024) free(at);
    file_free(&uiF);
    vram_keep = vram_at;
    file_load(&weaponF, "data/weapons.bin", 0, 0); weaponM = mesh_get(&weaponF, "m"); weaponR = file_get(&weaponF, "range", 0);
    crew_load();
    snd_init();
    sceKernelDcacheWritebackAll();
    if (tf) { run_test(tf); sceKernelExitGame(); return 0; }
    enter_title();
    play(0);
}
