// What is in the picture: the track's scenery, cars, effects and the cameras
static double gtime; // seconds of play, for blinking things
static int camMode;
static const char *CAMS[] = { "Classic", "Chase", "Bonnet" };

static bool far_view(void) { return cam.pos.y < 0 || cam.up.y > 0.8f; } // the horizon is in the picture

// ── particles
typedef struct { double x, y, z, vx, vy, vz, s, gs, a, life, c[3], drag, age; bool spark, clear; } Puff;
#define FXN 200
static Puff puffs[FXN]; static int nPuff, puffAt;
static double pow22(double x) { return x * sqrt(sqrt(x)) * (x > 0 ? 0.98f : 0); } // close to x^2.2, only for colours
static void emit(Puff p) { p.age = 0; if (nPuff < FXN) puffs[nPuff++] = p; else { puffAt = (puffAt + 1) % FXN; puffs[puffAt] = p; } }
#define PUFF(...) do { Puff p_ = { __VA_ARGS__ }; emit(p_); } while (0)
static void fx_dust(double col, double row, double h, int n, const double *rgb) {
    for (int i = 0; i < n; i++) PUFF(.x = col + rndc(1), .y = h * HS + 0.12, .z = row + rndc(1), .vx = rndc(2.6), .vy = 0.5 + rnd01() * 0.8, .vz = rndc(2.6), .s = 0.2 + rnd01() * 0.2, .gs = 1.3, .a = 0.42, .life = 0.7 + rnd01() * 0.8, .c = { pow22(rgb[0] / 255), pow22(rgb[1] / 255), pow22(rgb[2] / 255) }, .drag = 2.2);
}
static void fx_smoke(const double *p, double h, double level_, double vx, double vy) {
    bool w = look.wet;
    if (rnd01() < 0.45) return;
    if (looseRoad) { fx_dust(p[0], p[1], h, 1, look.dust); return; }
    PUFF(.x = p[0] + rndc(0.2), .y = h * HS + 0.1, .z = p[1] + rndc(0.2), .vx = vx * 0.22 + rndc(0.7), .vy = 0.35 + rnd01() * 0.4, .vz = vy * 0.22 + rndc(0.7), .s = 0.2, .gs = 1.25, .a = 0.32 + 0.34 * level_, .life = 1 + rnd01() * 1.1, .c = { w ? 0.62 : 0.7, w ? 0.66 : 0.7, w ? 0.7 : 0.72 }, .drag = 1.6);
}
static void fx_sparks(double col, double row, double h, int n, double vx, double vy) {
    for (int i = 0; i < n; i++) PUFF(.spark = true, .x = col, .y = h * HS, .z = row, .vx = vx * 0.5 + rndc(7), .vy = 1 + rnd01() * 3, .vz = vy * 0.5 + rndc(7), .s = 0.03, .a = 1, .life = 0.2 + rnd01() * 0.4, .c = { 1, 0.55 + rnd01() * 0.25, 0.18 }, .drag = 0.6);
}
static void fx_blast(double col, double row, double y, double size) {
    for (int i = 0; i < 10 * size; i++) PUFF(.x = col + rndc(0.7), .y = y * HS, .z = row + rndc(0.7), .vx = rndc(7 * size), .vy = 0.6 + rnd01() * 2.4 * size, .vz = rndc(7 * size), .s = 0.25 * size, .gs = 1.1 * size, .a = 0.85, .life = 0.25 + rnd01() * 0.4, .c = { 9, 2.6 + rnd01() * 2, 0.5 }, .drag = 3);
    for (int i = 0; i < 7 * size; i++) PUFF(.x = col + rndc(1), .y = y * HS + 0.2, .z = row + rndc(1), .vx = rndc(3 * size), .vy = 0.9 + rnd01() * 1.3, .vz = rndc(3 * size), .s = 0.35 * size, .gs = 1.7 * size, .a = 0.5, .life = 0.9 + rnd01() * 0.9, .c = { 0.05, 0.048, 0.045 }, .drag = 1.7);
    fx_sparks(col, row, y + 0.5, (int)(12 * size), 0, 0);
}
static void fx_trail(double col, double row, double y) { if (rnd01() < 0.5) PUFF(.x = col, .y = y * HS - 0.2, .z = row, .vx = rndc(0.5), .vy = 0.15, .vz = rndc(0.5), .s = 0.16, .gs = 0.5, .a = 0.5, .life = 0.45 + rnd01() * 0.35, .c = { 0.75, 0.74, 0.72 }, .drag = 1.5); }
static void fx_burn(double col, double row, double y, bool fire) {
    if (rnd01() < 0.4) return;
    if (fire) PUFF(.x = col + rndc(0.9), .y = y * HS - 0.2, .z = row + rndc(0.9), .vx = rndc(0.6), .vy = 1.2 + rnd01(), .vz = rndc(0.6), .s = 0.3, .gs = 0.4, .a = 0.9, .life = 0.3 + rnd01() * 0.3, .c = { 8, 2.4, 0.4 }, .drag = 1);
    PUFF(.x = col + rndc(0.5), .y = y * HS, .z = row + rndc(0.5), .vx = rndc(0.5), .vy = 1 + rnd01() * 0.7, .vz = rndc(0.5), .s = 0.2, .gs = fire ? 1.5 : 0.8, .a = fire ? 0.6 : 0.4, .life = 0.8 + rnd01() * 0.8, .c = { 0.05, 0.05, 0.05 }, .drag = 1);
}
static void fx_damage(Car *o, double bad) {
    if (rnd01() < 0.4) return;
    double c = cos(o->angle), s = sin(o->angle), g = lerpd(0.62, 0.16, MINV(1, bad * 1.25));
    PUFF(.clear = true, .x = o->col + c * 0.8 + rndc(0.4), .y = altitude(o) * HS + 0.3, .z = o->row + s * 0.8 + rndc(0.4), .vx = o->vx * 0.7 + rndc(0.5), .vy = 1 + rnd01() * 0.6, .vz = o->vy * 0.7 + rndc(0.5), .s = 0.22 + 0.16 * bad, .gs = 0.8 + 0.9 * bad, .a = 0.5 + 0.4 * bad, .life = 0.9 + rnd01() * 0.6, .c = { g, g, g }, .drag = 1.5);
}
static void fx_update(double dt) {
    int k = 0;
    for (int i = 0; i < nPuff; i++) {
        Puff *p = &puffs[i];
        if ((p->age += dt) >= p->life) continue;
        double d = 1 / (1 + p->drag * dt);
        p->vx = p->vx * d + (p->spark ? 0 : 0.5 * dt); p->vz *= d; p->vy = p->spark ? p->vy - 11 * dt : p->vy * d;
        p->x += p->vx * dt; p->y += p->vy * dt; p->z += p->vz * dt;
        if (k != i) puffs[k] = *p;
        k++;
    }
    nPuff = k;
}
typedef struct { u16 u, v; u32 c; float x, y, z; } FV; // a point of an effect
#define FV_TYPE (GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D)
enum { FX_SHADOW, FX_SMOKE, FX_DOT, FX_BEAM };
static const u16 FXU[4][2] = { { 0, 0 }, { 16384, 0 }, { 0, 16384 }, { 16384, 16384 } };
static void sprite(FV *o, int pic, V3 p, double r, u32 c) {
    V3 d = vmul(vadd(cam.right, cam.up), r);
    u16 u = FXU[pic][0] + 256, v = FXU[pic][1] + 256;
    FV a = { u, v + 15872, c, p.x - d.x, p.y - d.y, p.z - d.z }, b = { u + 15872, v, c, p.x + d.x, p.y + d.y, p.z + d.z };
    o[0] = a; o[1] = b;
}
static u32 scr(double r, double g, double b, double a) { return (u32)(clampd(a, 0, 1) * 255) << 24 | (u32)(clampd(b, 0, 1) * 255) << 16 | (u32)(clampd(g, 0, 1) * 255) << 8 | (u32)(clampd(r, 0, 1) * 255); }
static void fx_draw(void) {
    if (!nPuff) return;
    M4 id = m4_id();
    set_model(&id); tex_bind(&fxPic, 1); set_cull(false);
    V3 li = vlerp(light.up, light.sun, 0.35);
    double grey = (li.x + li.y + li.z) / 3;
    li = vlerp(li, v3(grey, grey, grey), 0.75);
    for (int glow = 0; glow < 2; glow++) {
        int n = 0;
        for (int i = 0; i < nPuff; i++) n += (puffs[i].spark || puffs[i].c[0] > 1.5) == glow;
        if (!n) continue;
        FV *v = sceGuGetMemory(n * 2 * sizeof(FV)), *o = v;
        for (int i = 0; i < nPuff; i++) {
            Puff *p = &puffs[i];
            if ((p->spark || p->c[0] > 1.5) != glow) continue;
            double t = p->age / p->life, u = 1 - t, r = p->s + p->gs * (1 - u * u), a = p->spark ? u : p->a * MINV(1, t * 9) * u * sqrt(u);
            V3 at = v3(p->x, p->y + (p->spark ? 0 : r * 0.62), p->z);
            if (p->clear) a *= smoothd(1.8, 7.5, vlen(vsub(at, cam.pos)));
            if (!glow && a < 0.05) continue;
            u32 c;
            if (glow) c = p->spark ? scr(1, p->c[1] + 0.2, 0.45, a) : scr(1, 0.35 + p->c[1] * 0.09 * u, 0.12 + 0.2 * u, a * 0.8);
            else { double g = sqrt(p->c[0]) * 1.06, h = sqrt(p->c[1]) * 1.06, b = sqrt(p->c[2]) * 1.06; c = scr(g * li.x, h * li.y * 0.95, b * li.z, a); }
            sprite(o, FX_SMOKE, at, r, c);
            o += 2;
        }
        blend(glow ? 2 : 1);
        n = (o - v) / 2;
        if (n) sceGuDrawArray(GU_SPRITES, FV_TYPE, n * 2, 0, v);
        stat.tris += n * 2; stat.draws++;
    }
    blend(0);
}

// What lies flat on the road (shadows, skid marks, light) is pulled a little towards the camera. It stays
// in the same place in the picture, but the road, which is drawn with fewer points than the car drives on, can't cover it
static void set_flat_model(void) {
    float k = far_view() ? 0.045f : 0.014f;
    M4 m = m4_scale(1 - k, 1 - k, 1 - k);
    m.m[12] = cam.pos.x * k; m.m[13] = cam.pos.y * k; m.m[14] = cam.pos.z * k;
    set_model(&m);
}

// ── skid marks: the newest pushes out the oldest
#define SKID_SET 48
#define SKID_SETS 24
typedef struct { u32 c; float x, y, z; } SV;
static SV __attribute__((aligned(64))) skidV[SKID_SETS][SKID_SET * 6];
static struct { int n; V3 lo, hi; } skidS[SKID_SETS]; static int skidAt;
static void skid_add(const double *a, const double *b, double lv) {
    double dx = b[0] - a[0], dy = b[1] - a[1], l = hypot(dx, dy), nx = -dy / (l ? l : 1) * 0.13, ny = dx / (l ? l : 1) * 0.13;
    if (skidS[skidAt].n >= SKID_SET) { skidAt = (skidAt + 1) % SKID_SETS; skidS[skidAt].n = 0; }
    int k = skidAt, i0 = skidS[k].n++;
    SV *o = (SV *)((u32)&skidV[k][i0 * 6] | 0x40000000);
    if (!i0) skidS[k].lo = skidS[k].hi = v3(a[0], world_y(a[0], a[1]), a[1]);
    float ya = MAXV(world_y(a[0], a[1]), WATER_LEVEL * HS) + 0.035f, yb = MAXV(world_y(b[0], b[1]), WATER_LEVEL * HS) + 0.035f;
    u32 c = (u32)(clampd(0.3 * lv + 0.08, 0, 1) * (looseRoad ? 0.8 : 1.5) * 255) << 24 | 0x0a0808;
    SV q[4] = { { c, a[0] + nx, ya, a[1] + ny }, { c, a[0] - nx, ya, a[1] - ny }, { c, b[0] + nx, yb, b[1] + ny }, { c, b[0] - nx, yb, b[1] - ny } };
    static const u8 I[] = { 0, 2, 1, 1, 2, 3 };
    for (int i = 0; i < 6; i++) o[i] = q[I[i]];
    skidS[k].lo = v3(MINV(skidS[k].lo.x, b[0]), MINV(skidS[k].lo.y, yb), MINV(skidS[k].lo.z, b[1])); skidS[k].hi = v3(MAXV(skidS[k].hi.x, b[0]), MAXV(skidS[k].hi.y, yb), MAXV(skidS[k].hi.z, b[1]));
}
static void skid_draw(void) {
    set_flat_model(); tex_bind(0, 1); set_cull(false); blend(1);
    for (int i = 0; i < SKID_SETS; i++) {
        if (!skidS[i].n) continue;
        V3 c = vmul(vadd(skidS[i].lo, skidS[i].hi), 0.5);
        if (!in_frustum(&cam.f, c, vlen(vsub(skidS[i].hi, c)) + 0.3)) continue;
        sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, skidS[i].n * 6, 0, skidV[i]);
        stat.tris += skidS[i].n * 2; stat.draws++;
    }
    blend(0);
}
static void fx_clear(void) { nPuff = 0; for (int i = 0; i < SKID_SETS; i++) skidS[i].n = 0; }

// ── cars
enum { K_BODY, K_HUB, K_SPIN = 5, K_HULK = 9, K_TAIL, K_HEAD, K_BEA, K_TILT = 14, K_PIECE = 20 };
typedef struct { V3 at, v, axis, pos; double r, spin, age; M4 rot; int pi; bool active, burns, still; } Piece;
typedef struct {
    File f; Mesh m; const u16 *range, *show; // show: wheels for the showroom
    Pic tex[8];
    int id, nWheel, nPiece, nBea; bool van;
    double r, lamp[3], eye[2], tall, M, sc, pitch, roll, heave, vh, lastV, nx, nz, tail, spinA, steerA;
    V3 lo, hi; V3 hub[4]; M4 spin[4];
    M4 root, tilt, body; float wheelDrop; bool shown;
    Piece piece[20];
} Model;
static Model *models[12]; static int nModel;
typedef struct { Car *o; Model *m; } View;
static View views[10]; static int nView, nCarView;
static struct { V3 pos; double i; } flash;
static bool blinking(const Car *o) { const Car *c = o->isVan ? o->owner : o; return c->grace > 0 && !(c->stun > 0) && fmod(gtime, 0.16) < 0.06; }

static void pics_get(const File *f, const char *n, const char *data, Pic *o, int cap, bool fast) {
    int l; struct { u16 w, h; u32 at; } *t = file_get(f, n, &l);
    u8 *d = file_get(f, data, 0);
    for (int i = 0; i < l / 8 && i < cap; i++) o[i] = pic8(t[i].w, t[i].h, d + t[i].at, fast);
}
static void models_free(void) { sceGuSync(0, 0); for (int i = 0; i < nModel; i++) { file_free(&models[i]->f); free(models[i]); } nModel = 0; nView = nCarView = 0; }
static Model *model_get(int id, bool van) {
    for (int i = 0; i < nModel; i++) if (models[i]->id == id && models[i]->van == van) return models[i];
    if (nModel == COUNT(models)) { // the oldest one that nobody drives makes room
        int k = 0;
        for (bool used = true; used && k < nModel; k++) { used = false; for (int i = 0; i < nView; i++) used |= views[i].m == models[k]; if (!used) break; }
        if (k == nModel) die("Too many cars");
        sceGuSync(0, 0);
        file_free(&models[k]->f); free(models[k]);
        memmove(&models[k], &models[k + 1], (nModel - k - 1) * sizeof *models); nModel--;
    }
    Model *m = models[nModel++] = xalloc(sizeof *m);
    char k[40];
    sprintf(k, "data/%s%d%s.bin", id < nCarType ? "car" : "ai", id < nCarType ? id : id - nCarType, van ? ".van" : "");
    file_load(&m->f, k, 0, 0);
    m->id = id; m->van = van;
    m->m = mesh_get(&m->f, "m");
    m->range = file_get(&m->f, "range", 0); m->show = file_get(&m->f, "show", 0);
    pics_get(&m->f, "tx", "x", m->tex, COUNT(m->tex), false);
    float *d = file_get(&m->f, "info", 0);
    m->r = d[0]; for (int i = 0; i < 3; i++) m->lamp[i] = d[1 + i];
    m->eye[0] = d[4]; m->eye[1] = d[5]; m->tall = d[6]; m->nBea = (int)d[7]; m->nPiece = MINV((int)d[8], 20); m->nWheel = (int)d[9]; m->M = d[10]; m->sc = d[11];
    m->lo = v3(d[12], d[13], d[14]); m->hi = v3(d[15], d[16], d[17]);
    d += 18;
    for (int i = 0; i < 4; i++, d += 19) { m->hub[i] = v3(d[0], d[1], d[2]); memcpy(m->spin[i].m, d + 3, 64); }
    for (int i = 0; i < m->nPiece; i++, d += 4) { m->piece[i].at = v3(d[0], d[1], d[2]); m->piece[i].r = d[3]; }
    sceKernelDcacheWritebackAll();
    return m;
}
static void model_rest(Model *m) { m->pitch = m->roll = m->heave = m->vh = m->lastV = m->nx = m->nz = 0; for (int i = 0; i < m->nPiece; i++) m->piece[i].active = false; }
static void view_race_cars(void) {
    view_clear_wrecks();
    nView = 0;
    for (int i = 0; i < nAi; i++) { View v = { &ai[i], model_get(ai[i].model, false) }; views[nView++] = v; }
    if (nAi < 4) { View v = { &car, model_get(car.model, false) }; views[nView++] = v; }
    nCarView = nView;
    for (int i = 0; i < nCarView; i++) if (views[i].o->van) { View v = { views[i].o->van, model_get(views[i].o->model, true) }; views[nView++] = v; }
    for (int i = 0; i < nView; i++) model_rest(views[i].m);
}
static void set_tilt(Model *m, double nx, double nz) { M4 a = m4_rotz(nz), b = m4_rotx(-nx), s = m4_scale(m->M, m->M, m->M), r = m4_mul(&a, &b); r = m4_mul(&r, &s); m->tilt = m4_mul(&m->root, &r); }
static void pose_car(Car *o, Model *m, double dt) {
    double c = cos(o->angle), s = sin(o->angle), e = 0.85, clear = air_clearance(o);
#define HAT(x, z) terrain_height(x, z, o->pi)
    M4 t = m4_trans(o->col, altitude(o) * HS, o->row), r = m4_roty(-o->angle);
    m->root = m4_mul(&t, &r);
    m->shown = !blinking(o);
    double pitch, roll;
    if (clear > 0.35) { pitch = clampd(o->vertVel * 0.018, -0.3, 0.3); roll = m->nx * 0.6; }
    else {
        pitch = atan((HAT(o->col + c * e, o->row + s * e) - HAT(o->col - c * e, o->row - s * e)) * HS / (2 * e));
        roll = atan((HAT(o->col - s * 0.5, o->row + c * 0.5) - HAT(o->col + s * 0.5, o->row - c * 0.5)) * HS);
    }
    double k = 1 - exp(-dt * 16);
    m->nz += (pitch - m->nz) * k; m->nx += (roll - m->nx) * k;
    set_tilt(m, m->nx, m->nz);
    double acc = clampd((o->speed - m->lastV) / MAXV(dt, 0.004), -40, 40);
    m->lastV = o->speed;
    double lean = clampd(o->slipSigned * 0.012 + o->steer * MINV(1, o->speed / 14) * 0.045, -0.1, 0.1);
    m->pitch += (acc * 0.0017 - m->pitch) * MINV(1, dt * 9); m->roll += (lean - m->roll) * MINV(1, dt * 9);
    if (o->squash) { m->vh -= o->squash * 1.6; o->squash = 0; }
    m->vh += (-m->heave * 190 - m->vh * 15) * MINV(dt, 0.02);
    m->heave = clampd(m->heave + m->vh * MINV(dt, 0.02), -0.09, 0.07);
    double buzz = o->speed > 3 && fabs(o->w) > halfW ? sin(fmod(gtime * 61 + o->col, PI * 2)) * 0.012 : 0;
    M4 bt = m4_trans(0, m->heave + buzz, 0), bx = m4_rotx(m->roll), bz = m4_rotz(m->pitch), b = m4_mul(&bt, &bx);
    b = m4_mul(&b, &bz);
    m->body = m4_mul(&m->tilt, &b);
    o->wheelRot = fmod(o->wheelRot + o->speed / (m->r * m->M) * dt, PI * 200);
    m->spinA = o->wheelRot; m->steerA = -o->steer * 0.42; m->wheelDrop = clear > 0.35 ? 0.05f : 0;
    m->tail = o->braking > 0.1 ? 1 : look.lights || look.wet ? 0.35 : 0.08;
}
static void pose_van(Car *v, Model *m, double dt) {
    Car *o = v->owner;
    double c = cos(v->angle), s = sin(v->angle), y = altitude(v) * HS;
    M4 t = m4_trans(v->col, y, v->row), r = m4_roty(-v->angle);
    m->root = m4_mul(&t, &r);
    m->shown = !blinking(v);
#undef HAT
#define HAT(x, z) terrain_height(x, z, v->pi)
    double pitch = clampd(atan2(altitude(o) * HS - y, VAN_L), -0.9, 0.9), slope = v->airborne ? m->nx : atan((HAT(v->col - s * 0.6, v->row + c * 0.6) - HAT(v->col + s * 0.6, v->row - c * 0.6)) * HS / 1.2), k = 1 - exp(-dt * 16);
#undef HAT
    m->nz += (pitch - m->nz) * k; m->nx += (slope - m->nx) * k;
    m->roll += (clampd(v->slipSigned * 0.02, -0.17, 0.17) - m->roll) * (1 - exp(-dt * 7));
    set_tilt(m, m->nx, m->nz);
    M4 b = m4_rotx(m->roll);
    m->body = m4_mul(&m->tilt, &b);
    v->wheelRot = fmod(v->wheelRot + (v->vx * c + v->vy * s) / (0.33 * m->M) * dt, PI * 200);
    m->spinA = v->wheelRot; m->steerA = 0; m->wheelDrop = 0;
    m->tail = o->braking > 0.1 ? 1 : look.lights || look.wet ? 0.35 : 0.08;
}
static void model_group(Model *m, const Group *g) {
    u32 emi = 0;
    if (g->kind == K_TAIL) { int q = (int)(255 * m->tail); emi = (q / 7) << 16 | (q / 6) << 8 | q; }
    else if (g->kind == K_HEAD) emi = look.lights || look.wet ? 0xc0e8ff : 0x303030;
    else if (g->kind == K_BEA || g->kind == K_BEA + 1) { double p = fmod(gtime / 0.8 + (g->kind - K_BEA) * 0.5, 1); emi = p < 0.38 ? 0xff9040 : 0x401000; }
    else if (g->kind == K_HULK) { int q = 26 + (int)(14 * sin(fmod(gtime * 23, PI * 2))); emi = q / 3 << 8 | q; }
    sceGuModelColor(emi, 0xffffff, 0xffffff, g->kind == K_BODY && g->tex >= 0 ? 0x383838 : 0x101010);
    draw_group(&m->m, g, m->tex, 0, false);
}
static void lights_on(V3 up, V3 sun_, V3 dir) {
    ScePspFVector3 d = { dir.x, dir.y, dir.z }, u = { 0, 1, 0 };
    sceGuEnable(GU_ALPHA_TEST); sceGuAlphaFunc(GU_GREATER, 110, 0xff); // lettering with nothing around it
    sceGuEnable(GU_LIGHTING); sceGuEnable(GU_LIGHT0); sceGuEnable(GU_LIGHT1);
    sceGuLight(0, GU_DIRECTIONAL, GU_DIFFUSE_AND_SPECULAR, &d);
    sceGuLightColor(0, GU_DIFFUSE, bgr(sun_)); sceGuLightColor(0, GU_SPECULAR, bgr(sun_));
    sceGuLight(1, GU_DIRECTIONAL, GU_DIFFUSE, &u);
    sceGuLightColor(1, GU_DIFFUSE, bgr(vmul(up, 0.45)));
    sceGuAmbient(bgr(vmul(up, 0.62)));
    sceGuSpecular(12);
    sceGuLightMode(GU_SEPARATE_SPECULAR_COLOR);
    sceGuColorMaterial(GU_AMBIENT | GU_DIFFUSE);
}
static bool ghosting;
static void lights_off(void) { sceGuDisable(GU_LIGHTING); sceGuDisable(GU_ALPHA_TEST); }
static void draw_model(Model *m, int lod, bool wreck, bool show) {
    const u16 *r = m->range + lod * 10, *wh = show ? m->show : r + 2;
    M4 s = m4_scale(m->sc, m->sc, m->sc), a;
    if (wreck) { a = m4_mul(&m->tilt, &s); set_model(&a); for (int i = 0; i < m->range[21]; i++) model_group(m, &m->m.g[m->range[20] + i]); return; }
    M4 b = m4_mul(&m->body, &s), t = m4_mul(&m->tilt, &s);
    int was = -1;
    for (int i = 0; i < r[1]; i++) {
        const Group *g = &m->m.g[r[0] + i];
        int k = g->kind == K_TILT;
        if (k != was) { set_model(k ? &t : &b); was = k; }
        if (g->flags & 1 && ghosting) continue; // no glass
        if (g->flags & 1) { blend(1); sceGuDepthMask(GU_TRUE); sceGuDisable(GU_ALPHA_TEST); }
        model_group(m, g);
        if (g->flags & 1) { blend(0); sceGuDepthMask(GU_FALSE); sceGuEnable(GU_ALPHA_TEST); }
    }
    for (int i = 0; i < m->nWheel; i++) {
        M4 h = m4_trans(m->hub[i].x, m->hub[i].y - m->wheelDrop, m->hub[i].z);
        if (i < 2 && m->steerA) { a = m4_roty(m->steerA); h = m4_mul(&h, &a); }
        a = m4_mul(&m->tilt, &h); a = m4_mul(&a, &m->spin[i]);
        M4 z = m4_rotz(-m->spinA * (i & 1 ? -1 : 1));
        a = m4_mul(&a, &z);
        set_model(&a);
        for (int k = 0; k < wh[1 + i * 2]; k++) model_group(m, &m->m.g[wh[i * 2] + k]);
    }
}

// ── wrecks
static void view_clear_wrecks(void) { flash.i = 0; for (int i = 0; i < nView; i++) for (int k = 0; k < views[i].m->nPiece; k++) views[i].m->piece[k].active = false; }
static void view_blowup(Car *o) {
    double h = altitude(o);
    for (int i = 0; i < 26; i++) PUFF(.x = o->col + rndc(1.6), .y = h * HS + rnd01() * 0.6, .z = o->row + rndc(1.6), .vx = o->vx * 0.3 + rndc(13), .vy = 1 + rnd01() * 6, .vz = o->vy * 0.3 + rndc(13), .s = 0.6, .gs = 1.8 + rnd01() * 1.3, .a = 0.9, .life = 0.35 + rnd01() * 0.75, .c = { 10, 2.4 + rnd01() * 2.8, 0.45 }, .drag = 3.2);
    for (int i = 0; i < 18; i++) PUFF(.x = o->col + rndc(1.8), .y = h * HS + 0.4, .z = o->row + rndc(1.8), .vx = o->vx * 0.2 + rndc(6), .vy = 1.6 + rnd01() * 3.6, .vz = o->vy * 0.2 + rndc(6), .s = 0.6, .gs = 2.6 + rnd01() * 1.4, .a = 0.6, .life = 1.4 + rnd01() * 1.6, .c = { 0.035, 0.032, 0.03 }, .drag = 1.5);
    fx_sparks(o->col, o->row, h + 1, 36, o->vx, o->vy);
    flash.pos = v3(o->col, h * HS + 1.6, o->row);
    flash.i = 1;
    for (int i = 0; i < nView; i++) {
        if (views[i].o != o && views[i].o != o->van) continue;
        Car *c = views[i].o;
        Model *m = views[i].m;
        M4 w = m->tilt, rot = w;
        rot.m[12] = rot.m[13] = rot.m[14] = 0;
        for (int k = 0; k < 11; k++) if (k % 4 != 3) rot.m[k] /= (float)m->M;
        for (int k = 0; k < m->nPiece; k++) {
            Piece *p = &m->piece[k];
            p->pos = m4_pt(&w, p->at); p->rot = rot;
            double dx = p->pos.x - c->col, dz = p->pos.z - c->row, d = hypot(dx, dz), q = 2 + rnd01() * 4.5;
            if (!d) d = 1;
            p->v = v3(c->vx * 0.45 + dx / d * q + rndc(2), 3.5 + rnd01() * 5.5, c->vy * 0.45 + dz / d * q + rndc(2));
            p->axis = vnorm(v3(rndc(2), rndc(2), rndc(2)));
            p->spin = 5 + rnd01() * 11; p->age = 0; p->pi = c->pi; p->burns = rnd01() < 0.4; p->active = true; p->still = false;
        }
    }
}
static void update_wrecks(double dt) {
    for (int i = 0; i < nView; i++) {
        Model *m = views[i].m;
        for (int k = 0; k < m->nPiece; k++) {
            Piece *p = &m->piece[k];
            if (!p->active) continue;
            if ((p->age += dt) > 7) { p->active = false; continue; }
            if (p->still) continue;
            p->v.y -= 12 * dt;
            p->pos = vadd(p->pos, vmul(p->v, dt));
            M4 q = m4_axis(p->axis, p->spin * dt);
            p->rot = m4_mul(&q, &p->rot);
            p->pos.x = clampd(p->pos.x, 1, MAP_SIZE - 1); p->pos.z = clampd(p->pos.z, 1, MAP_SIZE - 1);
            p->pi = project_near(p->pos.x, p->pos.z, p->pi, 9, false).i;
            double fl = terrain_height(p->pos.x, p->pos.z, p->pi) * HS + p->r;
            if (p->pos.y < fl) {
                p->pos.y = fl;
                bool hard = p->v.y < -1.2;
                p->v = v3(p->v.x * 0.6, hard ? p->v.y * -0.38 : 0, p->v.z * 0.6);
                p->spin *= hard ? 0.6 : 0.3;
                if (!hard && hypot(p->v.x, p->v.z) < 0.4) p->still = true;
            }
            if (p->burns && p->age < 1.6 && rnd01() < dt * 14) fx_burn(p->pos.x, p->pos.z, p->pos.y / HS, rnd01() < 0.5);
        }
    }
    flash.i *= exp(-dt * 7);
}
static bool can_wreck(void) { return opt.weapons || opt.pits; }
static void draw_cars(void) {
    lights_on(light.up, light.sun, light.dir);
    for (int i = 0; i < nView; i++) {
        Model *m = views[i].m;
        Car *o = views[i].o;
        V3 p = v3(m->root.m[12], m->root.m[13] + 0.5f, m->root.m[14]);
        bool dead = wreck_of(o) > 0 && can_wreck();
        if (m->shown && in_frustum(&cam.f, p, 2.2) && !(camMode == 2 && o == &car && gameState != S_TITLE && !dead)) {
            double px = 2 * m->M / (cam_depth(p) * tan(cam.fov * PI / 360)) * SH / 2;
            draw_model(m, px > (o == &car ? 24 : 46 / detail) ? 0 : 1, dead, false);
        }
        if (can_wreck()) for (int k = 0; k < m->nPiece; k++) {
            Piece *q = &m->piece[k];
            if (!q->active || !in_frustum(&cam.f, q->pos, 0.8)) continue;
            double k2 = 4 * m->M * (q->age > 6 ? 7 - q->age : 1);
            M4 t = m4_trans(q->pos.x, q->pos.y, q->pos.z), s = m4_scale(k2, k2, k2), a = m4_mul(&t, &q->rot);
            a = m4_mul(&a, &s);
            set_model(&a);
            for (int j = 0; j < m->range[23 + k * 2]; j++) model_group(m, &m->m.g[m->range[22 + k * 2] + j]);
        }
    }
    lights_off();
}
// The ghost: first only its depth, so you never see the seats through the doors, then half see-through
static Model ghostM; static bool ghostShown;
static void view_ghost(int k) { ghostShown = false; ghostM.id = -1; if (k >= 0) { ghostM = *model_get(k, false); model_rest(&ghostM); memset(&ghostCar, 0, sizeof ghostCar); } }
static void pose_ghost(double dt) { if ((ghostShown = ghostM.id >= 0 && place_ghost())) pose_car(&ghostCar, &ghostM, dt); }
static void draw_ghost(void) {
    if (!ghostShown) return;
    V3 p = v3(ghostM.root.m[12], ghostM.root.m[13] + 0.5f, ghostM.root.m[14]);
    double k = 0.6 * lerpd(camMode == 2 ? 0.05 : 0.3, 1, smoothd(1, 4.5, hypot(ghostCar.col - car.col, ghostCar.row - car.row))); // fades when it drives through you
    if (!in_frustum(&cam.f, p, 2.2)) return;
    int q = (int)(255 * k), lod = 2 * ghostM.M / (cam_depth(p) * tan(cam.fov * PI / 360)) * SH / 2 > 46 / detail ? 0 : 1;
    lights_on(vadd(light.up, v3(0.35, 0.45, 0.6)), light.sun, light.dir);
    ghosting = true;
    sceGuPixelMask(0xffffffff);
    draw_model(&ghostM, lod, false, false);
    sceGuPixelMask(0);
    sceGuEnable(GU_BLEND); sceGuDisable(GU_DITHER); sceGuBlendFunc(GU_ADD, GU_FIX, GU_FIX, q * 0x010101, (255 - q) * 0x010101);
    draw_model(&ghostM, lod, false, false);
    blend(0);
    ghosting = false;
    lights_off();
}
// Faint stripes of air, streaming from the car in front past the one behind
#define AIRN 22
static void draw_air(double dt) {
    static struct { float l, h, u, v, len, k; } seed[AIRN * 4]; static bool made;
    if (!made) { made = true; for (int i = 0; i < AIRN * 4; i++) { double t = rnd01() * PI, g = 0.92 + rnd01() * 0.35; seed[i].l = cos(t) * 0.78 * g; seed[i].h = 0.16 + sin(t) * 0.86 * g; seed[i].u = rnd01(); seed[i].v = 0.75 + rnd01() * 0.5; seed[i].len = 0.8 + rnd01() * 1.5; seed[i].k = 0.5 + rnd01() * 0.5; } }
    Car *f[5];
    int nf = gameState == S_RACING || gameState == S_PAUSED ? racers(f) : on_road(f), n = 0;
    SV *v = 0;
    for (int c = 0; c < nf && c < 4; c++) {
        Car *o = f[c], *t = o->lastTow;
        if (!t || o->wake < 0.03 || !in_frustum(&cam.f, v3(o->col, altitude(o) * HS, o->row), 8)) continue;
        Car *tail = t->van ? t->van : t;
        double end = o->van ? 6 : 2.6, ax = tail->col - cos(tail->angle) * 1.2, az = tail->row - sin(tail->angle) * 1.2, ay = altitude(tail) * HS, bx = o->col - cos(o->angle) * end, bz = o->row - sin(o->angle) * end, by = altitude(o) * HS;
        double L = hypot(bx - ax, bz - az), nx = -(bz - az) / L, nz = (bx - ax) / L;
        if (L < 2 || L > 26) continue;
        if (!v) v = sceGuGetMemory(AIRN * 4 * 4 * sizeof(SV));
        for (int i = c * AIRN; i < (c + 1) * AIRN; i++) {
            seed[i].u += dt * seed[i].v * 17 / L;
            if (seed[i].u > 1) seed[i].u -= (int)seed[i].u;
            double u0 = seed[i].u, u1 = MINV(1, u0 + seed[i].len / L), k = 0.6 * seed[i].k * o->wake * MINV(1, u0 * 7) * MINV(1, (1 - u0) * 5) * (o == &car || t == &car ? 1 : 0.7);
            SV q[3];
            for (int e = 0; e < 3; e++) { // clear at both ends; the wake opens a little towards the back
                double u = lerpd(u0, u1, e * 0.5), w = seed[i].l * (0.82 + 0.3 * u);
                SV p = { (e == 1 ? (u32)(255 * clampd(k, 0, 1)) << 24 : 0) | 0xf2e0d1, lerpd(ax, bx, u) + nx * w, lerpd(ay, by, u) + seed[i].h * (0.9 + 0.2 * u), lerpd(az, bz, u) + nz * w };
                q[e] = p;
            }
            v[n++] = q[0]; v[n++] = q[1]; v[n++] = q[1]; v[n++] = q[2];
        }
    }
    if (!n) return;
    M4 id = m4_id();
    set_model(&id); tex_bind(0, 1); blend(1);
    sceGuDrawArray(GU_LINES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, n, 0, v);
    stat.draws++;
    blend(0);
}
static void draw_shadows(void) {
    if (!nView) return;
    enum { SEG = 5 }; // pieces along the car, so the shadow bends with the road
    FV *v = sceGuGetMemory(nView * (SEG * 6) * sizeof(FV));
    int n = 0;
    double sx = -light.dir.x / MAXV(0.35, light.dir.y), sz = -light.dir.z / MAXV(0.35, light.dir.y);
    for (int i = 0; i < nView; i++) {
        Car *o = views[i].o; Model *m = views[i].m;
        if (!m->shown || !in_frustum(&cam.f, v3(o->col, ground_at(o) * HS, o->row), 2)) continue;
        double c = cos(o->angle), s = sin(o->angle), up = 0.28 + air_clearance(o) * HS, x = o->col + sx * up, z = o->row + sz * up, hl = (m->hi.x - m->lo.x) / 2 * m->M * 1.25, hw = (m->hi.z - m->lo.z) / 2 * m->M * 1.35, mid = (m->hi.x + m->lo.x) / 2 * m->M;
        u32 cl = (u32)(clampd(205 - up * 60, 40, 200)) << 24;
        FV q[SEG + 1][2];
        for (int e = 0; e <= SEG; e++) for (int k = 0; k < 2; k++) {
            double a = mid + (e * (2.f / SEG) - 1) * hl, b = (k * 2 - 1) * hw, px = x + c * a - s * b, pz = z + s * a + c * b;
            FV w = { 256 + e * 15872 / SEG, k ? 16128 : 256, cl, px, terrain_height(px, pz, o->pi) * HS + 0.045f, pz };
            q[e][k] = w;
        }
        for (int e = 0; e < SEG; e++) { v[n++] = q[e][0]; v[n++] = q[e + 1][0]; v[n++] = q[e + 1][1]; v[n++] = q[e][0]; v[n++] = q[e + 1][1]; v[n++] = q[e][1]; }
    }
    if (!n) return;
    set_flat_model(); tex_bind(&fxPic, 1); set_cull(false); blend(1);
    sceGuDrawArray(GU_TRIANGLES, FV_TYPE, n, 0, v);
    stat.tris += n / 3; stat.draws++;
    blend(0);
}
// Light beams make the road up to three times as bright
static void draw_beams(void) {
    if (!look.lights) return;
    enum { R = 8, C = 9 };
    set_flat_model(); tex_bind(&fxPic, 1); set_cull(false);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_DST_COLOR, GU_FIX, 0, 0xffffff);
    for (int i = 0; i < nCarView; i++) {
        Car *o = views[i].o;
        if (o->wreck > 0 || !views[i].m->shown) continue;
        double c = cos(o->angle), s = sin(o->angle);
        if (!in_frustum(&cam.f, v3(o->col + c * 8, ground_at(o) * HS, o->row + s * 8), 10)) continue;
        FV g[R][C], *v = sceGuGetMemory((R - 1) * (C - 1) * 6 * sizeof(FV));
        int n = 0;
        double deck[R]; // a bridge can be arched, and starts some way ahead
        int way = pathT[o->pi][0] * c + pathT[o->pi][1] * s > 0 ? 1 : -1;
        bool on = o->deck;
        for (int k = 1; k < 5; k++) on |= deckAt[imod(o->pi + way * (int)(k * 4.5f / pathStep), pathCount)];
        for (int y = 0; on && y < R; y++) { double f = (double)y / (R - 1), a = 1 + f * f * 9 + f * 8; deck[y] = terrain_height(o->col + c * a, o->row + s * a, imod(o->pi + (int)(a / pathStep) * way, pathCount)); }
        for (int y = 0; y < R; y++) for (int x = 0; x < C; x++) {
            double f = (double)y / (R - 1), a = 1 + f * f * 9 + f * 8, w = (0.9 + a * 0.24) * (x / (C - 1.f) * 2 - 1), px = o->col + c * a - s * w, pz = o->row + s * a + c * w;
            FV q = { 16384 + 256 + x * 15872 / (C - 1), 16384 + 256 + y * 15872 / (R - 1), 0xffb0e0ff, px, (on ? deck[y] : MAXV(raw_height(px, pz), WATER_LEVEL)) * HS + 0.09f, pz };
            // blending multiplies by the colour alone, so the beam's shape goes in the colour
            double e = (1 - smoothd(0.2, 1, fabs(x / (C - 1.f) * 2 - 1))) * smoothd(0, 0.16, f) * (1 - smoothd(0.1, 1, f)) * 0.8;
            int k = (int)(255 * e);
            q.c = 0xff000000 | (k * 190 / 255) << 16 | (k * 230 / 255) << 8 | k;
            q.u = q.v = 0; q.v = 16384 + 8192; q.u = 8192; // the solid middle of the dot
            g[y][x] = q;
        }
        for (int y = 0; y + 1 < R; y++) for (int x = 0; x + 1 < C; x++) { v[n++] = g[y][x]; v[n++] = g[y][x + 1]; v[n++] = g[y + 1][x + 1]; v[n++] = g[y][x]; v[n++] = g[y + 1][x + 1]; v[n++] = g[y + 1][x]; }
        for (int k = 0; k < 2; k++) sceGuDrawArray(GU_TRIANGLES, FV_TYPE, n, 0, v);
        stat.tris += n; stat.draws++;
    }
    blend(0);
}

// ── missiles and mines
static File weaponF; static Mesh weaponM; static const u16 *weaponR;
static void draw_weapons(void) {
    if (!nShot && !nMine) return;
    lights_on(light.up, light.sun, light.dir);
    sceGuModelColor(0, 0xffffff, 0xffffff, 0x404040);
    for (int i = 0; i < nShot + nMine; i++) {
        bool mine = i >= nShot;
        Shot *m = &shots[i]; Mine *q = &mines[i - nShot];
        V3 p = mine ? v3(q->col, q->y * HS + 0.02, q->row) : v3(m->col, m->y * HS, m->row);
        if (!in_frustum(&cam.f, p, 0.8)) continue;
        int k = mine ? 3 : m->kind == W_HOMING ? 1 : m->kind == W_ORBIT ? 2 : 0;
        M4 t = m4_trans(p.x, p.y, p.z), r = m4_roty(mine ? 0 : -m->angle), s = m4_scale(2, 2, 2), a = m4_mul(&t, &r);
        a = m4_mul(&a, &s);
        set_model(&a);
        for (int j = 0; j < weaponR[k * 2 + 1]; j++) {
            const Group *g = &weaponM.g[weaponR[k * 2] + j];
            if (g->kind) { if (mine && fmod(gtime, 0.7) > 0.35) sceGuModelColor(0, 0x404040, 0x404040, 0); else sceGuModelColor(0x3060ff, 0xffffff, 0xffffff, 0); }
            draw_group(&weaponM, g, 0, 0, false);
            if (g->kind) sceGuModelColor(0, 0xffffff, 0xffffff, 0x404040);
        }
    }
    lights_off();
}

// ── the track's scenery
typedef struct { float c[3], r; struct { u32 v, i, n, f; } lod[2]; u32 x, fine; } Tile;
typedef struct { float c[3], r, sc; u16 hi, nHi, lo, nLo, fade, nFade; } PropTile;
typedef struct { float p[3], s; i32 k; } TreeAt;
typedef struct { float c[3], r; u16 first, n; u32 far_; } TreeCell;
typedef struct { float r, h0, h1, cy; float pic, x[3]; } TreeKind;
static u8 *groundFine;
static struct {
    Tile *tile; u8 *gv, *gi; Pic gp[100], gpLow[100];
    PropTile *pt; Mesh prop; Pic px[12];
    Mesh outer; Pic outerP, sky, treeP;
    TreeAt *tree; TreeCell *tc; int nTc; TreeKind *tk;
    Mesh flag, train; float (*flagP)[3]; int nFlagP; float (*lamp)[5]; int nLamp;
    struct { float c[3]; u16 a, n; } *wagon; int nWagon;
    Mesh city; u16 *cityR; Pic cityP;
} sc;
static void track_free(void) { sceGuSync(0, 0); file_free(&trackF); free(groundFine); groundFine = 0; }
static void scenery_load(void) {
    int n;
    File *f = &trackF;
    vram_at = vram_keep;
    sc.tile = file_get(f, "ground.t", 0); sc.gv = file_get(f, "ground.v", 0); sc.gi = file_get(f, "ground.i", 0);
    u8 *x = file_get(f, "ground.x", 0);
    for (int i = 0; i < 100; i++) {
        bool fine = groundFine && sc.tile[i].fine != 0xffffffff;
        Pic p = { GU_PSM_DXT1, fine ? 5 : 4, fine ? 512 : 256, fine ? 512 : 256, x + sc.tile[i].x, fine ? groundFine + sc.tile[i].fine : 0, 0 };
        sc.gp[i] = p;
        Pic low = { GU_PSM_DXT1, 4, 256, 256, x + sc.tile[i].x, 0, 0 }; sc.gpLow[i] = low;
    }
    sc.pt = file_get(f, "props.t", 0); sc.prop = mesh_get(f, "props");
    sc.treeP = pic8(512, 512, file_get(f, "trees.x", 0), true);
    pics_get(f, "props.tx", "props.x", sc.px, COUNT(sc.px), true);
    sc.outer = mesh_get(f, "outer");
    Pic o = { GU_PSM_DXT1, 5, 512, 512, file_get(f, "outer.x", 0), 0, 0 }; sc.outerP = o;
    Pic s = { GU_PSM_DXT1, 1, 512, 128, file_get(f, "sky", 0), 0, 0 }; sc.sky = s;
    sc.tree = file_get(f, "trees", 0); sc.tc = file_get(f, "trees.c", &n); sc.nTc = n / sizeof(TreeCell); sc.tk = file_get(f, "trees.k", 0);
    sc.flag = mesh_get(f, "flag"); sc.flagP = file_get(f, "flag.p", &n); sc.nFlagP = n / 12;
    sc.lamp = file_get(f, "lamps", &n); sc.nLamp = n / 20;
    memset(&sc.city, 0, sizeof sc.city);
    if (look.stars && file_has(f, "city.r")) { sc.city = mesh_get(f, "city"); sc.cityR = file_get(f, "city.r", 0); sc.cityP = pic8(64, 64, file_get(f, "city.x", 0), true); }
    sc.train = mesh_get(f, "train"); sc.wagon = file_get(f, "train.t", &n); sc.nWagon = n / 16;
    sceKernelDcacheWritebackAll();
}
static double fade = 1;
// ── the pit crew: every pose is a small shape of its own, in four teams' colours
typedef struct { u16 c; short p[3]; } CrewV;
static File crewF; static Mesh crewM; static CrewV *crewV[4]; static int crewAt[40]; static u32 crewC[4];
static void crew_load(void) {
    int n = 0;
    file_load(&crewF, "data/crew.bin", 0, 0);
    crewM = mesh_get(&crewF, "m");
    for (int i = 0; i < crewM.n; i++) { crewAt[i] = n; n += crewM.g[i].nv; }
    for (int b = 0; b < 4; b++) { crewV[b] = memalign(64, n * sizeof(CrewV)); if (!crewV[b]) die("Out of memory for the pit crew"); crewC[b] = 0; }
}
static void crew_dress(void) { // the white cloth takes the colour of the car. Their light is worked out here once: 24 figures lit by the chip cost a real PSP too much
    static const u32 IDLE[4] = { 0x2f6fd0, 0x2fa04a, 0xd08a2f, 0xc83a3a };
    if (!pit.on || !opt.pits) return;
    for (int b = 0; b < 4; b++) {
        u32 c = b < nAi ? ai[b].color : b == nAi ? car.color : IDLE[b], key = (c & 0xffffff) | (level + 1) << 24;
        if (key == crewC[b]) continue;
        crewC[b] = key;
        for (int i = 0; i < crewM.n; i++) {
            const Group *g = &crewM.g[i];
            for (int k = 0; k < g->nv; k++) {
                const u8 *q = crewM.v + g->v + k * g->stride;
                const signed char *nr = (const signed char *)q + 2;
                CrewV *o = &crewV[b][crewAt[i] + k];
                u16 was = *(const u16 *)q;
                float r = (was & 31) / 31.f, gr = (was >> 5 & 63) / 63.f, bl = (was >> 11) / 31.f, x = nr[0] / 127.f, y = nr[1] / 127.f;
                if (was == 0xffff) { r = (c >> 16 & 255) / 255.f; gr = (c >> 8 & 255) / 255.f; bl = (c & 255) / 255.f; }
                float u = 0.62f + 0.45f * MAXV(0, y), s = MAXV(0, y) * light.dir.y + (1 - fabs(y)) * 0.28f + 0.12f * x;
                r = clampd(r * (light.up.x * u + light.sun.x * s), 0, 1); gr = clampd(gr * (light.up.y * u + light.sun.y * s), 0, 1); bl = clampd(bl * (light.up.z * u + light.sun.z * s), 0, 1);
                o->c = (u16)((int)(r * 31 + 0.5f) | (int)(gr * 63 + 0.5f) << 5 | (int)(bl * 31 + 0.5f) << 11);
                memcpy(o->p, q + 6, 6);
            }
        }
    }
    sceKernelDcacheWritebackAll();
}
static void draw_crew(void) {
    if (!crew_here() || trying == 1) return;
    double p[2];
    pit_point(PIT_LEN / 2, wallDist + PIT.stall, p);
    V3 mid = v3(p[0], world_y(p[0], p[1]) + 1, p[1]);
    if (vlen(vsub(mid, cam.pos)) > 150 || !in_frustum(&cam.f, mid, 22)) return;
    tex_bind(0, 1); set_cull(true);
    double f = 1 / tan(cam.fov * PI / 360) * SH / 2;
    for (int i = 0; i < 24; i++) {
        const Man *m = &crew[i];
        V3 at = v3(m->x, m->y + 0.7f, m->z);
        if (!in_frustum(&cam.f, at, 1.2)) continue;
        int fuel = m->role == 5, top = !m->role, k = top ? 1 : fuel ? 11 : 0;
        if (m->st == M_RUN) k = top ? 4 : fuel ? 12 : m->step < PI ? 2 : 3;
        else if (m->st == M_WORK) k = top ? 7 : fuel ? 6 : 5;
        else if (m->st == M_FLY) k = 8; else if (m->st == M_PERCH) k = 9; else if (m->st == M_HOP) k = 2; else if (m->st == M_DOWN) k = m->t < 1.2f ? 10 : 0;
        double d = cam_depth(at), px = 1.3f / MAXV(0.3f, d) * f;
        if (px < 3) continue;
        const Group *g = &crewM.g[k * 2 + (px < 44 / detail)];
        M4 t = m4_trans(m->x, m->y, m->z), r = m4_roty(-m->a), a = m4_mul(&t, &r), s = m4_scale(4, 4, 4);
        if (m->st == M_FLY) { M4 u = m4_trans(0, 0.45, 0), z = m4_rotz(m->turn), w = m4_trans(0, -0.45, 0); a = m4_mul(&a, &u); a = m4_mul(&a, &z); a = m4_mul(&a, &w); }
        else if (m->st == M_RUN) a.m[13] += 0.04f * fabs(sin(m->step));
        a = m4_mul(&a, &s);
        set_model(&a);
        sceGuDrawArray(g->flags & 2 ? GU_TRIANGLE_STRIP : GU_TRIANGLES, GU_COLOR_5650 | GU_VERTEX_16BIT | GU_INDEX_16BIT | GU_TRANSFORM_3D, g->n, (u8 *)crewM.i + g->i, crewV[m->box] + crewAt[g - crewM.g]);
        stat.tris += g->flags & 2 ? g->n - 2 : g->n / 3; stat.draws++;
    }
    // an arrow over your own box while you look for it
    if (pitting() && !race.finished && pit_ds(car.s) < box_ds(car.box) + 1 && !(in_lane(&car) && in_box(&car)) && (in_lane(&car) || MINV(MINV(car.fuel, car.tyres), car.armour) < 45)) {
        static const signed char Q[5][3] = { { 0, -4, 0 }, { 3, 4, 3 }, { -3, 4, 3 }, { -3, 4, -3 }, { 3, 4, -3 } };
        static const u8 I[18] = { 0, 1, 2, 0, 2, 3, 0, 3, 4, 0, 4, 1, 1, 2, 3, 1, 3, 4 };
        static const u32 C[6] = { 0xff2eb2ff, 0xff1890e0, 0xff1070b8, 0xff1890e0, 0xff60ccff, 0xff60ccff };
        SV *v = sceGuGetMemory(18 * sizeof(SV));
        pit_point(box_ds(car.box), wallDist + PIT.stall, p);
        double y = world_y(p[0], p[1]) + 2.5 + sin(fmod(gtime * 5, PI * 2)) * 0.25, c = cos(fmod(gtime * 2.5, PI * 2)), s = sin(fmod(gtime * 2.5, PI * 2));
        for (int i = 0; i < 18; i++) { const signed char *q = Q[I[i]]; SV w = { C[i / 3], p[0] + (q[0] * c - q[2] * s) * 0.13f, y + q[1] * 0.13f, p[1] + (q[0] * s + q[2] * c) * 0.13f }; v[i] = w; }
        M4 id = m4_id();
        set_model(&id); tex_bind(0, 1); set_cull(false);
        sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 18, 0, v);
        stat.tris += 6; stat.draws++;
    }
}
static bool near_edge(V3 c, double r) { return far_view() && cam_depth(c) - r < 1.6f; } // the high camera never comes that close
// The sharp ground is what costs a real PSP the most: 4 to 6 ms of the 16 when it fills the picture. From high up nobody
// can tell it from the plain one, so it is only there right in front of the lower cameras, and the first to go when time is short
static bool sharp = true;
static void draw_ground(void) {
    if (detail < 0.6f) sharp = false; else if (detail > 0.9f) sharp = true;
    set_cull(true);
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);
    for (int i = 0; i < 100; i++) {
        Tile *t = &sc.tile[i];
        V3 c = v3(t->c[0], t->c[1], t->c[2]);
        if (!in_frustum(&cam.f, c, t->r)) continue;
        double d = vlen(vsub(c, cam.pos)) * tan(cam.fov * PI / 360) / 0.36f;
        int l = d > 74 * detail;
        M4 m = m4_scale(32, 32, 32);
        m.m[12] = c.x; m.m[13] = c.y; m.m[14] = c.z;
        set_model(&m);
        tex_bind(sharp && trying != 2 && far_view() && vlen(vsub(c, cam.pos)) < 24 ? &sc.gp[i] : &sc.gpLow[i], 1);
        const u8 *v = sc.gv + t->lod[l].v; const u16 *ix = (u16 *)(sc.gi + t->lod[l].i);
        int type = GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_INDEX_16BIT | GU_TRANSFORM_3D;
        if (near_edge(c, t->r)) clip_draw(v, ix, t->lod[l].n, t->lod[l].f >> 1, 10, t->lod[l].f & 1, -1, 4, type, &m);
        else sceGuDrawArray(t->lod[l].f & 1 ? GU_TRIANGLE_STRIP : GU_TRIANGLES, type, t->lod[l].n, ix, v);
        stat.tris += t->lod[l].f & 1 ? t->lod[l].n : t->lod[l].n / 3; stat.draws++;
    }
    sceGuTexWrap(GU_REPEAT, GU_REPEAT);
}
static void prop_groups(const PropTile *t, int a, int n, const M4 *m, bool close) { for (int i = 0; i < n; i++) draw_group(&sc.prop, &sc.prop.g[a + i], sc.px, m, close); (void)t; }
static void draw_props(int pass) { // 1: only the parts that can fade
    if (pass && fade < 0.98) { sceGuEnable(GU_BLEND); u32 k = (u32)(fade * 255) * 0x010101; sceGuBlendFunc(GU_ADD, GU_FIX, GU_FIX, k, 0xffffff - k); }
    for (int i = 0; i < 100; i++) {
        PropTile *t = &sc.pt[i];
        if (!(pass ? t->nFade : t->nHi)) continue;
        V3 c = v3(t->c[0], t->c[1], t->c[2]);
        if (!in_frustum(&cam.f, c, t->r)) continue;
        M4 m = m4_scale(t->sc, t->sc, t->sc);
        m.m[12] = c.x; m.m[13] = c.y; m.m[14] = c.z;
        set_model(&m);
        bool close = near_edge(c, t->r);
        double d = (vlen(vsub(c, cam.pos)) - (far_view() ? MINV(t->r, 14) : 0)) * tan(cam.fov * PI / 360) / 0.36f;
        if (pass) prop_groups(t, t->fade, t->nFade, &m, close);
        else if (trying != 3 && d < (far_view() ? 26 : 62) * detail) prop_groups(t, t->hi, t->nHi, &m, close);
        else prop_groups(t, t->lo, t->nLo, &m, close);
    }
    if (pass) blend(0);
}
static void draw_outer(void) {
    V3 g = vsub(cam.pos, vmul(cam.back, cam.pos.y / MAXV(0.2, cam.back.y))); // where the camera looks at the ground
    if (!far_view() && g.x > 32 && g.x < 168 && g.z > 32 && g.z < 168) return;
    M4 m = m4_scale(1024, 1024, 1024);
    m.m[12] = m.m[14] = 100;
    set_model(&m);
    for (int i = 0; i < sc.outer.n; i++) {
        double sx = i & 1 ? 1 : -1, sz = i & 2 ? 1 : -1;
        bool on = false;
        for (int k = 0; k < 9 && !on; k++) { double a = (k / 3) * 45 + 10, d = k % 3 * 160 + 130, x = cos(a * PI / 180), z = sin(a * PI / 180); on = in_frustum(&cam.f, v3(100 + sx * x * d, 5, 100 + sz * z * d), 110); }
        if (on) draw_group(&sc.outer, &sc.outer.g[i], &sc.outerP, &m, true);
    }
}
static void draw_city(void) { // houses beyond the map, in eight directions
    if (!sc.city.n || !far_view()) return;
    M4 m = m4_scale(1024, 1024, 1024);
    m.m[12] = m.m[14] = 100;
    set_model(&m);
    for (int i = 0; i < 8; i++) {
        double a = (i - 3.5) * PI / 4;
        bool on = false;
        for (int k = 0; k < 6 && !on; k++) { double b = a + (k % 3 - 1) * 0.3, r = k < 3 ? 190 : 340; on = in_frustum(&cam.f, v3(100 + cos(b) * r, 25, 100 + sin(b) * r), 75); }
        if (on) for (int j = 0; j < sc.cityR[i * 2 + 1]; j++) draw_group(&sc.city, &sc.city.g[sc.cityR[i * 2] + j], &sc.cityP, &m, false); // small and far away: nothing to cut
    }
}
static void draw_stars(void) { // and the moon, where the sun would be
    enum { N = 170 };
    static float at[N][3]; static u32 cl[N]; static bool made;
    if (!made) {
        made = true;
        u32 r = 7;
        for (int i = 0; i < N; i++) {
#define R01 ((r = r * 1664525u + 1013904223u) >> 8) / 16777216.f
            float a = R01 * PI * 2, e = asin(0.1f + 0.85f * R01), k = R01;
            k = 0.3f + 0.7f * k * k;
            at[i][0] = cos(e) * cos(a); at[i][1] = sin(e); at[i][2] = cos(e) * sin(a);
            cl[i] = 0xff000000 | (u32)(255 * k) << 16 | (u32)(235 * k) << 8 | (u32)(220 * k);
        }
    }
    double R = cam.far_ * 0.85;
    SV *v = sceGuGetMemory(N * sizeof(SV));
    for (int i = 0; i < N; i++) { SV q = { cl[i], cam.pos.x + at[i][0] * R, cam.pos.y + at[i][1] * R, cam.pos.z + at[i][2] * R }; v[i] = q; }
    tex_bind(0, 1);
    sceGuDrawArray(GU_POINTS, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, N, 0, v);
    FV *o = sceGuGetMemory(4 * sizeof(FV));
    V3 p = vadd(cam.pos, vmul(vnorm(look.sunDir), R));
    tex_bind(&fxPic, 1); blend(1);
    sprite(o, FX_SMOKE, p, R * 0.11, 0x30f0d8c0);
    sprite(o + 2, FX_DOT, p, R * 0.034, 0xfff4f0e8);
    sceGuDrawArray(GU_SPRITES, FV_TYPE, 4, 0, o);
    blend(0);
    stat.draws += 2;
}
static void draw_snow(void) { // flakes in a box that travels with the camera
    if (!look.snow) return;
    enum { N = 90 };
    static const float B[3] = { 26, 15, 26 };
    bool fv = far_view();
    V3 c = fv ? vsub(cam.pos, vmul(cam.back, 12)) : vsub(cam.pos, vmul(cam.back, 16));
    float cc[3] = { c.x, c.y, c.z }, t = gtime;
    FV *v = sceGuGetMemory(N * 2 * sizeof(FV)), *o = v;
    u32 r = 77;
    for (int i = 0; i < N; i++) {
        float q[3], k = R01;
        for (int a = 0; a < 3; a++) {
            float s = R01 * B[a] + (a == 1 ? -t * (1.7f + k) : t * (a ? 0.8f : 2.2f) + 0.5f * sin(t * 1.3f + k * 20)), d = (s - cc[a]) / B[a];
            q[a] = cc[a] + (d - floor(d) - 0.5f) * B[a];
        }
        sprite(o, FX_DOT, v3(q[0], q[1], q[2]), 0.03f + 0.025f * k, 0xc0fff8f4);
        o += 2;
    }
    M4 id = m4_id();
    set_model(&id); tex_bind(&fxPic, 1); set_cull(false); blend(1);
    sceGuDrawArray(GU_SPRITES, FV_TYPE, N * 2, 0, v);
    blend(0);
    stat.tris += N * 2; stat.draws++;
}
static void draw_sky(void) {
    if (!far_view()) return;
    enum { N = 24 };
    static const float V[] = { -1, 0, 0.12f, 0.3f, 0.6f, 1 };
    typedef struct { float u, v; u32 c; float x, y, z; } W;
    W *v = sceGuGetMemory(5 * (N + 1) * 2 * sizeof(W)), *o = v;
    u32 fog = bgr(light.fog);
    double R = cam.far_ * 0.9;
    for (int r = 0; r < 5; r++) for (int i = 0; i <= N; i++) for (int k = 1; k >= 0; k--) {
        float q = V[r + k], e = q < 0 ? -0.12f : q * sqrt(q) * PI / 2, a = (float)i / N * PI * 2;
        W w = { (float)i / N, MAXV(q, 0.004f), r ? 0xffffffff : fog, cam.pos.x + cos(e) * cos(a) * R, cam.pos.y + sin(e) * R, cam.pos.z + cos(e) * sin(a) * R };
        *o++ = w;
    }
    M4 id = m4_id();
    set_model(&id); set_cull(false); sceGuDisable(GU_FOG); sceGuDepthMask(GU_TRUE);
    for (int r = 0; r < 5; r++) {
        if (!r) tex_bind(0, 1); else { tex_bind(&sc.sky, 1); sceGuTexWrap(GU_REPEAT, GU_CLAMP); }
        sceGuDrawArray(GU_TRIANGLE_STRIP, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, (N + 1) * 2, 0, v + r * (N + 1) * 2);
    }
    sceGuTexWrap(GU_REPEAT, GU_REPEAT);
    if (look.stars) draw_stars();
    sceGuDepthMask(GU_FALSE); sceGuEnable(GU_FOG);
    stat.tris += 240; stat.draws += 5;
}
// Trees are pictures that face the camera. The ones that hide the car turn see-through
static void draw_trees(void) {
    static FV hid[128];
    int nHid = 0;
    Car *f = demo_focus();
    V3 P = v3(0, 0, 0);
    double pd = 0, px = 0, py = 0;
    bool hide = f && camMode != 2;
    if (hide) { P = v3(f->col, altitude(f) * HS + 0.4, f->row); V3 q = vsub(P, cam.pos); pd = -vdot(cam.back, q); px = vdot(cam.right, q); py = vdot(cam.up, q); }
    M4 id = m4_id();
    set_model(&id); tex_bind(&sc.treeP, 1); set_cull(false);
    sceGuEnable(GU_ALPHA_TEST); sceGuAlphaFunc(GU_GREATER, 110, 0xff);
    bool fv = far_view();
    for (int c = 0; c < sc.nTc; c++) {
        TreeCell *t = &sc.tc[c];
        V3 ct = v3(t->c[0], t->c[1], t->c[2]);
        double cd = vlen(vsub(ct, cam.pos));
        if (cd > (t->far_ ? 330 : 190) * (0.4f + 0.6f * detail) || !in_frustum(&cam.f, ct, t->r)) continue;
        FV *v = sceGuGetMemory(t->n * 2 * sizeof(FV)), *o = v;
        for (int i = 0; i < t->n; i++) {
            TreeAt *a = &sc.tree[t->first + i];
            TreeKind *k = &sc.tk[a->k];
            double r = k->r * a->s, cy = a->p[1] + k->cy * a->s, dx = a->p[0] - cam.pos.x, dy = cy - cam.pos.y, dz = a->p[2] - cam.pos.z;
            bool top = !fv && dy * dy > 0.16f * (dx * dx + dz * dz);
            double h = (top ? k->h0 : k->h1) * a->s, d = -(cam.back.x * dx + cam.back.y * dy + cam.back.z * dz);
            if (d < 1) continue;
            u32 cl = 0xffffffff;
            int pic = (int)k->pic + !top;
            V3 R = vmul(cam.right, r), U = vmul(top ? cam.up : v3(0, 1, 0), h);
            FV p = { (pic & 3) * 8192 + 40, (pic >> 2) * 8192 + 40, cl, a->p[0] - R.x + U.x, cy - R.y + U.y, a->p[2] - R.z + U.z }, q = { (pic & 3) * 8192 + 8152, (pic >> 2) * 8192 + 8152, cl, a->p[0] + R.x - U.x, cy + R.y - U.y, a->p[2] + R.z - U.z };
            if (hide && d < pd + 0.5f && d > 1) {
                double z = d / pd, sx = cam.right.x * dx + cam.right.y * dy + cam.right.z * dz - px * z, sy = cam.up.x * dx + cam.up.y * dy + cam.up.z * dz - py * z;
                if (fabs(sx) < r * 0.8f + 1.6f * z && fabs(sy) < h * 0.85f + 1.2f * z && nHid + 2 <= COUNT(hid)) { p.c = q.c = 0x60ffffff; hid[nHid++] = p; hid[nHid++] = q; continue; }
            }
            *o++ = p; *o++ = q;
        }
        if (o == v) continue;
        sceGuDrawArray(GU_SPRITES, FV_TYPE, o - v, 0, v);
        stat.tris += o - v; stat.draws++;
    }
    if (nHid) {
        FV *v = sceGuGetMemory(nHid * sizeof(FV));
        memcpy(v, hid, nHid * sizeof(FV));
        blend(1); sceGuAlphaFunc(GU_GREATER, 20, 0xff); sceGuDepthMask(GU_TRUE);
        sceGuDrawArray(GU_SPRITES, FV_TYPE, nHid, 0, v);
        sceGuDepthMask(GU_FALSE); blend(0);
        stat.draws++;
    }
    sceGuDisable(GU_ALPHA_TEST);
}
static void draw_small(void) { // flags, start lamps, the train
    bool on = gameState == S_RACING || gameState == S_PAUSED;
    for (int i = 0; i < sc.nFlagP; i++) {
        V3 c = v3(sc.flagP[i][0], sc.flagP[i][1], sc.flagP[i][2]);
        if (!in_frustum(&cam.f, c, 2.5)) continue;
        M4 m = m4_scale(8, 8, 8); m.m[12] = c.x; m.m[13] = c.y; m.m[14] = c.z;
        set_model(&m);
        draw_group(&sc.flag, &sc.flag.g[i * 2 + (on && i < nFlag && gate_passed(flagGate[i]))], 0, 0, false);
    }
    if (rail.on) for (int k = 0; k < sc.nWagon; k++) {
        double z = train_head() - (k + 0.5) * T_WAGON - k * T_GAP;
        if (z < rail.y0 - 4.6 || z > rail.y1 + 4.6) continue;
        V3 c = v3(sc.wagon[k].c[0], sc.wagon[k].c[1], z);
        if (!in_frustum(&cam.f, c, 6)) continue;
        M4 m = m4_scale(32, 32, 32); m.m[12] = c.x; m.m[13] = c.y; m.m[14] = c.z;
        set_model(&m);
        for (int j = 0; j < sc.wagon[k].n; j++) draw_group(&sc.train, &sc.train.g[sc.wagon[k].a + j], 0, &m, near_edge(c, 6));
    }
    if (countdown.active && gameState != S_TITLE && sc.nLamp) {
        FV *v = sceGuGetMemory(sc.nLamp * 2 * sizeof(FV)), *o = v;
        for (int i = 0; i < sc.nLamp; i++) {
            float *l = sc.lamp[i];
            bool red = l[4] < 9, lit = red ? !countdown.go && (int)l[4] < countdown.lights : countdown.go;
            if (red && countdown.go) continue;
            if (!red && !lit) continue;
            V3 p = v3(l[0], l[1], l[2]);
            sprite(o, FX_DOT, vadd(p, vmul(vnorm(vsub(cam.pos, p)), 0.35)), l[3] * (lit ? 1.7 : 1.15), lit ? red ? 0xff3040ff : 0xff60ff50 : 0xff101028);
            o += 2;
        }
        M4 id = m4_id();
        set_model(&id); tex_bind(&fxPic, 1); set_cull(false); blend(1);
        if (o > v) sceGuDrawArray(GU_SPRITES, FV_TYPE, o - v, 0, v);
        blend(0);
    }
}

// ── cameras
static struct { bool cut; int mode, tvKind; V3 look, tvPos; double head, shake, zoom, tvT, tvFov, up; } cs = { true, -1, 0, { 0 }, { 0 }, 0, 0, 1, 0, 30, 0 };
static void view_cut(void) { cs.cut = true; cs.tvT = 0; }
static void view_shake(double k) { cs.shake = MINV(1, cs.shake + k * 0.8); }
static void update_camera(double dt) {
    Car *f = demo_focus();
    if (!f) return;
    int mode = camMode == 2 && f->wreck > 0 ? 1 : camMode;
    if (mode != cs.mode) cs.cut = true;
    cs.mode = mode;
    V3 P = v3(f->col, altitude(f) * HS, f->row);
    bool racing = f == &car, cut = cs.cut;
#define E_(k) (cut ? 1 : 1 - exp(-dt * (k)))
    double fov = 40;
    if (racing && mode == 0) {
        cs.look = vlerp(cs.look, vadd(P, v3(f->vx * 0.3, 0, f->vy * 0.3)), E_(4.5));
        double sp = MINV(1, fabs(f->speed) / 25), el = 0.74;
        cs.zoom += (lerpd(27, 34, sp) - cs.zoom) * E_(1.4); // a little closer than on a big screen
        double d = cs.zoom;
        cam.pos = vadd(cs.look, v3(d * cos(el) * 0.7071, d * sin(el), d * cos(el) * 0.7071));
        cam_look(&cam, cs.look);
        fov = 32;
        cam.near_ = 6; cam.far_ = 130;
    } else if (racing) {
        Model *own = views[nCarView - 1].m;
        double vang = f->speed > 3 ? atan2(f->vy, f->vx) : f->angle, aim = f->angle + ang_diff(vang - f->angle) * (mode == 1 ? 0.35 : 0);
        if (cut) { cs.head = aim; cs.up = P.y; }
        cs.head += ang_diff(aim - cs.head) * E_(mode == 1 ? 7 : 30);
        double c = cos(cs.head), s = sin(cs.head), sp = clampd(fabs(f->speed) / 27, 0, 1);
        cs.up += (P.y - cs.up) * E_(9);
        if (mode == 1) {
            double tow = f->van ? 1 : own->tall, d = lerpd(4.5, 5, sp) + 3.6 * tow, x = P.x - c * d, z = P.z - s * d;
            double gy = x >= 0 && x <= 200 && z >= 0 && z <= 200 ? world_y(x, z) : cs.up;
            cam.pos = v3(x, MAXV(cs.up + 1.72 + 1.5 * tow, gy + 0.75), z);
            cam_look(&cam, v3(P.x + c * 4, cs.up + 0.62, P.z + s * 4));
            fov = lerpd(54, 66, sp * sp);
        } else {
            cam.pos = v3(P.x + c * own->eye[0], P.y + own->eye[1], P.z + s * own->eye[0]);
            cam_look(&cam, v3(P.x + c * 12, P.y + own->eye[1] - 0.27 + sin(own->nz) * 12, P.z + s * 12));
            fov = lerpd(62, 74, sp * sp);
        }
        cam.near_ = 0.4; cam.far_ = 640;
    } else {
        cs.tvT -= dt;
        if (cs.tvT <= 0 || vlen(vsub(P, cs.tvPos)) > 58) {
            static const double UP[] = { 0.55, 1.1, 5.2 };
            cs.tvT = 9;
            cs.tvKind = (cs.tvKind + 1) % 3;
            int i = (f->pathIdx + (int)floor((cs.tvKind == 1 ? 26 : 34) / pathStep + 0.5)) % pathCount;
            double off = (pathCurv[i] > 0 ? -1 : 1) * (cs.tvKind == 2 ? wallDist + 1 : halfW + 1.6), x = path[i][0] + pathN[i][0] * off, z = path[i][1] + pathN[i][1] * off;
            cs.tvPos = v3(x, (deckAt[i] ? pathElev[i] * HS : world_y(clampd(x, 0, 200), clampd(z, 0, 200))) + UP[cs.tvKind], z);
            cs.cut = cut = true;
            cs.look = P;
        }
        cs.look = vlerp(cs.look, vadd(P, v3(f->vx * 0.12, 0.45, f->vy * 0.12)), E_(7));
        cam.pos = cs.tvPos;
        cam_look(&cam, cs.look);
        double d = vlen(vsub(cam.pos, cs.look)), want = clampd(2 * atan(5.4 / MAXV(3, d)) * 180 / PI, 15, 62);
        cs.tvFov += (want - cs.tvFov) * E_(2.4);
        fov = cs.tvFov;
        cam.near_ = 0.6; cam.far_ = 640;
    }
    if (cs.shake > 0.01) {
        cs.shake *= exp(-dt * 6);
        double k = cs.shake * cs.shake * (camMode == 0 && racing ? 0.5 : 0.16), t = fmod(gtime * 47, PI * 200), r = sin(t * 1.3) * k * 0.08;
        cam.pos.x += sin(t * 1.1) * k; cam.pos.y += sin(t * 1.7) * k;
        V3 a = vadd(vmul(cam.right, cos(r)), vmul(cam.up, sin(r)));
        cam.up = vcross(cam.back, a); cam.right = a;
    }
    cam.fov = cut ? fov : lerpd(cam.fov, fov, E_(6));
    cam_update(&cam, 0);
    cs.cut = false;
}

// ── one picture of the race
static void draw_world(double dt) {
    double d = dt > 0 ? dt : 1e-4;
    gtime += dt;
    for (int i = 0; i < nView; i++) { if (views[i].o->isVan) pose_van(views[i].o, views[i].m, d); else pose_car(views[i].o, views[i].m, d); }
    pose_ghost(d);
    if (dt > 0 || cs.cut) update_camera(dt > 0 ? dt : 0.016);
    if (can_wreck()) update_wrecks(dt * PACE);
    fx_update(dt);
    Car *f = demo_focus();
    bool under = f && nBridge && gameState == S_RACING && camMode == 0 && under_bridge(f);
    fade += ((under ? 0.3 : 1) - fade) * MINV(1, dt * 9);
    use_cam(&cam);
    sceGuEnable(GU_FOG);
    sceGuFog(0.2 / light.fogD, 1.5 / light.fogD, bgr(light.fog) & 0xffffff);
    // what is in front first: whatever it hides then costs next to nothing
    PART(0);
    draw_props(0);
    if (fade >= 0.98) draw_props(1);
    PART(1);
    draw_ground();
    PART(2);
    draw_outer();
    draw_small();
    PART(3);
    sceGuDepthMask(GU_TRUE);
    draw_shadows();
    skid_draw();
    draw_beams();
    sceGuDepthMask(GU_FALSE);
    draw_crew();
    draw_cars(); // after the shadows, which would otherwise fall over the wheels
    draw_weapons();
    draw_city();
    draw_sky();
    PART(4);
    draw_trees();
    PART(5);
    draw_ghost();
    if (fade < 0.98) draw_props(1);
    sceGuDepthMask(GU_TRUE);
    draw_air(dt);
    draw_snow();
    fx_draw();
    sceGuDepthMask(GU_FALSE);
    if (flash.i > 0.05) {
        FV *v = sceGuGetMemory(2 * sizeof(FV));
        M4 id = m4_id();
        set_model(&id); tex_bind(&fxPic, 1); set_cull(false); sceGuDisable(GU_DEPTH_TEST); blend(2);
        sprite(v, FX_SMOKE, flash.pos, 7, scr(1, 0.7, 0.4, flash.i * 0.7));
        sceGuDrawArray(GU_SPRITES, FV_TYPE, 2, 0, v);
        blend(0); sceGuEnable(GU_DEPTH_TEST);
    }
    set_cull(true);
    sceGuDisable(GU_FOG);
}

// ── the showroom
static int showCar = -1; static double showSpin;
static void draw_showroom(double dt) {
    static Camera keep;
    gtime += dt;
    Model *m = model_get(ui.car, false);
    if (showCar != ui.car) { showCar = ui.car; showSpin = -1.05; model_rest(m); }
    showSpin = fmod(showSpin + dt * 0.42, PI * 2);
    keep = cam;
    cam.pos = v3(0, 2.15, 8.2); cam_look(&cam, v3(0, 0.5, 0)); cam.fov = 27; cam.near_ = 1; cam.far_ = 60;
    cam_update(&cam, -0.3);
    use_cam(&cam);
    // the floor: a turntable with a warm rim in a pool of light
    enum { N = 40 };
    typedef struct { u32 c; float x, y, z; } W;
    static const float R[] = { 0, 2.35f, 2.36f, 2.44f, 2.45f, 4.2f, 9 };
    static const u32 C[] = { 0xff4a4642, 0xff2c2a28, 0xff3060ff, 0xff3060ff, 0xff2a2826, 0xff191817, 0xff0a0807 };
    M4 id = m4_id();
    set_model(&id); tex_bind(0, 1); set_cull(false);
    W *v = sceGuGetMemory(6 * (N + 1) * 2 * sizeof(W)), *o = v;
    for (int r = 0; r < 6; r++) for (int i = 0; i <= N; i++) for (int k = 0; k < 2; k++) { float a = (float)i / N * PI * 2; W w = { C[r + k], cos(a) * R[r + k], r < 3 ? 0.09f : 0, sin(a) * R[r + k] }; *o++ = w; }
    for (int r = 0; r < 6; r++) sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, (N + 1) * 2, 0, v + r * (N + 1) * 2);
    set_cull(true);
    M4 t = m4_trans(0, 0.09, 0), r = m4_roty(showSpin);
    m->root = m4_mul(&t, &r);
    set_tilt(m, 0, 0);
    m->body = m->tilt; m->spinA = 0; m->steerA = 0.3; m->wheelDrop = 0; m->tail = 0.1;
    FV *s = sceGuGetMemory(6 * sizeof(FV));
    static const signed char Q[6][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { -1, 1 } };
    for (int k = 0; k < 6; k++) { V3 p = m4_pt(&m->tilt, v3((m->hi.x + m->lo.x) / 2 + Q[k][0] * (m->hi.x - m->lo.x) * 0.62f, 0.02, Q[k][1] * (m->hi.z - m->lo.z) * 0.7f)); FV w = { Q[k][0] > 0 ? 16128 : 256, Q[k][1] > 0 ? 16128 : 256, 0xe0000000, p.x, 0.1f, p.z }; s[k] = w; }
    set_model(&id); tex_bind(&fxPic, 1); set_cull(false); blend(1); sceGuDepthMask(GU_TRUE);
    sceGuDrawArray(GU_TRIANGLES, FV_TYPE, 6, 0, s);
    blend(0); sceGuDepthMask(GU_FALSE);
    lights_on(v3(0.95, 0.97, 1), v3(1, 0.97, 0.9), vnorm(v3(3.5, 7, 4.5)));
    draw_model(m, 0, false, true);
    lights_off();
    set_cull(true);
    cam = keep;
}
