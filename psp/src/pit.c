// Pit stops, as in the web game: fuel, tyres and bodywork wear out, a crew of six puts them right.
// Where the lane runs is in track.c; the driving in ../src/sim.c calls what is here when EXTRAS is on
static const struct { double fast, stall, tank, rubber, gFuel, gTyres, gArmour; } PIT = { 2.2, 6.2, 2.3, 4.5, 30, 42, 32 }; // driving line and boxes, off the inner wall; laps on a tank and a set of tyres in a race of three; per second with everyone at work
static double pitClock;
// longer races come with a bigger tank and harder tyres: one stop will do
static double stint(void) { return MAXV(1, race.totalLaps / 3.0); }
static double tank_laps(void) { return PIT.tank * stint(); }
static bool pitting(void) { return pit.on && opt.pits && gameState == S_RACING && !trial(); }
static bool crew_here(void) { return pit.on && opt.pits && !trial(); }
static bool in_lane(const Car *o) { return pit.on && o->w * pit.side > wallDist - 0.2 && pit_ds(o->s) < PIT_LEN; }
static double box_ds(int k) { return PIT_FIRST + (k + 0.5) * PIT_BOX; }
static bool in_box(const Car *o) { return fabs(pit_ds(o->s) - box_ds(o->box)) < 1.7 && fabs(o->w * pit.side - wallDist - PIT.stall) < 1.35; }
static double bite_of(const Car *o) { return in_lane(o) ? 1 : traction; } // the lane is always swept

// ── what wear does to the driving
static double tyre_grip(const Car *o) { return pitting() ? lerpd(o == &car ? 0.27 : 0.58, 1, smoothd(0, 60, o->tyres)) : 1; }
static double understeer(const Car *o, double gas, double brk) { // on worn front tyres; lifting or braking helps the nose round
    if (!pitting() || o->tyres >= 60) return 0;
    return 0.5 * (1 - smoothd(0, 60, o->tyres)) * smoothd(0.3, 0.85, fabs(o->speed) / o->maxSpeed) * (brk > 0.1 ? 0.3 : lerpd(0.55, 1, gas));
}
static double power_of(const Car *o) {
    if (!pitting()) return 1;
    double k = lerpd(0.86, 1, smoothd(0, 45, o->armour));
    if (o->tyres <= 0) k *= 0.88;
    if (o->fuel <= 0) k *= 0.45; else if (o->fuel < 6 && sin(fmod(pitClock * 13, PI * 2)) + sin(fmod(pitClock * 7.7, PI * 2)) <= 0.5) k *= 0.5;
    return k;
}
static double laps_left(const Car *o) { return race.totalLaps - (o == &car ? race.lap + (race.started ? (double)playerPathIdx / pathCount : 0) : o->lap + (o->crossedStart ? (double)o->pathIdx / pathCount : 0)); }
static void wear(Car *o, double dt) {
    if (race.finished || has_finished(o) || o->wreck > 0) return;
    double laps = fabs(o->speed) * dt / trackLen;
    o->fuel = MAXV(0, o->fuel - laps * 100 * (0.5 + 0.5 * o->throttle) / tank_laps());
    // sliding takes the most out of the tyres, but less so on snow, ice and in the wet
    if (!o->airborne) o->tyres = MAXV(0, o->tyres - (laps * 70 / PIT.rubber + MAXV(0, o->slip - 2.5) * 0.3 * MINV(1, gripMul) * dt + (o->braking > 0.6 && o->speed > 9 ? 0.6 * dt : 0)) / stint());
    if (o != &car) return;
    int low = o->fuel < 26 ? 1 : o->tyres < 26 ? 2 : o->armour < 30 ? 3 : 0;
    if (low && o->warned != low && laps_left(o) > 0.25 && !in_lane(o)) {
        static const char *T[] = { "Low on fuel: pit this lap", "Tyres are going: pit this lap", "Car is badly damaged: pit this lap" };
        toast(T[low - 1], 2600);
        snd_beep(880, 0.12, SQUARE, 0.14, 0); snd_beep(880, 0.12, SQUARE, 0.14, 0.2);
    }
    o->warned = low;
}
static void crash(Car *o, double hit) { // hard knocks bend the car, whoever or whatever it hit
    if (o->isVan) o = o->owner;
    if (!pitting() || hit < 6 || !can_be_hit(o) || pitClock - o->crashAt < 0.35) return;
    o->crashAt = pitClock;
    o->armour = MAXV(0, o->armour - MINV(30, (hit - 5) * 2));
    if (o->armour > 0) return;
    o->wreck = 3.6; o->stun = 0;
    view_blowup(o);
    snd_explosion(earshot(o->col, o->row), true);
    if (o == &car) { toast("That was one crash too many", 2200); view_shake(1); }
}

// ── rivals: when to come in, and driving there
static bool wants_pit(Car *a) {
    double left = laps_left(a), range = a->fuel / 100 * tank_laps();
    if ((a != &car && !a->crossedStart) || left < 0.3) return false;
    if (range < MINV(left, 1.12) || a->tyres < 24 || a->armour < 32) return true;
    return range < left && a->fuel < 72 && rnd01() < 0.45; // some like to get it over with
}
static double pit_line(double ds, int box, bool stopping) { // through the lane, swinging into the box and out again
    double road = halfW - 2, fast = wallDist + PIT.fast, c = box_ds(box), w = lerpd(road, fast, smoothd(-7, 19, ds)) + (road - fast) * smoothd(PIT_END, PIT_LEN + 6, ds);
    return w + (PIT.stall - PIT.fast) * smoothd(c - 7.5, c - 1.5, ds) * (stopping ? 1 : 1 - smoothd(c + 0.8, c + 8, ds));
}
static bool pit_drive(Car *a, double dt, Stop *st) {
    st->hold = false;
    if (!pitting()) return false;
    double ds = pit_ds(a->s);
    if (ds > trackLen / 2) ds -= trackLen;
    if (!a->pitting) {
        if (ds > -34 && ds < -10) { if (!a->pitAsk && !race.finished && wants_pit(a)) a->pitting = 1; a->pitAsk = true; } else a->pitAsk = false;
        if (!a->pitting) return false;
    }
    double rem = box_ds(a->box) - ds;
    if (a->pitting == 1 && (rem < 0.3 || (rem < 1 && a->speed < 0.7))) a->pitting = 2;
    if (a->pitting == 2) {
        double need = MINV(99, (laps_left(a) + 0.2) / tank_laps() * 100);
        a->angle += ang_diff(pit_angle(ds) - a->angle) * MINV(1, dt * 4);
        if (a->fuel >= need && a->tyres >= 85 && a->armour >= 90) a->full = true;
        a->release = a->full ? a->release + dt : 0; // the men get a moment to step back
        if (fabs(rem) > 4.5 || a->release > 0.6) a->pitting = 3;
        double w = a->w * pit.side, off = wallDist + PIT.stall - w, p[2], q[2];
        if (fabs(off) > 0.9 || fabs(rem) > 1.2) { // shoved off the mark: roll back
            pit_point(ds, w, p); pit_point(ds + clampd(rem, -1, 1), w + clampd(off, -1, 1), q);
            a->col += (q[0] - p[0]) * dt * 2.2; a->row += (q[1] - p[1]) * dt * 2.2;
        }
        st->hold = true; st->v = 0;
        return true;
    }
    if (ds > PIT_LEN + 3) { a->pitting = 0; return false; }
    double ahead = a->pitting == 1 && rem < 9 ? 2.4 : 3 + a->speed * 0.2, v = ds > -12 && ds < PIT_END ? 17 : ds < 0 ? 21 : 60;
    if (a->pitting == 1) v = MINV(v, sqrt(2 * 11 * MAXV(0, rem - 0.2)) + 0.25);
    Car *l[5];
    int n = racers(l);
    double hc = cos(a->angle), hs = sin(a->angle);
    for (int i = 0; i < n; i++) { // wait for whoever is turning into a box in front
        Car *o = l[i];
        if (o == a || !in_lane(o)) continue;
        double dx = o->col - a->col, dy = o->row - a->row, f = dx * hc + dy * hs;
        if (f > 0 && f < 6 && fabs(-dx * hs + dy * hc) < 1.5) v = MINV(v, MAXV(0, o->speed + (f - 4) * 2));
    }
    pit_point(ds + ahead, pit_line(ds + ahead, a->box, a->pitting == 1), st->p);
    st->v = v;
    return true;
}
// A helping hand into your own box: between the lines, on the mark. Far too fast, or on the gas, and you are on your own
static void guide_in(double dt) {
    if (!pitting() || !in_lane(&car)) { car.release = 0; return; }
    if (car.served && car.throttle > 0.05) car.release = 1; // done here, off you go
    double ds = pit_ds(car.s), rem = box_ds(car.box) - ds;
    if (car.release || dazed(&car) || car.airborne || race.finished || rem > 12 || rem < -3.6) return;
    double v = fabs(car.speed), can = sqrt(60 * MAXV(0, rem)) + 5, w = car.w * pit.side, mid = wallDist + PIT.stall, k = (1 - smoothd(15, 20, v)) * (1 - smoothd(can, can + 5, v));
    bool gas = car.throttle > 0.05;
    if (k <= 0 || (gas && w < wallDist + PIT.fast + 1)) return;
    double off = w < mid ? MAXV(0, pit_line(ds + 1.5 + v * 0.12, car.box, true) - w) : mid - w, a[2], b[2];
    pit_point(ds, w, a); pit_point(ds, w + 1, b);
    double nx = b[0] - a[0], ny = b[1] - a[1], right = -sin(car.angle) * nx + cos(car.angle) * ny < 0 ? -1 : 1;
    double pull = k * (gas ? 0.5 : 1) * (car.steer * right * signd(off) < -0.5 ? 0.3 : 1), move = clampd(off * 3.2, -1, 1) * MINV(3.4, v * 0.5) * pull * dt;
    car.col += nx * move; car.row += ny * move;
    car.angle += ang_diff(pit_angle(ds) + right * clampd(off * 0.22, -0.45, 0.45) * (car.speed < 0 ? -1 : 1) - car.angle) * MINV(1, dt * 5 * pull * MINV(1, v / 2));
    if (gas) return;
    double want = rem > 0.25 ? MINV(sqrt(2 * 15 * rem), 1 + rem * 2.6) : rem < -0.6 ? -1.8 : 0;
    if (car.speed > want) car.speed = MAXV(want, car.speed - 30 * k * dt);
    else if (rem < 7) car.speed = MAXV(car.speed, MINV(MINV(want, 4), car.speed + (rem < 5 ? 60 : 14) * dt));
}

// ── the crew: one with the lollipop, who also fixes the bodywork, four on the wheels, one with the fuel
enum { M_WAIT, M_RUN, M_WORK, M_FLY, M_DOWN, M_HOP, M_PERCH };
typedef struct { int box, role, st; double x, z, y, vx, vy, vz, a, step, turn, spin, t, v, dur, arc, from[3], to[3]; bool up; } Man;
static Man crew[24];
static const double HOME[6][2] = { { 2.55, 6.2 }, { -2.5, 8 }, { -1.5, 8 }, { -0.4, 8 }, { 0.7, 8 }, { 1.9, 8 } }, WORK[6][2] = { { 1.75, 0 }, { 0.92, 1.12 }, { -0.92, 1.12 }, { 0.92, -1.12 }, { -0.92, -1.12 }, { -0.25, 1.15 } };
static double lane_ds(double x, double z) { return pit_ds(project_near(x, z, imod((int)((pit.s0 + PIT_LEN / 2) / pathStep), pathCount), (int)(PIT_LEN / 2 / pathStep) + 8, false).s); }
static Car *car_of_box(int b) { if (gameState != S_RACING && gameState != S_PAUSED) return 0; return b < nAi ? &ai[b] : b == nAi ? &car : 0; }
static double lane_face(const Man *m) { return pit_angle(box_ds(m->box)) - PI / 2 * pit.side; }
static void reset_crew(void) {
    if (!pit.on) return;
    for (int i = 0; i < 24; i++) {
        Man *m = &crew[i];
        double p[2];
        memset(m, 0, sizeof *m);
        m->box = i / 6; m->role = i % 6;
        pit_point(box_ds(m->box) + HOME[m->role][0], wallDist + HOME[m->role][1], p);
        m->x = p[0]; m->z = p[1]; m->y = world_y(p[0], p[1]);
        m->a = m->role ? lane_face(m) : pit_angle(box_ds(m->box)) + PI;
        m->step = rnd01() * 6;
    }
}
static void reset_pits(void) {
    Car *l[5];
    int n = racers(l);
    for (int i = 0; i < n; i++) {
        Car *o = l[i];
        o->fuel = o->tyres = 100;
        o->pitting = o->warned = 0; o->crashAt = pitClock - 1; o->leaving = o->release = 0;
        o->serving = o->served = o->full = o->pitAsk = false;
        o->box = i ? i - 1 : nAi;
    }
    reset_crew();
}
static void serve(Car *o, double dt) {
    bool here = in_lane(o) && in_box(o) && !(o->wreck > 0) && !o->airborne;
    o->serving = here && fabs(o->speed) < 1.3 && !(o == &car && o->throttle > 0.05) && o->pitting != 3;
    if (!here) { o->served = o->full = false; return; }
    if (!o->serving) return;
    o->served = true; o->leaving = pitClock + 2.5;
    if (o->full) return;
    int busy[3] = { 0 };
    for (int i = o->box * 6; i < o->box * 6 + 6; i++) if (crew[i].st == M_WORK) busy[crew[i].role == 0 ? 2 : crew[i].role == 5]++;
    double t0 = o->tyres;
    o->tyres = MINV(100, o->tyres + PIT.gTyres * busy[0] / 4 * dt);
    o->fuel = MINV(100, o->fuel + PIT.gFuel * busy[1] * dt);
    o->armour = MINV(100, o->armour + PIT.gArmour * busy[2] * dt);
    if (busy[0] && o->tyres < 100 && (int)(t0 / 24) != (int)(o->tyres / 24)) { double e = 0.1 * earshot(o->col, o->row); snd_beep(190, 0.16, SAW, e, 0); snd_beep(260, 0.12, SAW, e, 0.14); }
    if (busy[2] && o->armour < 100 && rnd01() < dt * 5) fx_sparks(o->col + cos(o->angle) * 1.4, o->row + sin(o->angle) * 1.4, altitude(o) + 0.9, 3, 0, 0);
    if (o == &car && o->fuel >= 100 && o->tyres >= 100 && o->armour >= 100) { o->full = true; snd_beep(990, 0.1, SQUARE, 0.16, 0); snd_beep(1320, 0.22, SQUARE, 0.16, 0.11); }
}
static bool threatens(const Car *q, const Man *m) { // will this car run into this one within the next moment?
    double v = hypot(q->vx, q->vy), dx = m->x - q->col, dz = m->z - q->row;
    if (v < 4 || q->wreck > 0 || fabs(dx) > 16 || fabs(dz) > 16) return false;
    double f = (dx * q->vx + dz * q->vy) / v;
    return f > -1.8 && f < v * 0.45 + 1.8 && fabs(-dx * q->vy + dz * q->vx) / v < 1.15;
}
static void hop(Man *m, double x, double z, double y, bool up) {
    double d = hypot(x - m->x, z - m->z);
    m->st = M_HOP; m->t = m->turn = 0; m->up = up; m->dur = 0.24 + d * 0.045; m->arc = 0.35 + d * 0.38;
    m->from[0] = m->x; m->from[1] = m->z; m->from[2] = m->y; m->to[0] = x; m->to[1] = z; m->to[2] = y;
}
static void onto_wall(Man *m) { double p[2]; pit_point(clampd(lane_ds(m->x, m->z), PIT_TAPER, PIT_END), wallDist + PIT_EXT + 0.16, p); hop(m, p[0], p[1], world_y(p[0], p[1]) + 0.71, true); }
static void launch_man(Man *m, Car *o, double v) {
    m->st = M_FLY; m->t = m->turn = 0;
    m->vx = o->vx * 0.72 + rndc(2); m->vz = o->vy * 0.72 + rndc(2); m->vy = 5.5 + v * 0.3;
    m->a = atan2(-o->vy, -o->vx); m->spin = 5 + v * 0.22;
    o->speed *= 0.93;
    double e = 0.16 * earshot(m->x, m->z);
    for (int i = 0; i < 4; i++) snd_beep(i & 1 ? 620 : 880, 0.12, TRIANGLE, e, i * 0.15);
    if (o == &car) { snd_thud(0.6); view_shake(0.35); toast("Ai ai ai ai! Brake for your box", 1900); }
}
static void move_man(Man *m, double dt, bool live, Car **f, int nf) {
    static const double GREY[3] = { 150, 145, 138 };
    double ground = world_y(m->x, m->z);
    m->t += dt;
    if (m->st == M_FLY) {
        m->vy -= 19 * dt;
        m->x = clampd(m->x + m->vx * dt, 2, MAP_SIZE - 2); m->z = clampd(m->z + m->vz * dt, 2, MAP_SIZE - 2); m->y += m->vy * dt; m->turn += m->spin * dt;
        if (m->y > ground || m->vy > 0) return;
        m->y = ground;
        fx_dust(m->x, m->z, ground / HS, 5, GREY);
        if (m->vy < -6 && m->t < 2.5) { m->vy *= -0.32; m->vx *= 0.5; m->vz *= 0.5; m->t = 2.5; return; } // one bounce, then a slide
        m->st = M_DOWN; m->t = 0;
        return;
    }
    if (m->st == M_HOP) {
        double k = MINV(1, m->t / m->dur);
        m->x = lerpd(m->from[0], m->to[0], k); m->z = lerpd(m->from[1], m->to[1], k); m->y = lerpd(m->from[2], m->to[2], k) + 4 * k * (1 - k) * m->arc;
        m->a += ang_diff(lane_face(m) - m->a) * MINV(1, dt * 18);
        if (k >= 1) { m->st = m->up ? M_PERCH : M_WAIT; m->t = m->v = 0; }
        return;
    }
    if (m->st == M_PERCH) { // down again once it is quiet
        if (m->t < 0.4) return;
        for (int i = 0; live && i < nf; i++) if (threatens(f[i], m) || (hypot(f[i]->vx, f[i]->vy) > 3 && hypot(f[i]->col - m->x, f[i]->row - m->z) < 4)) return;
        double p[2];
        pit_point(lane_ds(m->x, m->z), wallDist + 8, p);
        hop(m, p[0], p[1], world_y(p[0], p[1]), false);
        return;
    }
    m->y = ground;
    if (m->st == M_DOWN) {
        double k = exp(-5 * dt);
        m->x += m->vx * dt; m->z += m->vz * dt; m->vx *= k; m->vz *= k;
        if (m->t > 1.5) { m->st = M_WAIT; m->turn = 0; }
        return;
    }
    Car *o = live ? car_of_box(m->box) : 0;
    double T[2], side = pit.side, bx = box_ds(m->box);
    bool work = false;
    pit_point(bx + HOME[m->role][0], wallDist + HOME[m->role][1], T);
    if (o && in_lane(o) && in_box(o)) {
        if (o->serving && !o->full) {
            double c = cos(o->angle), s = sin(o->angle), F = WORK[m->role][0], l = WORK[m->role][1] * side, dx = m->x - o->col, dz = m->z - o->row, mf = dx * c + dz * s, ml = -dx * s + dz * c;
            // round the car, not through it
            if (m->role && ml * l < 0 && fabs(ml) > 0.25) { if (fabs(mf) < 2) l = ml, F = signd(F) * 2.5; else F = signd(F) * 2.4; } else work = true;
            T[0] = o->col + c * F - s * l; T[1] = o->row + s * F + c * l;
        } else if (o->served) { // whoever is on the far side stays there until the car is gone
            if (!m->role) pit_point(bx + 2.7, wallDist + 8, T);
            else if (project_near(m->x, m->z, o->pi, 14, false).w * side < wallDist + PIT.stall - 0.4) pit_point(bx + WORK[m->role][0] * 1.6, wallDist + PIT.stall - 1.6, T);
        }
    }
    double dx = T[0] - m->x, dz = T[1] - m->z, d = hypot(dx, dz), face;
    if (d > 0.12) {
        m->v = MINV(MINV(6, m->v + 22 * dt), d * 9 + 0.6);
        double k = MINV(1, m->v * dt / d);
        m->x += dx * k; m->z += dz * k;
        if (d > 0.3) m->st = M_RUN;
        m->step = fmod(m->step + m->v * dt * 3.1, PI * 2);
        face = d < 0.5 && work ? atan2(o->row - m->z, o->col - m->x) : atan2(dz, dx);
    } else {
        m->v = 0; m->st = work ? M_WORK : M_WAIT;
        face = work ? m->role && m->role < 5 ? o->angle - PI / 2 * signd(WORK[m->role][1]) * side : atan2(o->row - m->z, o->col - m->x) : m->role ? lane_face(m) : pit_angle(bx) + PI;
    }
    m->a += ang_diff(face - m->a) * MINV(1, dt * 11);
    if (!live) return;
    // everyone jumps onto the wall when a car comes at them, except the one with the lollipop, who trusts the own driver to stop
    for (int i = 0; i < nf; i++) {
        Car *q = f[i];
        bool trusts = !m->role && q->box == m->box;
        if (!trusts && threatens(q, m)) { onto_wall(m); return; }
        double ex = m->x - q->col, ez = m->z - q->row;
        if (fabs(ex) > 2.2 || fabs(ez) > 2.2 || q->wreck > 0 || air_clearance(q) > 2.5) continue;
        double c = cos(q->angle), s = sin(q->angle), fw = ex * c + ez * s, l = -ex * s + ez * c, v = hypot(q->vx, q->vy);
        if (fabs(fw) > 1.75 || fabs(l) > 0.92) continue;
        if (v > 6.5 && trusts && !(pitClock < q->leaving)) { launch_man(m, q, v); return; }
        if (v > 4 && !trusts) { onto_wall(m); return; }
        if (fabs(l) > 0.6 || fabs(fw) < 1.2) { double p = (0.93 - fabs(l)) * (l < 0 ? -1 : 1); m->x -= s * p; m->z += c * p; }
        else { double p = (1.76 - fabs(fw)) * signd(fw); m->x += c * p; m->z += s * p; }
    }
}
static void update_pits(double dt) { // every small step: the cars
    if (!pitting() || counting_down()) return;
    pitClock += dt;
    Car *l[5];
    int n = racers(l);
    for (int i = 0; i < n; i++) {
        Car *o = l[i];
        wear(o, dt); serve(o, dt);
        if (car.armed) continue; // else the weapons see to this
        o->grace = MAXV(0, o->grace - dt); o->stun = MAXV(0, o->stun - dt);
        if (o->wreck > 0) { o->wreck -= dt; if (rnd01() < dt * 40) fx_burn(o->col, o->row, altitude(o) + 1.5, true); if (o->wreck <= 0) recover(o); }
        else if (o->armour < 70) { double bad = 1 - o->armour / 100; if (rnd01() < dt * (26 + 34 * bad)) fx_damage(o, bad); }
    }
}
static void update_crew(double dt) { // once a picture: the crew, unless there is nothing to do
    if (!crew_here()) return;
    Car *l[5], *f[5];
    int nf = 0, n = gameState == S_RACING ? racers(l) : 0;
    for (int i = 0; i < n; i++) if (l[i]->w * pit.side > halfW && fmod(pit_ds(l[i]->s) + 12, trackLen) < PIT_LEN + 24) f[nf++] = l[i];
    static double after;
    if (nf) after = 6; else if ((after -= dt) < 0) return; // long enough for all to be back in place
    for (int i = 0; i < 24; i++) move_man(&crew[i], dt, gameState == S_RACING && !counting_down(), f, nf);
}
