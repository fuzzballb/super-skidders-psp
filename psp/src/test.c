// With a test.txt beside the game it runs these commands, one per line, and writes log.txt:
//   level N [demo] | step SECONDS | skip SECONDS | shot FILE | set NAME VALUE | key K | state S | info | bench SECONDS | sound FILE SECONDS
static void one(double dt) { clock_fake += dt * 1000; step_game(dt); frame_show(); draw_frame(dt); frame_show(); }
static void shot(const char *name) {
    void *p; int w, f;
    sceDisplayGetFrameBuf(&p, &w, &f, PSP_DISPLAY_SETBUF_NEXTFRAME);
    FILE *q = fopen(name, "wb");
    u8 *s = (u8 *)((u32)p | 0x44000000);
    for (int y = 0; q && y < SH; y++) fwrite(s + y * w * 2, 2, SW, q);
    if (q) fclose(q);
}
static void run_test(FILE *f) {
    char l[200], a[100], b[100];
    const double dt = 1 / 60.f;
    clock_fake = 1000;
    while (fgets(l, sizeof l, f)) {
        float v = 0;
        a[0] = b[0] = 0;
        int n = sscanf(l, "%99s %99s", a, b);
        if (n < 1) continue;
        char *e = strstr(l, b);
        v = n > 1 ? atoi(b) : 0;
        if (n > 1 && strchr(b, '.')) { char *d = strchr(b, '.'); float k = 0.1f; for (d++; *d >= '0' && *d <= '9'; d++, k *= 0.1f) v += (*d - '0') * k; }
        if (!strcmp(a, "level")) {
            bool demo = strstr(l, "demo");
            rnd_state = 12345;
            if (demo) queue_load((int)v - 1, true); else start_level((int)v - 1, strstr(l, "champ") ? M_CHAMP : M_QUICK);
            while (gameState == S_LOADING) one(dt);
            rnd_state = 12345; gtime = 0; cs.tvKind = 0; clock_fake = 1000;
            if (!demo) reset_race();
            view_cut();
        } else if (!strcmp(a, "step")) for (int i = 0; i < v * 60; i++) one(dt);
        else if (!strcmp(a, "skip")) for (int i = 0; i < v * 60 && gameState == S_RACING; i++) { clock_fake += dt * 1000; simulate(dt); fx_update(dt); }
        else if (!strcmp(a, "shot")) { draw_frame(0); frame_show(); shot(b); }
        else if (!strcmp(a, "state")) gameState = (int)v;
        else if (!strcmp(a, "key")) ui_key((int)v);
        else if (!strcmp(a, "set")) {
            char k[40]; int q = 0;
            sscanf(l, "%*s %39s %d", k, &q);
            if (!strcmp(k, "cam")) { camMode = q; view_cut(); } else if (!strcmp(k, "weapons")) opt.weapons = q; else if (!strcmp(k, "caravans")) opt.caravans = q; else if (!strcmp(k, "car")) ui.car = q; else if (!strcmp(k, "track")) ui.track = q;
            else if (!strcmp(k, "auto")) autopilot = q; else if (!strcmp(k, "detail")) detail = q / 100.f; else if (!strcmp(k, "gas")) in.up = q; else if (!strcmp(k, "idx")) ui.idx = q; else if (!strcmp(k, "mode")) raceMode = q; else if (!strcmp(k, "fire")) fire_weapon(&car, q); else if (!strcmp(k, "wreck")) hit_car(q ? &ai[q - 1] : &car, 200, &car);
        } else if (!strcmp(a, "bench")) {
            u32 sim = 0, drw = 0, wt = 0, ms = 0, md = 0, mw = 0, tr = 0, mt = 0, dc = 0, li = 0, mt_ = 0, pt[6] = { 0 }; int c = 0; clip_us = 0; memset(part_us, 0, sizeof part_us);
            for (int i = 0; i < v * 60; i++) { one(dt); c++; sim += usSim; drw += usDraw; wt += usWait; ms = MAXV(ms, usSim); md = MAXV(md, usDraw); mw = MAXV(mw, usWait); tr += stat.tris; mt = MAXV(mt, stat.tris); dc = MAXV(dc, stat.draws); li = MAXV(li, stat.list); mt_ = MAXV(mt_, usDraw + usWait); for (int k = 0; k < 6; k++) pt[k] += stat.part[k] - (k ? stat.part[k - 1] : 0); }
            logf_("  triangles: cars %u, props %u, ground %u, land and train %u, shadows and sky %u, trees %u", (unsigned)pt[0] / c, (unsigned)pt[1] / c, (unsigned)pt[2] / c, (unsigned)pt[3] / c, (unsigned)pt[4] / c, (unsigned)pt[5] / c);
            logf_("  us: cars %u, props %u, ground %u, land %u, sky %u, trees %u; cutting %u", (unsigned)part_us[0] / c, (unsigned)part_us[1] / c, (unsigned)part_us[2] / c, (unsigned)part_us[3] / c, (unsigned)part_us[4] / c, (unsigned)part_us[5] / c, (unsigned)clip_us / c);
            logf_("bench track %d cam %d: game %u us (worst %u), list %u us (worst %u), chip after that %u us (worst %u), list+chip worst %u, triangles %u (worst %u), draws up to %u, list up to %u KB, sound %u us per block", level + 1, camMode, (unsigned)sim / c, (unsigned)ms, (unsigned)drw / c, (unsigned)md, (unsigned)wt / c, (unsigned)mw, (unsigned)mt_, (unsigned)tr / c, (unsigned)mt, (unsigned)dc, (unsigned)li >> 10, (unsigned)snd_us);
        } else if (!strcmp(a, "math")) { // the fast functions against the exact ones
            static const float X[] = { 0, 1e-6f, 0.01f, 0.1f, 0.5f, 1, 2, 7 };
            for (int i = 0; i < 8; i++) { float x = X[i]; logf_("x %g: pow6 %g %g, pow2.2 %g %g, exp- %g %g, sin %g %g, cos %g %g, sin- %g %g", x, pow(x, 6), powf(x, 6), pow(x, 2.2), powf(x, 2.2), exp(-x), expf(-x), sin(x), sinf(x), cos(x), cosf(x), sin(-x * 9), sinf(-x * 9)); }
        } else if (!strcmp(a, "pad")) { // pad BUTTONS(hex) X(0-255) SECONDS: through the real button code
            char x[20], t[20]; float s = 0;
            sscanf(l, "%*s %*s %19s %19s", x, t); s = atoi(t) / 100.f; // hundredths
            SceCtrlData p; memset(&p, 0, sizeof p); p.Buttons = strtoul(b, 0, 16); p.Lx = atoi(x); p.Ly = 128;
            for (int i = 0; i < s * 60; i++) { pad_use(p); one(dt); }
            p.Buttons = 0; p.Lx = 128; pad_use(p); one(dt);
        } else if (!strcmp(a, "live")) { // the real loop, on the real clock
            float was = clock_fake; clock_fake = -1; late = 0;
            u32 t = real_us(), n = v * 60;
            countdown.start = now_ms() - 3000; race.lapStart = race.startAbs = 0;
            short *w = b[0] && strstr(l, " wav") ? xalloc(n * SR / 60 * 4) : 0;
            if (w) { snd_cap = w; snd_capN = n * SR / 60 * 2; }
            play(n);
            if (w) { snd_capN = 0; FILE *q = fopen("sound.pcm", "wb"); fwrite(w, 4, n * SR / 60, q); fclose(q); free(w); }
            logf_("live: %u pictures in %u ms, %u late, detail %.2f, sound peak %d", (unsigned)n, (unsigned)(real_us() - t) / 1000, (unsigned)late, detail, snd_peak);
            clock_fake = was;
        } else if (!strcmp(a, "check")) logf_("check at %.3f %.3f: near %d raw %.4f terrain %.4f", car.col, car.row, nearest_path(car.col, car.row), raw_height(car.col, car.row), ground_at(&car));
        else if (!strcmp(a, "info")) logf_("state %d pos %d lap %d/%d results %d speed %.1f at %.1f,%.1f armour %.0f best %.0f clock %.0f peak %d", gameState, race.playerPos, race.lap, race.totalLaps, race.nResult, car.speed, car.col, car.row, car.armour, isfinite(race.best) ? race.best : -1, now_ms(), snd_peak);
        else logf_("unknown: %s", l);
        (void)e;
    }
    logf_("done");
    fclose(log_file); log_file = 0;
    fclose(f);
}
