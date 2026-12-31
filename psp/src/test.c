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
            if (demo) queue_load((int)v - 1, true); else start_level((int)v - 1, strstr(l, "champ") ? M_CHAMP : strstr(l, "trial") ? M_TRIAL : M_QUICK);
            while (gameState == S_LOADING) one(dt);
            rnd_state = 12345; gtime = 0; cs.tvKind = 0; clock_fake = 1000;
            if (!demo) reset_race();
            view_cut();
        } else if (!strcmp(a, "step")) for (int i = 0; i < v * 60; i++) one(dt);
        else if (!strcmp(a, "skip")) for (int i = 0; i < v * 60 && gameState == S_RACING; i++) { clock_fake += dt * 1000; simulate(dt); update_trial(); fx_update(dt); }
        else if (!strcmp(a, "shot")) { draw_frame(0); frame_show(); shot(b); }
        else if (!strcmp(a, "state")) gameState = (int)v;
        else if (!strcmp(a, "key")) ui_key((int)v);
        else if (!strcmp(a, "set")) {
            char k[40]; int q = 0;
            sscanf(l, "%*s %39s %d", k, &q);
            if (!strcmp(k, "cam")) { camMode = q; view_cut(); } else if (!strcmp(k, "weapons")) opt.weapons = q; else if (!strcmp(k, "caravans")) opt.caravans = q; else if (!strcmp(k, "pits")) { opt.pits = q; crew_dress(); } else if (!strcmp(k, "fuel")) car.fuel = q; else if (!strcmp(k, "tyres")) car.tyres = q; else if (!strcmp(k, "body")) car.armour = q; else if (!strcmp(k, "cup")) ui.cup = q; else if (!strcmp(k, "car")) ui.car = q; else if (!strcmp(k, "track")) ui.track = q;
            else if (!strcmp(k, "auto")) autopilot = q; else if (!strcmp(k, "diff")) opt.diff = q; else if (!strcmp(k, "save")) { testSave = true; if (q == 1) prefs_save(); if (q == 2) { gameState = S_PAUSED; save_due(); save_wait(); memset(places, 0, sizeof places); prefs_load(); ghosts_load(); logf_("settings: rivals %s, place on track 3: %d, record there %.0f, ghost on track 1: %d ms", DIFF[opt.diff].name, places[2], opt.records[2], ghostTimes[0]); } } else if (!strcmp(k, "detail")) detail = q / 100.f; else if (!strcmp(k, "gas")) in.up = q; else if (!strcmp(k, "idx")) ui.idx = q; else if (!strcmp(k, "mode")) raceMode = q; else if (!strcmp(k, "fire")) fire_weapon(&car, q); else if (!strcmp(k, "wreck")) hit_car(q ? &ai[q - 1] : &car, 200, &car);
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
        } else if (!strcmp(a, "deck")) { // drive on until the car is on a bridge
            for (int i = 0; i < 3600 && !car.deck; i++) one(dt);
            logf_("on a bridge: %d, at %.1f,%.1f", car.deck, car.col, car.row);
        } else if (!strcmp(a, "check")) logf_("check at %.3f %.3f: near %d raw %.4f terrain %.4f", car.col, car.row, nearest_path(car.col, car.row), raw_height(car.col, car.row), ground_at(&car));
        else if (!strcmp(a, "tow")) { // how the slipstreams were used over some seconds of driving
            double best = 0, sum = 0, top = 0; int c = 0, pass = 0, was = race.playerPos;
            for (int i = 0; i < v * 60 && gameState == S_RACING && !race.finished; i++) { clock_fake += dt * 1000; simulate(dt); update_trial(); for (int k = 0; k < nAi; k++) { sum += ai[k].draft; c++; best = MAXV(best, ai[k].draft); top = MAXV(top, ai[k].speed / ai[k].maxSpeed); pass += ai[k].passing > RIVAL_TOW.pass - 0.001f; } }
            logf_("tow: rivals' draft %.3f on average, best %.2f, %d times pulled out to pass, top speed x%.3f; place %d, was %d; player's draft %.2f", c ? sum / c : 0, best, pass, top, race.playerPos, was, car.draft);
        } else if (!strcmp(a, "trial")) logf_("trial: lap %d, best lap %s, ghost %s at %.1f,%.1f, gap %.2f (%d), %d moments", race.lap, bestLap >= 0 ? lap_str(laps[bestLap].time) : "-", ghostShown ? "shown" : "hidden", ghostCar.col, ghostCar.row, trialS.gap, trialS.hasGap, run_lap()->n);
        else if (!strcmp(a, "pit")) logf_("pit: track %d box %d ds %.1f lane %d inbox %d serving %d full %d mode %d fuel %.0f tyres %.0f body %.0f; rivals %d%d%d fuel %.0f %.0f %.0f; crew 0 %d, 1 %d", level + 1, car.box, pit_ds(car.s), in_lane(&car), in_box(&car), car.serving, car.full, car.pitting, car.fuel, car.tyres, car.armour, ai[0].pitting, ai[1].pitting, ai[2].pitting, ai[0].fuel, ai[1].fuel, ai[2].fuel, crew[car.box * 6].st, crew[car.box * 6 + 1].st);
        else if (!strcmp(a, "topit")) { // drive on until the car stands in its box
            int i = 0; for (; i < v * 60 && !(car.serving && in_box(&car)); i++) { clock_fake += dt * 1000; simulate(dt); fx_update(dt); }
            logf_("in the box: %d after %d s, lap %d", car.serving, i / 60, race.lap);
        } else if (!strcmp(a, "home") || !strcmp(a, "result")) { // home: until I have finished; result: who came in when
            bool home = a[0] == 'h';
            for (int i = 0; home && i < 420 * 60 && gameState == S_RACING && !has_finished(&car); i++) { clock_fake += dt * 1000; simulate(dt); fx_update(dt); }
            Result r[5]; int n = sorted_results(r); char o[200] = "";
            for (int i = 0; i < n; i++) sprintf(o + strlen(o), " %s %.1f", r[i].name, isfinite(r[i].time) ? r[i].time / 1000 : -1);
            logf_("%s, over %d:%s", a, race.finished, o);
        } else if (!strcmp(a, "race")) { // to the end of the race: stops and the result
            int in_[4] = { 0 }, wr[4] = { 0 }, st[4] = { 0 }, i = 0; bool was[4] = { 0 }, ww[4] = { 0 }; double lowF = 100, lowT = 100, stuck = 0;
            for (; i < v * 60 && !race.finished; i++) {
                clock_fake += dt * 1000; simulate(dt);
                for (int k = 0; k < 4; k++) { Car *o = k < nAi ? &ai[k] : &car; bool s = o->serving, w = o->wreck > 0; if (s && !was[k]) in_[k]++; if (w && !ww[k]) wr[k]++; was[k] = s; ww[k] = w; st[k] += s; lowF = MINV(lowF, o->fuel); lowT = MINV(lowT, o->tyres); if (!s && o->speed < 1 && !w) stuck += dt; }
            }
            Result r[5]; int n = sorted_results(r); char q[200] = "";
            for (int k = 0; k < n; k++) sprintf(q + strlen(q), " %s %.1f", r[k].name, isfinite(r[k].time) ? r[k].time / 1000 : -1);
            logf_("race track %d: finished %d after %d s; stops %d %d %d %d, seconds in the box %d %d %d %d, wrecks %d %d %d %d, lowest fuel %.0f tyres %.0f, standing still %.0f s;%s", level + 1, race.finished, i / 60, in_[0], in_[1], in_[2], in_[3], st[0] / 60, st[1] / 60, st[2] / 60, st[3] / 60, wr[0], wr[1], wr[2], wr[3], lowF, lowT, stuck, q);
        } else if (!strcmp(a, "info")) logf_("state %d pos %d lap %d/%d results %d speed %.1f at %.1f,%.1f armour %.0f best %.0f clock %.0f peak %d", gameState, race.playerPos, race.lap, race.totalLaps, race.nResult, car.speed, car.col, car.row, car.armour, isfinite(race.best) ? race.best : -1, now_ms(), snd_peak);
        else logf_("unknown: %s", l);
        (void)e;
    }
    logf_("done");
    fclose(log_file); log_file = 0;
    fclose(f);
}
