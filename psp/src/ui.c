// Menus and race display for the PSP's 480 by 272 screen
enum { T11, T14, B11, I13, I18, I26, I46 };
#define PAINT 0xf3f0e7
#define RED 0xc4231d
#define AMBER 0xffb22e
#define TAR 0x0c0d0f
#define WARN 0xff4a3d
#define DIM rgba(PAINT, 0.7)
enum { K_UP = 256, K_DOWN, K_LEFT, K_RIGHT, K_ENTER, K_ESC, K_FIRE, K_NEXT, K_PAUSE };
typedef struct { u16 u, v; u32 c; short x, y, z, pad; } UV_;
#define UIMAX 6000
static UV_ *uiV; static int nUi;
static u32 rgba(u32 c, double a) { return (c >> 16 & 255) | (c & 0xff00) | (c & 255) << 16 | (u32)(clampd(a, 0, 1) * 255 + 0.5f) << 24; }
static u32 fadec(u32 c, double a) { return (c & 0xffffff) | (u32)((c >> 24) * clampd(a, 0, 1) + 0.5f) << 24; }
static void ui_begin(void) { uiV = sceGuGetMemory(UIMAX * sizeof(UV_)); nUi = 0; }
static void ui_flush(void) {
    if (!nUi) return;
    tex_bind(&uiPic, 1); set_cull(false); blend(1);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    sceGuDrawArray(GU_TRIANGLES, GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, nUi, 0, uiV);
    tex_now = 0;
    blend(0);
}
static void ui_quad(const short *p, const u16 *t, const u32 *c) {
    static const u8 I[] = { 0, 1, 2, 0, 2, 3 };
    if (nUi + 6 > UIMAX) return;
    for (int i = 0; i < 6; i++) { int k = I[i]; UV_ v = { t[k * 2], t[k * 2 + 1], c[k], p[k * 2], p[k * 2 + 1], 0, 0 }; uiV[nUi++] = v; }
}
static const u16 T0[] = { 1, 1, 2, 1, 2, 2, 1, 2 };
static void skewed(int x, int y, int w, int h, int k, u32 c) { short p[] = { x + k, y, x + w + k, y, x + w, y + h, x, y + h }; u32 q[] = { c, c, c, c }; if (w > 0) ui_quad(p, T0, q); }
static void rect(int x, int y, int w, int h, u32 c) { skewed(x, y, w, h, 0, c); }
static void hgrad(int x, int y, int w, int h, u32 a, u32 b) { short p[] = { x, y, x + w, y, x + w, y + h, x, y + h }; u32 q[] = { a, b, b, a }; ui_quad(p, T0, q); }
static void picture(int k, int x, int y, u32 c) { int s = PIC_TABLE[k][2], u = PIC_TABLE[k][0], v = PIC_TABLE[k][1]; short p[] = { x, y, x + s, y, x + s, y + s, x, y + s }; u16 t[] = { u, v, u + s, v, u + s, v + s, u, v + s }; u32 q[] = { c, c, c, c }; ui_quad(p, t, q); }
static void disc(int x, int y, int r, u32 c) { int s = PIC_TABLE[PIC_DISC][2], u = PIC_TABLE[PIC_DISC][0], v = PIC_TABLE[PIC_DISC][1]; short p[] = { x - r, y - r, x + r, y - r, x + r, y + r, x - r, y + r }; u16 t[] = { u, v, u + s, v, u + s, v + s, u, v + s }; u32 q[] = { c, c, c, c }; ui_quad(p, t, q); }
// y is the line the letters stand on
static double textEx(int f, double x, int y, const char *s, u32 c, bool draw) {
    double x0 = x;
    for (; *s; s++) {
        const float *g = FONT_TABLE[f].g[*s & 127];
        bool dig = *s >= '0' && *s <= '9';
        double ad = dig ? FONT_TABLE[f].g['0'][6] : g[6];
        if (draw && g[2]) {
            int a = (int)(x + g[4] + (ad - g[6]) / 2 + 0.5f), b = y + (int)g[5], w = (int)g[2], h = (int)g[3], u = (int)g[0], v = (int)g[1];
            short p[] = { a, b, a + w, b, a + w, b + h, a, b + h }; u16 t[] = { u, v, u + w, v, u + w, v + h, u, v + h }; u32 q[] = { c, c, c, c };
            ui_quad(p, t, q);
        }
        x += ad;
    }
    return x - x0;
}
static double textw(int f, const char *s) { return textEx(f, 0, 0, s, 0, false); }
static double text(int f, double x, int y, const char *s, u32 c) { return textEx(f, x, y, s, c, true); }
static double shade(int f, double x, int y, const char *s, u32 c) { text(f, x + 1, y + 1, s, rgba(0, 0.65 * (c >> 24) / 255.f)); return text(f, x, y, s, c); }
static double shader_(int f, double right, int y, const char *s, u32 c) { double w = textw(f, s); shade(f, right - w, y, s, c); return w; }
static void centred(int f, int y, const char *s, u32 c) { shade(f, (int)((SW - textw(f, s)) / 2), y, s, c); }

static const char *nice(const char *s) {
    static char b[4][48]; static int k;
    char *o = b[k = (k + 1) & 3];
    int i = 0, up = 1;
    for (; s[i] && i < 47; i++) { o[i] = (char)(up ? toupper((u8)s[i]) : tolower((u8)s[i])); up = s[i] == ' ' || s[i] == '-'; }
    o[i] = 0;
    return o;
}
static const char *name_of(const char *n) { return strcmp(n, "Player") ? nice(n) : "You"; }
static const char *time_str(double ms) {
    static char b[4][24]; static int k;
    char *o = b[k = (k + 1) & 3];
    int d = (int)(ms / 100 + 0.5);
    sprintf(o, "%d:%02d.%d", d / 600, d / 10 % 60, d % 10);
    return o;
}
static const char *suffix(int n) { return n == 1 ? "st" : n == 2 ? "nd" : n == 3 ? "rd" : "th"; }

static void kerb(int x, int y, int w, int h, double show) {
    int end = x + (int)(w * show), per = 34;
    rect(x, y, end - x, h, rgba(PAINT, 1));
    for (int q = x; q < end; q += per) { int a = MINV(per / 2, end - q); rect(q, y, a, h, rgba(RED, 1)); }
}
static void wall(void) { hgrad(0, 0, 150, SH, rgba(0x090a0c, 0.92), rgba(0x090a0c, 0.78)); hgrad(150, 0, 190, SH, rgba(0x090a0c, 0.78), rgba(0x090a0c, 0)); }
static void logo(int x, int y) { text(I26, x + 2, y, "SUPER", rgba(PAINT, 1)); text(I46, x, y + 39, "SKIDDERS", rgba(PAINT, 1)); }
// a button of the PSP, drawn as its own shape; k: x o t(riangle) s(quare), or letters
static int key(int x, int y, const char *k) {
    int w = 13;
    if (k[1] || *k < 'a') { w = (int)textw(B11, k) + 7; rect(x, y - 10, w, 13, rgba(PAINT, 0.9)); text(B11, x + 4, y, k, rgba(TAR, 1)); return w; }
    disc(x + 7, y - 4, 7, rgba(0x33363c, 1));
    if (*k == 'o') { disc(x + 7, y - 4, 4, rgba(0xff6a5a, 1)); disc(x + 7, y - 4, 3, rgba(0x33363c, 1)); }
    else if (*k == 's') { rect(x + 4, y - 7, 6, 6, rgba(0xe89ad0, 1)); rect(x + 5, y - 6, 4, 4, rgba(0x33363c, 1)); }
    else for (int i = 0; i < 6; i++) { // x and triangle, line by line
        if (*k == 'x') { rect(x + 4 + i, y - 7 + i, 1, 1, rgba(0x9ac4ff, 1)); rect(x + 9 - i, y - 7 + i, 1, 1, rgba(0x9ac4ff, 1)); }
        else { int h = i / 2; if (i == 5) rect(x + 4, y - 3, 6, 1, rgba(0x6ae0a8, 1)); else { rect(x + 6 - h, y - 8 + i, 1, 1, rgba(0x6ae0a8, 1)); rect(x + 7 + h, y - 8 + i, 1, 1, rgba(0x6ae0a8, 1)); } }
    }
    return w;
}
static void hint(int x, int y, int n, const char *const *k) { for (int i = 0; i < n; i++) { x += key(x, y, k[i * 2]) + 5; x += (int)text(T11, x, y, k[i * 2 + 1], DIM) + 14; } }
static void list(int x, int y, int h, const char *const *t, const char *const *val, int n, int sel) {
    for (int i = 0; i < n; i++, y += h) {
        int w = MAXV(150, (int)(textw(I18, t[i]) + (val && val[i] ? 10 + textw(T11, val[i]) : 0)) + 30);
        if (i == sel) skewed(x - 12, y, w, h, 5, rgba(RED, 1));
        u32 c = i == sel ? rgba(0xffffff, 1) : DIM;
        double q = text(I18, x, y + h / 2 + 7, t[i], c);
        if (val && val[i]) text(T11, x + q + 9, y + h / 2 + 6, val[i], fadec(c, 0.85));
    }
}
static u32 color_of(const char *n) { if (!strcmp(n, "Player")) return carTypes[ui.car].color; for (int i = 0; i < nDriver; i++) if (!strcmp(drivers[i].name, n)) return drivers[i].color; return 0xcccccc; }

static int menu_items(const char **t, const char **v) {
    static const char *A[] = { "Quick race", "Championship", "Time trial", "Random track", "Difficulty", "Weapons", "Caravans", "Pit stops", "How to play", "Sound" };
    for (int i = 0; i < COUNT(A); i++) { t[i] = A[i]; v[i] = 0; }
    v[4] = DIFF[opt.diff].name; v[5] = opt.weapons ? "On" : "Off"; v[6] = opt.caravans ? "On" : "Off"; v[7] = opt.pits ? "On" : "Off"; v[1] = ui.cup ? "New tracks" : "Classic tracks"; v[9] = sound_on ? "On" : "Off";
    return COUNT(A);
}
static struct { const char *label; double f; } loading = { "Starting", 0 };
typedef struct { const char *name; u32 color; bool me; char col[2][20]; } Row;
static int table(int x, int y, int w, const Row *r, int n, int cols, const int *right) {
    int H = n > 5 ? 18 : 23, up = n > 5 ? 3 : 0; // with everybody in it the table has to leave room for the button
    for (int i = 0; i < n; i++, y += H) {
        char b[8];
        rect(x, y, w, 1, rgba(PAINT, 0.16));
        if (r[i].me) rect(x, y, w, H, rgba(PAINT, 0.12));
        sprintf(b, "%d", i + 1);
        text(I18, x + 9, y + 18 - up, b, rgba(PAINT, 1));
        skewed(x + 33, y + 5 - up, 4, 13, 3, rgba(r[i].color, 1));
        text(T14, x + 46, y + 16 - up, name_of(r[i].name), rgba(PAINT, 1));
        for (int c = 0; c < cols; c++) text(T14, x + right[c] - textw(T14, r[i].col[c]), y + 16 - up, r[i].col[c], rgba(PAINT, 1));
    }
    return n * H;
}
static int champ_order(int *o) {
    int n = champ.nEntry;
    for (int i = 0; i < n; i++) o[i] = i;
    for (int i = 1; i < n; i++) for (int j = i; j > 0 && champ.e[o[j]].points > champ.e[o[j - 1]].points; j--) { int t = o[j]; o[j] = o[j - 1]; o[j - 1] = t; }
    return n;
}
static void button(int x, int y, const char *k, const char *t) { int w = (int)textw(I18, t) + 46; skewed(x - 6, y, w, 25, 5, rgba(RED, 1)); key(x + 4, y + 17, k); text(I18, x + 23, y + 19, t, rgba(0xffffff, 1)); }
static void draw_loading(void) {
    rect(0, 0, SW, SH, rgba(TAR, 1));
    logo(30, 112);
    text(T14, 30, 228, loading.label, DIM);
    kerb(30, 240, 300, 8, loading.f);
}
static void draw_menus(void) {
    enum { L = 30 };
    int y;
    switch (gameState) {
    case S_LOADING: draw_loading(); break;
    case S_TITLE: {
        wall();
        logo(L, 96);
        kerb(L, 150, 250, 8, 1);
        double x = L + text(T14, L, 190, "Press ", rgba(PAINT, 1));
        x += key((int)x, 190, "x") + 5;
        text(T14, x, 190, "to start", rgba(PAINT, 1));
        break;
    }
    case S_MENU: {
        const char *t[12], *v[12];
        int n = menu_items(t, v);
        wall();
        text(I26, L, 36, "Super Skidders", rgba(PAINT, 1));
        list(L, 46, 20, t, v, n, ui.idx);
        static const char *K[] = { "x", "Choose", "o", "Back" };
        hint(L, 261, 2, K);
        break;
    }
    case S_CARSEL: {
        CarType *t = &carTypes[ui.car];
        int x = 296, w = 164;
        hgrad(230, 0, 90, SH, rgba(0x07080a, 0), rgba(0x07080a, 0.7)); rect(320, 0, 160, SH, rgba(0x07080a, 0.7));
        text(I26, L, 36, "Choose your car", rgba(PAINT, 1));
        text(I26, 10, 146, "\5", DIM); text(I26, 262, 146, "\6", DIM);
        text(I26, x, 78, nice(t->name), rgba(PAINT, 1));
        // the description in two lines if it is long
        char d[64]; strcpy(d, t->desc);
        y = 95;
        if (textw(T11, d) > w + 10) { int k = strlen(d) / 2 + 3; while (k > 0 && d[k] != ' ') k--; d[k] = 0; text(T11, x, y, d, DIM); y += 13; text(T11, x, y, d + k + 1, DIM); } else text(T11, x, y, d, DIM);
        const char *bn[] = { "Speed", "Pull", "Grip", "Turn-in" };
        double bv[] = { (t->maxSpeed - 19) / 10, (t->accel - 12) / 14, (t->grip - 4) / 11, (t->turnSpeed - 1.6) / 1.6 };
        static double shown[4];
        y = 130;
        for (int i = 0; i < 4; i++, y += 18) {
            shown[i] += (clampd(bv[i], 0.06, 1) - shown[i]) * 0.2;
            text(T11, x, y + 5, bn[i], rgba(PAINT, 1));
            skewed(x + 48, y - 2, w - 52, 6, 2, rgba(PAINT, 0.16));
            skewed(x + 48, y - 2, (int)((w - 52) * shown[i]), 6, 2, rgba(PAINT, 1));
        }
        char b[32];
        sprintf(b, "%d cylinders", t->cyl);
        text(T11, x, y + 6, b, DIM);
        button(x + 2, 224, "x", raceMode == M_CHAMP ? "Start" : raceMode == M_RANDOM ? "Race" : "Pick track");
        static const char *K[] = { "\5\6", "Browse", "o", "Back" };
        hint(L, 261, 2, K);
        break;
    }
    case S_TRACKSEL: {
        enum { CW = 108, CH = 66 };
        rect(0, 0, SW, SH, rgba(0x090a0c, 0.8));
        text(I26, 19, 30, trial() ? "Time trial" : "Choose a track", rgba(PAINT, 1));
        for (int i = 0; i < NLEVEL; i++) {
            int x = 18 + i % 4 * (CW + 4), t = 39 + i / 4 * (CH + 4);
            bool sel = i == ui.track;
            u32 c = sel ? rgba(PAINT, 1) : DIM;
            char b[40];
            rect(x, t, CW, CH, rgba(PAINT, sel ? 0.13 : 0.04));
            rect(x, t + CH - 2, CW, 2, sel ? rgba(RED, 1) : rgba(PAINT, 0.18));
            picture(PIC_MAP + i * 2, x + 4, t + 4, sel ? rgba(0xffffff, 1) : rgba(0xffffff, 0.6));
            if (!trial()) { sprintf(b, "%d laps", LEVEL_TABLE[i].laps); text(T11, x + 51, t + 13, b, c); }
            sprintf(b, "%.2f km", LEVEL_TABLE[i].len * 1.5 / 1000); text(T11, x + 51, t + 25, b, c);
            if (trial()) { if (ghostTimes[i]) { text(T11, x + 51, t + 13, "Ghost", DIM); text(T11, x + 51, t + 41, lap_str(ghostTimes[i]), rgba(AMBER, sel ? 1 : 0.8)); } }
            else if (places[i]) { u32 q = places[i] == 1 ? rgba(AMBER, sel ? 1 : 0.8) : c; sprintf(b, "%d%s", places[i], suffix(places[i])); text(I13, x + CW - 5 - textw(I13, b), t + 13, b, q); }
            if (!trial() && isfinite(opt.records[i])) { text(T11, x + 51, t + 41, time_str(opt.records[i]), rgba(AMBER, sel ? 1 : 0.8)); }
            text(I13, x + 5, t + 58, nice(LEVEL_TABLE[i].name), c);
        }
        centred(T11, 253, LEVEL_TABLE[ui.track].desc, DIM);
        const char *K[] = { "x", trial() ? "Drive" : "Race", "o", "Back" };
        hint(19, 266, 2, K);
        break;
    }
    case S_HOWTO: {
        static const char *K[][2] = { { "\5\6", "Steer, with the stick or the arrows" }, { "R", "Accelerate" }, { "L", "Brake and reverse" }, { "x", "Handbrake, for the big slides" }, { "t", "Change camera" }, { "o", "Fire, with weapons switched on" }, { "s", "Choose the next weapon" }, { "START", "Pause" } };
        static const char *T[] = { "Grass is slow, barriers cost you time. Hit ramps and crests flat out to fly.", "Drive close behind another car for a tow, then pull out and pass.", "Weapons restock a little every lap; a wreck costs you a few seconds.", "Pit stops: roll into your box, under the arrow, and let go of the pedals." };
        rect(0, 0, SW, SH, rgba(0x090a0c, 0.72));
        text(I26, L, 36, "How to play", rgba(PAINT, 1));
        y = 62;
        for (int i = 0; i < COUNT(K); i++, y += 18) { key(L, y, K[i][0]); text(T14, L + 58, y + 1, K[i][1], rgba(PAINT, 1)); }
        y += 2;
        for (int i = 0; i < COUNT(T); i++, y += 13) text(T11, L, y, T[i], DIM);
        static const char *H[] = { "o", "Back" };
        hint(L, 263, 1, H);
        break;
    }
    case S_PAUSED: {
        const char *T[] = { "Resume", trial() ? "Start again" : "Restart race", "Quit to menu" };
        rect(0, 0, SW, SH, rgba(0x090a0c, 0.62));
        text(I26, L, 100, "Paused", rgba(PAINT, 1));
        list(L, 116, 28, T, 0, 3, ui.pause);
        break;
    }
    case S_STANDINGS: case S_CHAMPION: {
        int o[8], n = champ_order(o), mine = 0;
        bool last = gameState == S_CHAMPION;
        Row r[8];
        char b[80];
        int tw = 300, right[] = { last ? tw - 12 : tw - 62, tw - 12 };
        memset(r, 0, sizeof r);
        for (int i = 0; i < n; i++) {
            r[i].name = champ.e[o[i]].name; r[i].me = champ.e[o[i]].player; r[i].color = color_of(r[i].name);
            if (r[i].me) mine = i;
            if (!last) sprintf(r[i].col[0], "+%d", champ.e[o[i]].last);
            sprintf(r[i].col[!last], "%d", champ.e[o[i]].points);
        }
        wall();
        if (last) {
            if (mine == 0) { text(I46, L, 62, "CHAMPION", rgba(PAINT, 1)); strcpy(b, "Six tracks, and nobody could catch you."); }
            else { sprintf(b, "%s takes the title", name_of(r[0].name)); text(I26, L, 58, b, rgba(PAINT, 1)); sprintf(b, "You finished %d%s. There's always next season.", mine + 1, suffix(mine + 1)); }
            kerb(L, 72, 250, 6, 1);
        } else { text(I26, L, 58, "Standings", rgba(PAINT, 1)); sprintf(b, "After race %d of %d", champ.raceIdx + 1, CUP); }
        text(T14, L, last ? 97 : 80, b, DIM);
        y = last ? 108 : 94;
        y += table(L, y, tw, r, n, last ? 1 : 2, right);
        if (last) strcpy(b, "Back to title"); else if (champ.raceIdx + 1 >= CUP) strcpy(b, "Final result"); else sprintf(b, "Next: %s", nice(LEVEL_TABLE[ui.cup * CUP + champ.raceIdx + 1].name));
        button(L, y + (last ? 8 : 14), "x", b);
        break;
    }
    case S_RACING: {
        bool done = has_finished(&car), ch = raceMode == M_CHAMP;
        if (!race.finished && !(race.firstFinish > 0 && done)) break;
        Result rs[5];
        Row r[5];
        int n = sorted_results(rs), pr = 0;
        char b[96];
        memset(r, 0, sizeof r);
        for (int i = 0; i < n; i++) {
            r[i].name = rs[i].name; r[i].color = rs[i].color; r[i].me = rs[i].player;
            if (rs[i].player) pr = i + 1;
            strcpy(r[i].col[0], isfinite(rs[i].time) ? time_str(rs[i].time) : "Did not finish");
            if (ch && race.finished) for (int k = 0; k < champ.nEntry; k++) if (!strcmp(champ.e[k].name, rs[i].name)) sprintf(r[i].col[1], "+%d", champ.e[k].last);
        }
        int tw = 300, right[] = { ch ? tw - 62 : tw - 12, tw - 12 }, x = (SW - tw) / 2 - 14, h = 88 + n * 23 + 36;
        y = (SH - h) / 2;
        rect(x, y, tw + 28, h, rgba(0x090a0c, 0.85));
        x += 14; y += 32;
        if (pr == 1) strcpy(b, "You win"); else sprintf(b, "You finished %d%s", pr, suffix(pr));
        text(I26, x, y, b, rgba(PAINT, 1));
        y += 20;
        if (race.newRecord) sprintf(b, "%s. New lap record: %s", nice(LEVEL_TABLE[level].name), time_str(race.best)); else strcpy(b, nice(LEVEL_TABLE[level].name));
        text(T14, x, y, b, DIM);
        y += 14;
        y += table(x, y, tw, r, n, ch ? 2 : 1, right);
        if (race.finished) { button(x, y + 9, "x", "Continue"); if (!ch) { int q = x + 170; key(q, y + 26, "t"); text(I18, q + 19, y + 28, "Again", DIM); } }
        else { button(x, y + 9, "x", "Skip"); sprintf(b, "Waiting for the others, %d s", (int)MAXV(0, ceil((finish_window() - now_ms() + race.firstFinish) / 1000))); text(T14, x + 110, y + 26, b, DIM); }
        break;
    }
    }
}

// ── race display
static struct { char t[96]; double until, a; } toastS;
static void toast(const char *t, double ms) { snprintf(toastS.t, sizeof toastS.t, "%s", t); toastS.until = now_ms() + ms; }
static void draw_hud(double dt) {
    if (gameState == S_RACING && !race.finished) {
        char b[64];
        bool done = has_finished(&car);
        double now = now_ms();
        u32 c = race.playerPos == 1 ? rgba(AMBER, 1) : rgba(PAINT, 1), white = rgba(PAINT, 1);
        bool solo = trial();
        double w = 0;
        if (solo) {
            sprintf(b, "%d", race.lap + 1);
            w = shade(T14, 12, 22, "Lap ", white); shade(I18, 12 + w, 23, b, white);
            if (trialS.on && trialS.hasGap && race.started) { bool ahead = trialS.gap < 0; sprintf(b, "%c%.2f", ahead ? '-' : '+', fabs(trialS.gap)); shade(I26, 12, 50, b, ahead ? rgba(0x8dff9e, 1) : rgba(WARN, 1)); }
        } else {
        sprintf(b, "%d", race.playerPos);
        w = shade(I46, 10, 42, b, c);
        shade(I18, 12 + w, 22, suffix(race.playerPos), c);
        w = shade(T14, 12, 61, "Lap ", white);
        sprintf(b, "%d/%d", MINV(race.lap + 1, race.totalLaps), race.totalLaps);
        shade(I18, 12 + w, 62, b, white);
        // running order
        struct { const char *n; double p; u32 c; bool me; } a[5], t;
        int n = 1 + nAi, y = 80;
        for (int i = 0; i < n; i++) {
            Car *o = i ? &ai[i - 1] : &car;
            a[i].n = o->name; a[i].c = o->color; a[i].me = !i; a[i].p = i ? progress_of(o->pathIdx, o->lap) : progress_of(playerPathIdx, race.lap);
            int f = -1;
            for (int k = 0; k < race.nResult; k++) if (race.results[k].c == o) f = k;
            if (f >= 0) a[i].p = 1000 - f; else if (!race.started && a[i].p > 0.5 && a[i].p < 1) a[i].p -= 1;
            for (int j = i; j > 0 && a[j].p > a[j - 1].p; j--) { t = a[j]; a[j] = a[j - 1]; a[j - 1] = t; }
        }
        for (int i = 0; i < n; i++, y += 14) { skewed(12, y - 9, 3, 11, 2, rgba(a[i].c, 1)); shade(a[i].me ? B11 : T11, 20, y, name_of(a[i].n), a[i].me ? white : DIM); }
        }
        // times
        shader_(I26, 470, 27, (solo ? lap_str : time_str)(race.started && !done ? now - race.lapStart : 0), white);
        const char *t1 = isfinite(race.best) ? (solo ? lap_str : time_str)(race.best) : "-", *t2 = solo ? bestLap >= 0 ? lap_str(laps[bestLap].time) : "-" : isfinite(opt.records[level]) ? time_str(opt.records[level]) : "-";
        double tw = MAXV(textw(T11, t1), textw(T11, t2));
        for (int i = 0; i < 2; i++) { shader_(T11, 470, 43 + i * 13, i ? t2 : t1, white); shader_(T11, 470 - tw - 7, 43 + i * 13, i ? solo ? "Ghost" : "Record" : solo ? "This run" : "Best", DIM); }
        // speed
        double v = clampd(fabs(car.speed) / car.maxSpeed, 0, 1);
        skewed(12, 260, 110, 4, 2, rgba(0, 0.45));
        skewed(12, 260, (int)(MINV(v, 0.62) * 110), 4, 2, white);
        if (v > 0.62) skewed(12 + 68, 260, (int)((MINV(v, 0.8) - 0.62) * 110), 4, 2, rgba(AMBER, 1));
        if (v > 0.8) skewed(12 + 88, 260, (int)((v - 0.8) * 110), 4, 2, rgba(0xe0601f, 1));
        sprintf(b, "%d", (int)(hypot(car.vx, car.vy) * KMH + 0.5));
        w = shade(I46, 11, 254, b, white);
        shade(T11, 16 + w, 253, "km/h", DIM);
        // fuel, tyres and bodywork; large while the crew is at work
        if (pitting()) {
            static const char *N[] = { "Fuel", "Tyres", "Body" };
            double q[] = { car.fuel, car.tyres, car.armour };
            bool big = in_lane(&car) && in_box(&car) && !(car.wreck > 0);
            for (int i = 0; i < 3; i++) {
                int x = 12, y = big ? 158 + i * 17 : 160 + i * 14, bw = big ? 92 : 58;
                u32 k = q[i] < 26 ? rgba(WARN, 1) : q[i] < 50 ? rgba(AMBER, 1) : q[i] >= 99.5 && big ? rgba(0x8dff9e, 1) : white;
                if (big && !i) rect(0, y - 14, 148, 56, rgba(TAR, 0.7));
                shade(T11, x, y, N[i], q[i] < 26 && fmod(gtime, 0.6) < 0.3 ? rgba(WARN, 1) : DIM);
                skewed(x + 34, y - 7, bw, 5, 2, rgba(0, 0.45)); skewed(x + 34, y - 7, (int)(bw * q[i] / 100), 5, 2, k);
            }
            if (big && car.full) centred(I26, 84, "Go!", rgba(0x8dff9e, 1));
        }
        // weapons
        if (car.armed) {
            enum { AX = 155, BW = 34 };
            bool warn = lockOn.on;
            shade(T11, AX, 264, "Armour", warn ? rgba(WARN, 1) : DIM);
            skewed(AX + 42, 257, 128, 5, 2, rgba(0, 0.45));
            skewed(AX + 42, 257, (int)(128 * car.armour / 100), 5, 2, car.armour < 45 ? rgba(WARN, 1) : white);
            for (int i = 0; i < NWEAPON; i++) {
                int x = AX + i * (BW + 1);
                double k = car.ammo[i] ? 1 : 0.4;
                rect(x, 228, BW, 22, i == car.weapon ? rgba(RED, k) : rgba(TAR, 0.5 * k));
                picture(PIC_ICON + i, x + 2, 230, rgba(0xffffff, k));
                sprintf(b, "%d", car.ammo[i]);
                text(I13, x + 23, 244, b, rgba(PAINT, k));
            }
            centred(I13, 222, warn ? "Missile incoming" : car.wreck > 0 ? "Wrecked" : WEAPONS[car.weapon].name, warn ? rgba(WARN, 1) : white);
        }
        // map
        enum { MX = 402, MY = 196 };
        picture(PIC_MAP + level * 2 + 1, MX + 1, MY + 1, rgba(0, 0.5)); picture(PIC_MAP + level * 2 + 1, MX, MY, rgba(PAINT, 0.95));
        const float k = MAP_TABLE[level].k, ox = MAP_TABLE[level].ox, oy = MAP_TABLE[level].oy;
        if (ghostShown) disc(MX + (int)(ghostCar.col * k + ox + 0.5), MY + (int)(ghostCar.row * k + oy + 0.5), 3, rgba(0xc8e4ff, 0.8));
        for (int i = nAi; i >= 0; i--) {
            Car *o = i ? &ai[i - 1] : &car;
            int px = MX + (int)(o->col * k + ox + 0.5), py = MY + (int)(o->row * k + oy + 0.5), rr = i ? 3 : 4;
            disc(px, py, rr + 1, i ? rgba(0x0a0b0d, 0.9) : rgba(0xffffff, 1)); disc(px, py, rr, rgba(o->color, 1));
        }
        // messages in the middle
        if (counting_down()) {
            if (countdown.lights) { sprintf(b, "%d", 4 - countdown.lights); centred(I46, 106, b, white); }
            else {
                centred(I26, 84, nice(LEVEL_TABLE[level].name), white);
                if (raceMode == M_CHAMP) sprintf(b, "Race %d of %d, %d laps", champ.raceIdx + 1, CUP, race.totalLaps); else if (solo) { if (bestLap >= 0) sprintf(b, "Beat %s", lap_str(laps[bestLap].time)); else strcpy(b, "Time trial"); } else sprintf(b, "%d laps", race.totalLaps);
                centred(T14, 104, b, white);
            }
        } else if (countdown.active && countdown.go) centred(I46, 106, "Go!", rgba(0x8dff9e, clampd((now - countdown.goTime) / 120, 0, 1)));
        else if (!done && race.firstFinish > 0) { centred(T14, 70, "Finish within", white); sprintf(b, "%.1f", MAXV(0, (finish_window() - now + race.firstFinish) / 1000)); centred(I46, 112, b, rgba(WARN, 1)); }
        else if (wrongWay.show && !done) centred(I26, 92, "Wrong way", rgba(WARN, 1));
    }
    toastS.a = clampd(toastS.a + (now_ms() < toastS.until ? dt : -dt) * 4, 0, 1);
    if (toastS.a > 0 && gameState != S_LOADING) {
        int w = (int)textw(T14, toastS.t) + 24, y = gameState == S_RACING ? 128 : 214;
        rect((SW - w) / 2, y, w, 22, rgba(TAR, 0.82 * toastS.a));
        text(T14, (SW - w) / 2 + 12, y + 16, toastS.t, rgba(PAINT, toastS.a));
    }
}
