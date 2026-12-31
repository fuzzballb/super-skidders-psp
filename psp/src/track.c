// The road, as in the PC game but with floats, and heights packed in 16 bits.
// All arrays point into the loaded track file
#define MAP_SIZE 200
#define WATER_LEVEL 3.0
#define HS 0.41
#define PACE 1.2
#define KMH (5.4 * PACE)
#define HN 501
#define HCELL ((double)MAP_SIZE / (HN - 1))
#define BRIDGE_H 11.0
#define NLEVEL 12

typedef struct { int c; double half, low; int a, b; } Bridge;
typedef struct { int idx; double col, row, nx, ny, dPos, dNeg; } Gate;
typedef struct {
    V3 sunDir, sunCol; double sunI; V3 zenith, horizon; double cloud; V3 fogCol; double fogD, envI;
    bool lights, wet; double expo, dust[3], stars, snow;
} Look;
static int level = -1; // the track now loaded
static Look look;
static int pathCount;
static double (*path)[2], (*pathN)[2], (*pathT)[2], *pathCurv, *pathKerb, *pathElev, *raceLine, *lineSpeed;
static u8 *deckAt;
static u16 *hGrid; // 512 steps to a unit, 16 below zero
static Bridge bridges[16]; static int nBridge;
static double ramps[16]; static int nRamp;
static struct { bool on; double x, z; int jump; double y0, y1, wx, wy; } rail;
static Gate gates[16]; static int nGate;
static int flagGate[64], nFlag;
static double halfW, wallDist, pathStep, trackLen, gripMul, aiPace, waterY;
static int levelLaps;

typedef struct { double w, s, past; int i; } Proj;
static Proj project_near(double x, double y, int i0, int win, bool groundOnly) {
    int n = pathCount;
    double bd = 1e9;
    Proj r = { 0, 0, 0, i0 };
    for (int o = -win; o < win; o++) {
        int i = imod(i0 + o, n), j = i + 1 == n ? 0 : i + 1;
        if (groundOnly && (deckAt[i] || deckAt[j])) continue;
        const double *a = path[i], *b = path[j];
        double ex = b[0] - a[0], ey = b[1] - a[1], l2 = ex * ex + ey * ey;
        if (!l2) l2 = 1;
        double t0 = ((x - a[0]) * ex + (y - a[1]) * ey) / l2, t = clampd(t0, 0, 1);
        double dx = x - a[0] - ex * t, dy = y - a[1] - ey * t, d = dx * dx + dy * dy;
        if (d < bd) {
            bd = d;
            double l = sqrt(l2);
            r.w = signd((dx * -ey + dy * ex) / l) * sqrt(d);
            r.s = (i + t) * pathStep;
            r.i = i;
            r.past = !groundOnly ? 0 : t0 > 1 && deckAt[(j + 1) % n] ? (t0 - 1) * l : t0 < 0 && deckAt[imod(i - 1, n)] ? -t0 * l : 0;
        }
    }
    return r;
}
// ── the pit lane: along from its entry (ds), and out from the middle of the road (w, positive on its side)
#define PIT_EXT 8.8 // how far the outer wall bulges out
#define PIT_TAPER 21.0
#define PIT_FIRST 24.0
#define PIT_BOX 7.0
#define PIT_END 54.0 // of the inner wall, which is the ordinary barrier
#define PIT_LEN 75.0
static struct { bool on; double s0; int side; } pit;
static double traction = 1; static int looseRoad; // 1 snow, 2 dirt
static double pit_ds(double s) { double d = s - pit.s0; return d < 0 ? d + trackLen : d >= trackLen ? d - trackLen : d; }
static double pit_ease(double ds) { return smoothd(0, PIT_TAPER, ds) * (1 - smoothd(PIT_END, PIT_LEN, ds)); }
static double pit_ext(double s, double w) { if (!pit.on || w * pit.side <= 0) return 0; double ds = pit_ds(s); return ds > PIT_LEN ? 0 : PIT_EXT * pit_ease(ds); }
static bool on_pit_tarmac(double s, double w) { if (!pit.on || w * pit.side < halfW) return false; double ds = pit_ds(s); return ds < PIT_LEN && (ds < PIT_TAPER || ds > PIT_END || w * pit.side > wallDist); }
static double barrier_at(double s, double w, double gap, double *dir) { // how far something pokes through the nearest barrier, and which way that is
    double a = fabs(w), lim = wallDist - gap;
    *dir = signd(w);
    if (pit.on && w * pit.side > 0) {
        double ds = pit_ds(s);
        if (ds < PIT_LEN) {
            bool walled = ds > PIT_TAPER && ds < PIT_END;
            if (walled && a > wallDist && a < wallDist + gap) { *dir = -*dir; return wallDist + gap - a; }
            if (!walled || a > wallDist) lim += PIT_EXT * pit_ease(ds);
        }
    }
    return a - lim;
}
static void pit_point(double ds, double w, double *p) {
    double f = (pit.s0 + ds) / pathStep, o = w * pit.side;
    int i = (int)floor(f);
    double t = f - i;
    i = imod(i, pathCount);
    int j = i + 1 == pathCount ? 0 : i + 1;
    for (int k = 0; k < 2; k++) p[k] = lerpd(path[i][k] + pathN[i][k] * o, path[j][k] + pathN[j][k] * o, t);
}
static double pit_angle(double ds) { int i = imod((int)floor((pit.s0 + ds) / pathStep + 0.5), pathCount); return atan2(pathT[i][1], pathT[i][0]); }
static int nearest_path(double col, double row) {
    int best = 0;
    double bd = 1e18;
    for (int j = 0; j < pathCount; j++) { double dx = path[j][0] - col, dy = path[j][1] - row, d = dx * dx + dy * dy; if (d < bd) { bd = d; best = j; } }
    return best;
}
static int nearest_path_near(double col, double row, int from, int win) {
    int best = from;
    double bd = 1e18;
    for (int o = -win; o <= win; o++) { int j = imod(from + o, pathCount); double dx = path[j][0] - col, dy = path[j][1] - row, d = dx * dx + dy * dy; if (d < bd) { bd = d; best = j; } }
    return bd > (pit.on && pit_ds(best * pathStep) < PIT_LEN ? 480 : 100) ? nearest_path(col, row) : best;
}
static double road_dist(double x, double y, int pi) { return fabs(project_near(x, y, pi, 9, false).w); }
static bool on_tarmac(double x, double y, int pi) { Proj p = project_near(x, y, pi, 9, false); return fabs(p.w) < halfW + 0.9 || on_pit_tarmac(p.s, p.w); }
static double road_kerb(double x, double y, int pi) { Proj p = project_near(x, y, pi, 9, false); return deckAt[p.i] ? 0 : pathKerb[p.i]; }

#define HV(k) (hGrid[k] * (1 / 512.f) - 16)
static double raw_height(double c, double r) {
    double fx = clampd(c / HCELL, 0, HN - 1.001), fy = clampd(r / HCELL, 0, HN - 1.001);
    int ix = (int)fx, iy = (int)fy, k = iy * HN + ix;
    double u = fx - ix, v = fy - iy, a = HV(k), b = HV(k + 1), d = HV(k + HN), e = HV(k + HN + 1);
    return u + v < 1 ? a + (b - a) * u + (d - a) * v : e + (d - e) * (1 - u) + (b - e) * (1 - v);
}
static double world_y(double c, double r) { return raw_height(c, r) * HS; }
static double terrain_height(double c, double r, int pi) {
    if (nBridge) {
        Proj p = project_near(c, r, pi, 9, false);
        if (deckAt[p.i]) { double f = p.s / pathStep; int i = (int)floor(f); return lerpd(pathElev[i % pathCount], pathElev[(i + 1) % pathCount], f - i); }
    }
    return MAXV(raw_height(c, r), WATER_LEVEL);
}
static void line_point(int i, double extra, double *o) {
    i = imod(i, pathCount);
    double k = clampd(raceLine[i] + extra, -(halfW - 1.2), halfW - 1.2);
    o[0] = path[i][0] + pathN[i][0] * k;
    o[1] = path[i][1] + pathN[i][1] * k;
}


static File trackF;
static struct { V3 fog, up, down, sun, dir; double fogD; V3 ground; } light; // colours as they appear on the screen
static void track_data(int L) {
    int n;
#define ARR(name) ((double *)file_get(&trackF, name, &n))
    path = (void *)ARR("path"); pathCount = n / 8;
    pathN = (void *)ARR("pathN"); pathT = (void *)ARR("pathT");
    pathCurv = ARR("curv"); pathKerb = ARR("kerb"); pathElev = ARR("elev"); raceLine = ARR("line"); lineSpeed = ARR("speed");
    double *d = ARR("deck");
    free(deckAt);
    deckAt = xalloc(pathCount);
    for (int i = 0; i < pathCount; i++) deckAt[i] = (u8)d[i];
    hGrid = (u16 *)ARR("height");
    d = ARR("bridge"); nBridge = n / 20;
    for (int i = 0; i < nBridge; i++) { Bridge b = { (int)d[i * 5], d[i * 5 + 1], d[i * 5 + 2], (int)d[i * 5 + 3], (int)d[i * 5 + 4] }; bridges[i] = b; }
    d = ARR("ramps"); nRamp = n / 4;
    for (int i = 0; i < nRamp; i++) ramps[i] = d[i];
    d = ARR("rail");
    if ((rail.on = n > 0) != 0) { rail.x = d[0]; rail.z = d[1]; rail.jump = (int)d[2]; rail.y0 = d[3]; rail.y1 = d[4]; rail.wx = d[5]; rail.wy = d[6]; }
    d = ARR("gates"); nGate = n / 28;
    for (int i = 0; i < nGate; i++) { double *g = d + i * 7; Gate q = { (int)g[0], g[1], g[2], g[3], g[4], g[5], g[6] }; gates[i] = q; }
    d = ARR("flags"); nFlag = MINV(n / 4, 64);
    for (int i = 0; i < nFlag; i++) flagGate[i] = (int)d[i];
    double *q = ARR("look");
#define VEC() (q += 3, v3(q[-3], q[-2], q[-1]))
    look.sunDir = VEC(); look.sunCol = VEC(); look.sunI = *q++; look.zenith = VEC(); look.horizon = VEC(); look.cloud = *q++; look.fogCol = VEC(); look.fogD = *q++; look.envI = *q++;
    look.lights = *q++ > 0; look.wet = *q++ > 0; look.expo = *q++;
    for (int i = 0; i < 3; i++) look.dust[i] = *q++;
    halfW = *q++; wallDist = *q++; pathStep = *q++; trackLen = *q++; levelLaps = (int)*q++; aiPace = *q++; gripMul = *q++; waterY = *q++;
    d = ARR("pit"); pit.on = n > 0;
    if (pit.on) { pit.s0 = d[0]; pit.side = d[1] < 0 ? -1 : 1; }
    d = ARR("extra"); looseRoad = (int)d[0]; look.stars = d[1]; look.snow = d[2]; traction = d[7];
    q = ARR("light");
    light.fog = VEC(); light.up = VEC(); light.down = VEC(); light.sun = VEC(); light.dir = VEC(); light.fogD = *q++; light.ground = VEC();
    level = L;
}
