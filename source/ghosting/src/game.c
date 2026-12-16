/* GHOSTING - a tiny Game Boy-style platformer where LCD ghosting is solid.
   Game core: rooms, physics, trails, death echoes, stars, room editor, drawing.
   Platform layers (Windows, WebAssembly, tests) drive it through game.h. */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "game.h"

#define WET 45          /* frames before a fresh trail hardens */
#define FADE 60         /* frames a trail lingers (non-solid) after its solid phase */
#define RUN_SOLID 60    /* run trails are weak: solid for one second only */
#define PW 6            /* player size */
#define PH 8
#define MAXE 12         /* enemies per room */
#define PATHMAX 20000   /* recorded positions per attempt */
#include "levels.h"

uint8_t g_fb[SW * SH];
int g_quit, g_palette, g_lang, g_mute, g_music, g_touch;   /* g_touch: 0 keyboard, 1 touch screen, 2 browser keyboard */

enum { T_EMPTY, T_WALL, T_SPIKE, T_STATIC };
enum { ST_BOOT, ST_TITLE, ST_PLAY, ST_DEAD, ST_WIN, ST_END, ST_EDIT, ST_EDITMENU };
enum { E_WALKER, E_HFLY, E_VFLY };

typedef struct { uint16_t t, d; uint8_t on; } Ghost;   /* on = owner (1 = player, 2+ = enemies), 0 = none */
typedef struct { int type, x, y, dir, id; float fx, fy, vy; } Enemy;

/* progress */
static int unlocked = 1;
static uint8_t stars[64];
static char custom_code[512];

/* the room being played */
static char cmap[TH][TW + 1];
static int csolid, cpar, testing;
static const char *chint[2];
static uint8_t tiles[TH][TW];
static Ghost gh[SW * SH];
static uint8_t echo[SW * SH];                 /* the last failed attempt's footprints: one-way platforms */
static int16_t pathx[PATHMAX], pathy[PATHMAX];
static int pathn, trailpx, deaths;
static Enemy en[MAXE];
static int nen;
static int px, py, pground, pface = 1, coyote, jbuf, prun, down;
static float pfx, pfy, pvx, pvy;
static int doorx, doory;

/* flow */
static int state, timer, room, frame, just_died, shake, fadein, wonstars, menurow;
static int sel;
static unsigned prevb;

/* editor */
static char emap[TH][TW + 1];
static int ebattery, ecx = 9, ecy = 8, etool = 1, eheld, emsgt, msel, edirty;
static const char *emsg;

static const char *T(const char *en_, const char *tr) { return g_lang ? tr : en_; }

/* =================================================================== world */
static int tile_px(int x, int y) {
    if (x < 0 || x >= SW || y < HUDH) return T_WALL;
    if (y >= SH) return T_EMPTY;
    return tiles[(y - HUDH) / 8][x / 8];
}
static int ghost_solid(const Ghost *g) { return g->on && g->t >= WET && g->t < WET + g->d; }
static int solid_px(int x, int y, int ign) {   /* ign: owner whose trails are ignored */
    if (tile_px(x, y) == T_WALL) return 1;
    if (y >= SH) return 0;
    const Ghost *g = &gh[y * SW + x];
    return g->on != ign && ghost_solid(g);
}
static int box_free(int x, int y) {
    for (int j = 0; j < PH; j++) for (int i = 0; i < PW; i++) if (solid_px(x + i, y + j, 0)) return 0;
    return 1;
}
static int echo_row(int x, int y) {            /* any echo pixel under a player standing at column x? */
    if (y < HUDH || y >= SH) return 0;
    for (int i = 0; i < PW; i++) if (x + i >= 0 && x + i < SW && echo[y * SW + x + i]) return 1;
    return 0;
}
static void rec(void) {                       /* remember every pixel step so echoes have no gaps */
    if (pathn && pathx[pathn - 1] == px && pathy[pathn - 1] == py) return;
    if (pathn < PATHMAX) { pathx[pathn] = (int16_t)px; pathy[pathn] = (int16_t)py; pathn++; }
}
static int supported(int x, int y) { return !box_free(x, y + 1) || (!down && echo_row(x, y + PH)); }
static int en_free(const Enemy *e, int x, int y) {   /* enemies ignore their own trails and avoid static */
    for (int j = 0; j < 8; j++) for (int i = 0; i < 8; i++)
        if (solid_px(x + i, y + j, e->id) || tile_px(x + i, y + j) == T_STATIC) return 0;
    return 1;
}
/* every pixel a mover leaves becomes a trail; whatever it touches is wiped */
static void stamp(int ox, int oy, int nx, int ny, int w, int h, int id, int d) {
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
        int x = ox + i, y = oy + j;
        if (x >= nx && x < nx + w && y >= ny && y < ny + h) continue;
        if (x < 0 || x >= SW || y < HUDH || y >= SH) continue;
        int t = tile_px(x, y);
        if (t == T_EMPTY || t == T_SPIKE) {
            Ghost *g = &gh[y * SW + x]; g->on = (uint8_t)id; g->t = 0; g->d = (uint16_t)d;
            if (id == 1) trailpx++;
        }
    }
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
        int x = nx + i, y = ny + j;
        if (x >= 0 && x < SW && y >= 0 && y < SH) gh[y * SW + x].on = 0;
    }
}

/* parse a room map into tiles, enemies, start and exit */
static void parse_map(char m[TH][TW + 1], int spawn) {
    nen = 0;
    for (int r = 0; r < TH; r++) for (int c = 0; c < TW; c++) {
        char ch = m[r][c]; int t = T_EMPTY;
        if (ch == '#') t = T_WALL; else if (ch == '^') t = T_SPIKE; else if (ch == ':') t = T_STATIC;
        else if (ch == 'P') { if (spawn) { px = c * 8 + 1; py = HUDH + r * 8; } }
        else if (ch == 'E') { doorx = c * 8; doory = HUDH + r * 8; }
        else if (ch && strchr("wWfFvV", ch) && nen < MAXE) {
            Enemy *e = &en[nen]; memset(e, 0, sizeof *e);
            e->type = (ch == 'w' || ch == 'W') ? E_WALKER : (ch == 'f' || ch == 'F') ? E_HFLY : E_VFLY;
            e->dir = (ch == 'w' || ch == 'f' || ch == 'v') ? -1 : 1;
            e->x = c * 8; e->y = HUDH + r * 8; e->id = 2 + nen++;
        }
        tiles[r][c] = (uint8_t)t;
    }
}
/* fresh = arriving in the room (clears the echo); otherwise a retry that keeps it */
static void start_map(int fresh) {
    memset(gh, 0, sizeof gh);
    if (fresh) { memset(echo, 0, sizeof echo); deaths = 0; }
    parse_map(cmap, 1);
    pfx = pfy = pvx = pvy = 0; pground = 0; pface = 1; coyote = jbuf = 0;
    pathn = 0; trailpx = 0;
    state = ST_PLAY; timer = 0; fadein = fresh;
}
static void load_room(int n, int fresh) {
    room = n; testing = 0;
    for (int r = 0; r < TH; r++) memcpy(cmap[r], rooms[n].map[r], TW + 1);
    csolid = rooms[n].solid_frames; cpar = rooms[n].par;
    chint[0] = rooms[n].hint[0]; chint[1] = rooms[n].hint[1];
    start_map(fresh);
}
static void load_custom(void) {
    testing = 1;
    memcpy(cmap, emap, sizeof cmap);
    csolid = ebattery ? 720 : 240; cpar = 0;
    chint[0] = "TEST  START: EDITOR"; chint[1] = "TEST  START: EDITOR";
    start_map(1);
}
/* the failed attempt's footprints become the echo: a one-way line wherever the player's feet were */
static void build_echo(void) {
    memset(echo, 0, sizeof echo);
    for (int k = 0; k < pathn; k++) {
        int y = pathy[k] + PH;
        if (y < HUDH || y >= SH) continue;
        for (int i = 0; i < PW; i++) {
            int x = pathx[k] + i;
            if (x < 0 || x >= SW) continue;
            int t = tile_px(x, y);
            if (t == T_EMPTY || t == T_STATIC || (t == T_SPIKE && ((y - HUDH) & 7) < 3)) echo[y * SW + x] = 1;
        }
    }
}
static void retry(void) { build_echo(); deaths++; start_map(0); }
static void die(void) { state = ST_DEAD; timer = 0; just_died = 1; shake = 14; plat_sfx(SFX_DIE); }
static int star_for(int t, int par) { return par <= 0 || t <= par ? 3 : t * 4 <= par * 7 ? 2 : 1; }
static void save(void) { plat_save(game_save_string()); }

static void update_player(unsigned b, unsigned pressed) {
    int ox = px, oy = py, wasground = pground;
    float target = 0;
    if (b & BTN_LEFT) target -= 1;
    if (b & BTN_RIGHT) target += 1;
    prun = (b & BTN_B) != 0;
    down = (b & BTN_DOWN) != 0;               /* hold down to drop through echoes */
    if (target != 0) pface = target > 0 ? 1 : -1;
    target *= prun ? 1.6f : 1.0f;
    pvx += (target - pvx) * 0.35f;
    if (target == 0 && pvx > -0.05f && pvx < 0.05f) pvx = 0;

    if (pressed & (BTN_A | BTN_UP)) jbuf = 6; else if (jbuf > 0) jbuf--;
    if (pground) coyote = 6; else if (coyote > 0) coyote--;
    if (jbuf > 0 && coyote > 0) { pvy = -2.95f; jbuf = 0; coyote = 0; pground = 0; plat_sfx(SFX_JUMP); }
    if (!(b & (BTN_A | BTN_UP)) && pvy < -1.0f) pvy = -1.0f;   /* variable jump height */
    pvy += 0.15f; if (pvy > 3.0f) pvy = 3.0f;

    pfx += pvx;
    while (pfx >= 1 || pfx <= -1) {
        int s = pfx > 0 ? 1 : -1; pfx -= s;
        if (box_free(px + s, py)) px += s;
        else if (pground && box_free(px + s, py - 1)) { px += s; py -= 1; }
        else if (pground && box_free(px + s, py - 2)) { px += s; py -= 2; }
        else { pvx = 0; pfx = 0; break; }
        rec();
        if (wasground && pvy >= 0) {
            if (!down) for (int k = 4; k >= 1; k--)                  /* walk up an echo ramp */
                if (echo_row(px, py + PH - k) && box_free(px, py - k)) { py -= k; break; }
            if (!supported(px, py)) {                                /* stick to gentle downward slopes */
                if (box_free(px, py + 1) && supported(px, py + 1)) py += 1;
                else if (box_free(px, py + 1) && box_free(px, py + 2) && supported(px, py + 2)) py += 2;
            }
            rec();
        }
    }
    float fallv = pvy;
    pfy += pvy;
    while (pfy >= 1 || pfy <= -1) {
        int s = pfy > 0 ? 1 : -1; pfy -= s;
        if (s > 0 && !down && echo_row(px, py + PH)) { pvy = 0; pfy = 0; break; }
        if (box_free(px, py + s)) { py += s; rec(); }
        else { pvy = 0; pfy = 0; break; }
    }
    pground = supported(px, py);
    if (pground && !wasground && fallv > 1.2f) plat_sfx(SFX_LAND);

    /* the heart of the game: every pixel the player leaves becomes a trail */
    stamp(ox, oy, px, py, PW, PH, 1, (prun && (pvx > 1.2f || pvx < -1.2f)) ? RUN_SOLID : csolid);

    if (py > SH) { die(); return; }
    for (int j = 0; j < PH; j++) for (int i = 0; i < PW; i++) {
        int x = px + i, y = py + j;
        if (tile_px(x, y) == T_SPIKE && ((y - HUDH) & 7) >= 3) { die(); return; }
    }
    for (int i = 0; i < nen; i++)
        if (px < en[i].x + 7 && px + PW > en[i].x + 1 && py < en[i].y + 7 && py + PH > en[i].y + 1) { die(); return; }
    if (px + PW > doorx + 1 && px < doorx + 7 && py + PH > doory + 1 && py < doory + 8) {
        state = ST_WIN; timer = 0; plat_sfx(SFX_EXIT);
        if (!testing) {
            wonstars = star_for(trailpx, cpar);
            if (wonstars > stars[room]) stars[room] = (uint8_t)wonstars;
            if (room + 2 > unlocked && room + 1 < NROOMS) unlocked = room + 2;
            save();
        }
    }
}

static void update_enemies(void) {
    for (int k = 0; k < nen; k++) {
        Enemy *e = &en[k]; int ox = e->x, oy = e->y;
        if (e->type == E_HFLY || e->type == E_VFLY) {
            e->fx += e->type == E_HFLY ? 0.5f : 0.75f;
            while (e->fx >= 1) {
                e->fx -= 1;
                int nx = e->x + (e->type == E_HFLY ? e->dir : 0), ny = e->y + (e->type == E_VFLY ? e->dir : 0);
                if (en_free(e, nx, ny)) { e->x = nx; e->y = ny; } else { e->dir = -e->dir; break; }
            }
        } else {
            e->vy += 0.15f; if (e->vy > 3.0f) e->vy = 3.0f;
            e->fy += e->vy;
            while (e->fy >= 1) { e->fy -= 1; if (en_free(e, e->x, e->y + 1)) e->y++; else { e->vy = 0; e->fy = 0; break; } }
            if (!en_free(e, e->x, e->y + 1)) {
                e->fx += 0.5f;
                while (e->fx >= 1) {
                    e->fx -= 1;
                    int front = e->dir > 0 ? e->x + 8 : e->x - 1;
                    if (en_free(e, e->x + e->dir, e->y) && solid_px(front, e->y + 8, e->id)) e->x += e->dir;
                    else { e->dir = -e->dir; break; }
                }
            }
            if (e->y > SH) { e->y = SH + 16; continue; }
        }
        stamp(ox, oy, e->x, e->y, 8, 8, e->id, csolid);
    }
}

/* =================================================================== room codes */
/* A room is shared as text: "GH" + version + battery + run-length encoded interior + checksum.
   Symbols use the first 12 characters of a 32-character alphabet without I, L, O, U;
   run lengths use the other 20 as base-20 digits. */
static const char SYMS[] = ".#^:PEwWfFvV";
static const char B32[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
#define CELLS (15 * 18)
static void encode_room(char m[TH][TW + 1], int battery, char *out, int max) {
    int n = 0, sum = 0;
    char cells[CELLS];
    for (int r = 0; r < 15; r++) for (int c = 0; c < 18; c++) {
        const char *p = strchr(SYMS, m[r + 1][c + 1]);
        cells[r * 18 + c] = (char)(p && *p ? p - SYMS : 0);
    }
    out[n++] = 'G'; out[n++] = 'H'; out[n++] = '-'; out[n++] = B32[1]; out[n++] = B32[battery & 1];
    for (int i = 0; i < CELLS && n < max - 8;) {
        int j = i; while (j < CELLS && cells[j] == cells[i]) j++;
        int run = j - i - 1;
        out[n++] = B32[(int)cells[i]];
        if (run >= 20) out[n++] = B32[12 + run / 20];
        if (run > 0) out[n++] = B32[12 + run % 20];
        i = j;
    }
    for (int i = 0; i < CELLS; i++) sum += (i % 7 + 1) * cells[i];
    out[n++] = B32[(sum + battery) % 32]; out[n] = 0;
}
static int b32val(char ch) {
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
    if (ch == 'O') ch = '0';
    if (ch == 'I' || ch == 'L') ch = '1';
    const char *p = strchr(B32, ch);
    return ch && p ? (int)(p - B32) : -1;
}
static int decode_at(const char *g, char m[TH][TW + 1], int *battery) {
    int v[600], n = 0;
    for (g += 2; *g && n < 600; g++) { int x = b32val(*g); if (x >= 0) v[n++] = x; else if (*g != '-' && *g != ' ' && *g != '\n' && *g != '\r') break; }
    if (n < 4 || v[0] != 1 || v[1] > 1) return 0;
    char cells[CELLS]; int k = 0, i = 2, sum = 0;
    while (i < n - 1 && k < CELLS) {
        if (v[i] >= 12) return 0;
        int sym = v[i++], run = 0;
        while (i < n - 1 && v[i] >= 12) run = run * 20 + (v[i++] - 12);
        if (k + run + 1 > CELLS) return 0;
        for (int r = 0; r <= run; r++) cells[k++] = (char)sym;
    }
    if (k != CELLS || i != n - 1) return 0;
    for (int c = 0; c < CELLS; c++) sum += (c % 7 + 1) * cells[c];
    if ((sum + v[1]) % 32 != v[n - 1]) return 0;
    int np = 0, ne = 0, nm = 0;
    for (int c = 0; c < CELLS; c++) { np += cells[c] == 4; ne += cells[c] == 5; nm += cells[c] >= 6; }
    if (np != 1 || ne != 1 || nm > MAXE) return 0;
    for (int r = 0; r < TH; r++) for (int c = 0; c < TW; c++)
        m[r][c] = (r == 0 || c == 0 || r == TH - 1 || c == TW - 1) ? '#' : SYMS[(int)cells[(r - 1) * 18 + c - 1]];
    for (int r = 0; r < TH; r++) m[r][TW] = 0;
    *battery = v[1];
    return 1;
}
/* the code may arrive inside a message ("GHOSTING: GH-1..."): try every "GH" until one decodes */
static int decode_room(const char *s, char m[TH][TW + 1], int *battery) {
    for (const char *g = s; *g; g++)
        if ((g[0] == 'G' || g[0] == 'g') && (g[1] == 'H' || g[1] == 'h') && decode_at(g, m, battery)) return 1;
    return 0;
}

/* =================================================================== save */
const char *game_save_string(void) {
    static char s[700];
    int n = snprintf(s, sizeof s, "G2|u%d|p%d|m%d|l%d|s", unlocked, g_palette, g_mute, g_lang);
    for (int i = 0; i < NROOMS && n < (int)sizeof s - 2; i++) s[n++] = (char)('0' + stars[i]);
    snprintf(s + n, sizeof s - n, "|c%s", custom_code);
    return s;
}
int game_load_save(const char *s) {
    if (!s || strncmp(s, "G2|", 3)) return 0;
    for (const char *p = s + 2; p && *p; p = strchr(p + 1, '|')) {
        const char *f = p + 1;
        switch (*f) {
        case 'u': unlocked = atoi(f + 1); break;
        case 'p': g_palette = atoi(f + 1) % 3; break;
        case 'm': g_mute = atoi(f + 1) % 3; break;
        case 'l': g_lang = atoi(f + 1) & 1; break;
        case 's': for (int i = 0; i < NROOMS && f[1 + i] >= '0' && f[1 + i] <= '3'; i++) stars[i] = (uint8_t)(f[1 + i] - '0'); break;
        case 'c': { int i = 0; for (f++; *f && *f != '|' && i < (int)sizeof custom_code - 1; f++) custom_code[i++] = *f; custom_code[i] = 0; } break;
        }
    }
    if (unlocked < 1) unlocked = 1;
    if (unlocked > NROOMS) unlocked = NROOMS;
    if (g_palette < 0) g_palette = 0;
    return 1;
}
int game_room_count(void) { return NROOMS; }
int game_just_died(void) { int d = just_died; just_died = 0; return d; }
int game_on_title(void) { return state == ST_TITLE || state == ST_BOOT; }

/* =================================================================== editor */
static const char TOOLS[] = ".#^:PEwfv";
static const char *tool_name(int t) {
    static const char *en_[] = { "ERASE", "WALL", "SPIKES", "STATIC", "START", "EXIT", "WALKER", "FLYER <>", "FLYER ^V" };
    static const char *tr[] = { "SIL", "DUVAR", "DIKEN", "PARAZIT", "BASLANGIC", "CIKIS", "YURUYEN", "UCAN <>", "UCAN ^V" };
    return g_lang ? tr[t] : en_[t];
}
static void edit_default(void) {
    for (int r = 0; r < TH; r++) {
        for (int c = 0; c < TW; c++) emap[r][c] = (r == 0 || c == 0 || r == TH - 1 || c == TW - 1) ? '#' : '.';
        emap[r][TW] = 0;
    }
    emap[15][2] = 'P'; emap[15][17] = 'E'; ebattery = 0;
}
static void edit_message(const char *m) { emsg = m; emsgt = 150; }
static void edit_paint(int first) {
    char tool = TOOLS[etool], *cell = &emap[ecy][ecx];
    if (tool == 'P' || tool == 'E') {
        for (int r = 1; r < TH - 1; r++) for (int c = 1; c < TW - 1; c++) if (emap[r][c] == tool) emap[r][c] = '.';
        *cell = tool;
    } else if (tool == 'w' || tool == 'f' || tool == 'v') {
        if (*cell == tool || *cell == tool - 32) { if (first) *cell = (char)(*cell ^ 32); }   /* tap again: flip direction */
        else {
            int ne = 0;
            for (int r = 1; r < TH - 1; r++) for (int c = 1; c < TW - 1; c++) ne += strchr("wWfFvV", emap[r][c]) && emap[r][c];
            if (ne >= MAXE) { if (first) edit_message(T("TOO MANY CREATURES", "COK FAZLA YARATIK")); return; }
            if (*cell == 'P' || *cell == 'E') return;
            *cell = tool;
        }
    } else {
        if (*cell == 'P' || *cell == 'E') return;
        *cell = tool;
    }
    edirty = 1;
}
static int edit_has(char ch) {
    for (int r = 1; r < TH - 1; r++) for (int c = 1; c < TW - 1; c++) if (emap[r][c] == ch) return 1;
    return 0;
}
static void edit_store(void) { encode_room(emap, ebattery, custom_code, sizeof custom_code); save(); edirty = 0; }
static void edit_enter(void) {
    int b = 0;
    if (!custom_code[0] || !decode_room(custom_code, emap, &b)) edit_default(); else ebattery = b;
    state = ST_EDIT; timer = 0; eheld = 0;
}
static void edit_update(unsigned b, unsigned pressed) {
    static const unsigned dirs[4] = { BTN_LEFT, BTN_RIGHT, BTN_UP, BTN_DOWN };
    unsigned d = b & (BTN_LEFT | BTN_RIGHT | BTN_UP | BTN_DOWN);
    eheld = d ? eheld + 1 : 0;
    int moved = 0;
    for (int i = 0; i < 4; i++) if ((pressed & dirs[i]) || ((b & dirs[i]) && eheld > 14 && (eheld & 3) == 0)) {
        int nx = ecx + (i == 0 ? -1 : i == 1 ? 1 : 0), ny = ecy + (i == 2 ? -1 : i == 3 ? 1 : 0);
        if (nx >= 1 && nx <= TW - 2 && ny >= 1 && ny <= TH - 2) { ecx = nx; ecy = ny; moved = 1; }
    }
    if (pressed & BTN_B) { etool = (etool + 1) % (int)strlen(TOOLS); plat_sfx(SFX_MENU); edit_message(tool_name(etool)); }
    if ((pressed & BTN_A) || ((b & BTN_A) && moved)) edit_paint((pressed & BTN_A) != 0);
    if (pressed & BTN_RESET) {
        if (!edit_has('P') || !edit_has('E')) edit_message(T("NEEDS START AND EXIT", "BASLANGIC VE CIKIS GEREK"));
        else { edit_store(); load_custom(); }
    }
    if (pressed & (BTN_START | BTN_ESC)) { state = ST_EDITMENU; msel = 0; plat_sfx(SFX_MENU); }
}
/* a room code typed or pasted by the player (may arrive later, from a dialog) */
void game_receive_code(const char *code) {
    int bat = 0;
    if (state != ST_EDIT && state != ST_EDITMENU) return;
    state = ST_EDIT;
    if (decode_room(code, emap, &bat)) { ebattery = bat; edit_store(); edit_message(T("ROOM LOADED", "ODA YUKLENDI")); plat_sfx(SFX_EXIT); }
    else if (code[0]) edit_message(T("CODE NOT VALID", "KOD GECERSIZ"));
}
static void editmenu_update(unsigned pressed) {
    if ((pressed & BTN_UP) && msel > 0) { msel--; plat_sfx(SFX_MENU); }
    if ((pressed & BTN_DOWN) && msel < 5) { msel++; plat_sfx(SFX_MENU); }
    if (pressed & (BTN_B | BTN_ESC | BTN_START)) { state = ST_EDIT; return; }
    if (!(pressed & BTN_A)) return;
    char buf[600];
    switch (msel) {
    case 0:
        if (!edit_has('P') || !edit_has('E')) { state = ST_EDIT; edit_message(T("NEEDS START AND EXIT", "BASLANGIC VE CIKIS GEREK")); }
        else { edit_store(); load_custom(); }
        break;
    case 1: {
        edit_store();
        int r = plat_share(custom_code);
        state = ST_EDIT;
        edit_message(r == 2 ? T("SHARED", "PAYLASILDI") : r ? T("CODE COPIED", "KOD KOPYALANDI") : T("COULD NOT SHARE", "PAYLASILAMADI"));
        break; }
    case 2: {
        int n = plat_request_code(buf, sizeof buf - 1);
        state = ST_EDIT;
        if (n > 0) { buf[n] = 0; game_receive_code(buf); }   /* n < 0: the platform answers later */
        break; }
    case 3: ebattery ^= 1; edirty = 1; break;
    case 4: edit_default(); edirty = 1; state = ST_EDIT; edit_message(T("CLEARED", "TEMIZLENDI")); break;
    case 5: edit_store(); state = ST_TITLE; timer = 0; menurow = 1; break;
    }
}

/* =================================================================== flow */
void game_init(void) {
    state = ST_BOOT; timer = 0; sel = unlocked - 1; menurow = 0;
    edit_default();
}
static void to_title(void) { state = ST_TITLE; timer = 0; }

void game_update(unsigned b) {
    unsigned pressed = b & ~prevb; prevb = b; frame++; timer++;
    if (shake > 0) shake--;
    if (emsgt > 0) emsgt--;
    if (pressed & BTN_PAL) { g_palette = (g_palette + 1) % 3; save(); }
    if (pressed & BTN_LANG) { g_lang ^= 1; save(); }
    if (pressed & BTN_MUTE) { g_mute = (g_mute + 1) % 3; save(); }
    int playing = state == ST_PLAY || state == ST_DEAD || state == ST_WIN;
    g_music = (state == ST_END || state == ST_BOOT) ? 2 : (playing && csolid > 300) ? 1 : 0;
    switch (state) {
    case ST_BOOT:
        if (timer == 56) plat_sfx(SFX_BOOT);
        if (timer > 130 || (timer > 8 && (pressed & (BTN_A | BTN_START | BTN_B)))) to_title();
        break;
    case ST_TITLE:
        if (pressed & BTN_ESC) g_quit = 1;
        if ((pressed & BTN_UP) && menurow > 0) { menurow--; plat_sfx(SFX_MENU); }
        if ((pressed & BTN_DOWN) && menurow < 1) { menurow++; plat_sfx(SFX_MENU); }
        if (menurow == 0) {
            if ((pressed & BTN_LEFT) && sel > 0) { sel--; plat_sfx(SFX_MENU); }
            if ((pressed & BTN_RIGHT) && sel < unlocked - 1) { sel++; plat_sfx(SFX_MENU); }
        }
        if (pressed & (BTN_A | BTN_START)) { plat_sfx(SFX_EXIT); if (menurow == 0) load_room(sel, 1); else edit_enter(); }
        break;
    case ST_PLAY:
        if (pressed & (BTN_ESC | BTN_START)) { if (testing) { state = ST_EDIT; timer = 0; } else { to_title(); sel = room; menurow = 0; } break; }
        if (pressed & BTN_RESET) { start_map(1); break; }   /* a clean restart: only deaths leave echoes */
        for (int i = 0; i < SW * SH; i++) if (gh[i].on && ++gh[i].t >= WET + gh[i].d + FADE) gh[i].on = 0;
        update_enemies();
        update_player(b, pressed);
        break;
    case ST_DEAD: if (timer > 36) retry(); break;
    case ST_WIN:
        if (testing) { if (timer > 40) { state = ST_EDIT; timer = 0; edit_message(T("BEATABLE! READY TO SHARE", "GECILEBILIR! PAYLASABILIRSIN")); } break; }
        if (timer == 24 || (timer == 36 && wonstars >= 2) || (timer == 48 && wonstars >= 3)) plat_sfx(SFX_STAR);
        if (timer > 110 || (timer > 40 && (pressed & (BTN_A | BTN_START)))) {
            if (room + 1 < NROOMS) load_room(room + 1, 1); else { state = ST_END; timer = 0; }
        }
        break;
    case ST_END:
        if (timer > 150 && (pressed & (BTN_A | BTN_START | BTN_ESC))) { to_title(); sel = 0; menurow = 0; }
        break;
    case ST_EDIT: edit_update(b, pressed); break;
    case ST_EDITMENU: editmenu_update(pressed); break;
    }
}

/* =================================================================== drawing */
static void pset(int x, int y, int c) { if ((unsigned)x < SW && (unsigned)y < SH) g_fb[y * SW + x] = (uint8_t)c; }
static void rect(int x, int y, int w, int h, int c) { for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) pset(x + i, y + j, c); }
static void frame_box(int x, int y, int w, int h, int c) { rect(x, y, w, 1, c); rect(x, y + h - 1, w, 1, c); rect(x, y, 1, h, c); rect(x + w - 1, y, 1, h, c); }

static const char *glyph(char ch) {
    switch (ch) {
    case 'A': return "010101111101101"; case 'B': return "110101110101110"; case 'C': return "011100100100011";
    case 'D': return "110101101101110"; case 'E': return "111100110100111"; case 'F': return "111100110100100";
    case 'G': return "011100101101011"; case 'H': return "101101111101101"; case 'I': return "111010010010111";
    case 'J': return "001001001101010"; case 'K': return "101101110101101"; case 'L': return "100100100100111";
    case 'M': return "101111111101101"; case 'N': return "110101101101101"; case 'O': return "010101101101010";
    case 'P': return "110101110100100"; case 'Q': return "010101101110011"; case 'R': return "110101110101101";
    case 'S': return "011100010001110"; case 'T': return "111010010010010"; case 'U': return "101101101101111";
    case 'V': return "101101101101010"; case 'W': return "101101111111101"; case 'X': return "101101010101101";
    case 'Y': return "101101010010010"; case 'Z': return "111001010100111";
    case '0': return "111101101101111"; case '1': return "010110010010111"; case '2': return "110001010100111";
    case '3': return "110001010001110"; case '4': return "101101111001001"; case '5': return "111100110001110";
    case '6': return "011100111101111"; case '7': return "111001010010010"; case '8': return "111101111101111";
    case '9': return "111101111001110";
    case '.': return "000000000000010"; case ',': return "000000000010100"; case '!': return "010010010000010";
    case ':': return "000010000010000"; case '-': return "000000111000000"; case '/': return "001001010100100";
    case '\'': return "010010000000000"; case '+': return "000010111010000"; case '?': return "110001010000010";
    case '<': return "001010100010001"; case '>': return "100010001010100"; case '^': return "010101000000000";
    case '*': return "000101010101000";
    }
    return "000000000000000";
}
static int text(int x, int y, const char *s, int c, int sc) {
    for (; *s; s++, x += 4 * sc) {
        const char *g = glyph(*s);
        for (int j = 0; j < 5; j++) for (int i = 0; i < 3; i++) if (g[j * 3 + i] == '1') rect(x + i * sc, y + j * sc, sc, sc, c);
    }
    return x;
}
static int text_w(const char *s, int sc) { return (int)strlen(s) * 4 * sc - sc; }
static void ctext(int y, const char *s, int c, int sc) { text((SW - text_w(s, sc)) / 2, y, s, c, sc); }

static void draw_star(int x, int y, int filled, int c) {
    static const char *s[9] = { "....#....", "...###...", "...###...", "#########", ".#######.", "..#####..", "..##.##..", ".##...##.", ".#.....#." };
    for (int j = 0; j < 9; j++) for (int i = 0; i < 9; i++) if (s[j][i] == '#') {
        int edge = j == 0 || i == 0 || i == 8 || j == 8 || s[j][i - 1] != '#' || s[j][i + 1] != '#' || (j > 0 && s[j - 1][i] != '#') || (j < 8 && s[j + 1][i] != '#');
        if (filled || edge) pset(x + i, y + j, c);
    }
}
static void draw_stars(int cx, int y, int n, int c) { for (int i = 0; i < 3; i++) draw_star(cx - 16 + i * 11, y, i < n, c); }

static void draw_tiles(void) {
    for (int r = 0; r < TH; r++) for (int c = 0; c < TW; c++) {
        int x = c * 8, y = HUDH + r * 8, t = tiles[r][c];
        if (t == T_WALL) { rect(x, y, 8, 8, 3); pset(x + 2, y + 2, 2); pset(x + 5, y + 5, 2); }
        else if (t == T_STATIC) { for (int j = 0; j < 8; j++) for (int i = 0; i < 8; i++) if (((i + j * 3 + (frame / 6) * 5) & 7) == 0 && (j & 1)) pset(x + i, y + j, 1); }
        else if (t == T_SPIKE) { for (int j = 3; j < 8; j++) for (int i = 0; i < 8; i++) { int k = i & 3; if (k == 1 || k == 2 || j >= 6) pset(x + i, y + j, 3); } }
    }
}
static void draw_door(int x, int y) {
    rect(x + 1, y, 6, 8, 3); rect(x + 2, y + 1, 4, 7, (frame >> 4) & 1 ? 1 : 0); pset(x + 4, y + 4, 3);
}
static void draw_room(void) {
    memset(g_fb, 0, sizeof g_fb);
    draw_tiles();
    for (int i = HUDH * SW; i < SW * SH; i++) if (echo[i]) {   /* echo: a shimmering dotted line */
        int x = i % SW;
        g_fb[i] = (uint8_t)(((x + (frame >> 3)) % 3) ? 2 : 1);
    }
    for (int i = 0; i < SW * SH; i++) if (gh[i].on) {
        Ghost *g = &gh[i]; int x = i % SW, y = i / SW, ck = (x + y) & 1, c;
        if (g->t < WET) c = ck ? 1 : 0;                                   /* fresh: soft */
        else if (g->t < WET + g->d) {                                      /* solid */
            int left = WET + g->d - g->t;
            c = (left < 45 && ((frame >> 2) & 1)) ? (ck ? 2 : 1) : 2;      /* flicker before giving way */
        } else c = (WET + g->d + FADE - g->t < 25) ? (ck ? 1 : 0) : 1;     /* fading */
        if (c) g_fb[i] = (uint8_t)c;
    }
    draw_door(doorx, doory);
}
static void draw_player_at(int x, int y, int face, int step) {
    static const char *spr[8] = { ".####.", "######", "######", "######", "######", ".####.", ".#..#.", ".#..#." };
    for (int j = 0; j < 8; j++) for (int i = 0; i < 6; i++) {
        char ch = spr[j][i];
        if (j >= 6 && step) ch = (i == 0 || i == 5) ? '#' : '.';
        if (ch == '#') pset(x + i, y + j, 3);
    }
    int ex = face > 0 ? 3 : 0;
    pset(x + ex, y + 2, 0); pset(x + ex + 2, y + 2, 0);
}
static void draw_player(void) { draw_player_at(px, py, pface, pground && (pvx > 0.2f || pvx < -0.2f) && ((frame >> 3) & 1)); }
static void draw_enemy(int type, int x, int y, int dir) {
    static const char *walker[8] = { "#.#..#.#", "########", "#o####o#", "########", "###..###", "########", "#.#..#.#", "#.#..#.#" };
    static const char *flyer[8]  = { "##....##", "###..###", "########", ".#o##o#.", ".######.", "..####..", "...##...", "........" };
    static const char *flyer2[8] = { "........", "........", "########", "##o##o##", "#.####.#", "..####..", "...##...", "........" };
    const char **s = type == E_WALKER ? walker : ((frame >> 3) & 1) ? flyer : flyer2;
    for (int j = 0; j < 8; j++) for (int i = 0; i < 8; i++) {
        char ch = s[j][i];
        if (type == E_WALKER && j >= 6 && ((frame >> 3) & 1)) ch = s[j][7 - i] == '#' ? '.' : (i > 0 && i < 7 && (i & 1)) ? '#' : '.';
        if (ch == '#') pset(x + i, y + j, 3); else if (ch == 'o') pset(x + i, y + j, 0);
    }
    (void)dir;
}
static void draw_enemies(void) { for (int k = 0; k < nen; k++) draw_enemy(en[k].type, en[k].x, en[k].y, en[k].dir); }
static void draw_battery(int x, int bars, int blink) {
    rect(x, 1, 11, 6, 0); rect(x + 11, 3, 1, 2, 0); rect(x + 1, 2, 9, 4, 3);
    if (!(blink && ((frame >> 4) & 1))) for (int i = 0; i < bars && i < 4; i++) rect(x + 2 + i * 2, 3, 1, 2, 0);
}
static void draw_hud(void) {
    char num[24];
    rect(0, 0, SW, HUDH, 3);
    if (testing) text(2, 1, "EDIT", 0, 1);
    else { snprintf(num, sizeof num, "%d/%d", room + 1, NROOMS); text(2, 1, num, 0, 1); }
    text(testing ? 22 : 26, 1, chint[g_lang], 1, 1);
    int bars = testing ? 4 - 3 * ebattery : 4 - room * 4 / NROOMS;
    draw_battery(146, bars, csolid > 300);
}
static void logo(int y) {
    static const char *s = "GHOSTING";
    int x = (SW - text_w(s, 3)) / 2, w = (frame >> 4) % 6; if (w > 3) w = 6 - w;
    text(x - 2 * w, y, s, 1, 3); text(x - w, y, s, 2, 3); text(x, y, s, 3, 3);
}
static int total_stars(void) { int t = 0; for (int i = 0; i < NROOMS; i++) t += stars[i]; return t; }

static void draw_title(void) {
    char buf[48];
    memset(g_fb, 0, sizeof g_fb);
    logo(12);
    ctext(32, T("THE LAST PIXEL ON SCREEN", "EKRANDA KALAN SON PIKSEL"), 2, 1);
    snprintf(buf, sizeof buf, "%c %s %d %c", sel > 0 ? '<' : ' ', T("ROOM", "ODA"), sel + 1, sel < unlocked - 1 ? '>' : ' ');
    ctext(48, buf, menurow == 0 ? 3 : 1, 1);
    draw_stars(SW / 2 - 4, 56, stars[sel], menurow == 0 ? 3 : 1);
    ctext(74, T("ROOM EDITOR", "ODA EDITORU"), menurow == 1 ? 3 : 1, 1);
    int ry = menurow == 0 ? 48 : 74;
    if ((frame >> 4) & 1) { text(24, ry, ">", 3, 1); text(SW - 27, ry, "<", 3, 1); }
    snprintf(buf, sizeof buf, "* %d / %d", total_stars(), NROOMS * 3);
    ctext(88, buf, 2, 1);
    if (g_touch == 1) {
        ctext(104, T("A: JUMP  B: RUN  DOWN: DROP", "A: ZIPLA  B: KOS  ASAGI: DUS"), 2, 1);
        ctext(114, T("SELECT: RETRY   START: MENU", "SELECT: TEKRAR   START: MENU"), 2, 1);
        ctext(128, T("EVERY DEATH LEAVES AN ECHO", "HER OLUM BIR IZ BIRAKIR"), 1, 1);
    } else {
        ctext(100, T("ARROWS  Z: JUMP  X: RUN", "OKLAR  Z: ZIPLA  X: KOS"), 2, 1);
        ctext(108, T("DOWN: DROP   R: RETRY", "ASAGI: DUS   R: TEKRAR"), 2, 1);
        ctext(120, T("G: COLOR  L: TURKCE  M: SOUND", "G: RENK  L: ENGLISH  M: SES"), 1, 1);
        if (g_touch == 2) ctext(130, T("F: FULLSCREEN", "F: TAM EKRAN"), 1, 1);   /* browser with a keyboard */
        else ctext(130, T("F11: FULLSCREEN   ESC: QUIT", "F11: TAM EKRAN   ESC: CIKIS"), 1, 1);
    }
}
static void draw_boot(void) {
    memset(g_fb, 0, sizeof g_fb);
    int y = timer < 50 ? -24 + (timer * timer * 80) / 2500 : 56;
    static const char *s = "GHOSTING";
    text((SW - text_w(s, 3)) / 2, y, s, 3, 3);
    if (timer > 64) ctext(84, "SEFBLOOD", timer > 80 ? 2 : 1, 1);
    if (timer > 84) ctext(130, "2026", 1, 1);
}
static void draw_win(void) {
    char buf[32];
    draw_room(); draw_enemies(); draw_player(); draw_hud();
    if (testing) return;
    rect(30, 48, 100, 50, 0); frame_box(30, 48, 100, 50, 3); frame_box(32, 50, 96, 46, 2);
    ctext(54, T("ROOM CLEAR", "ODA TAMAM"), 3, 1);
    int shown = timer < 24 ? 0 : timer < 36 ? 1 : timer < 48 ? 2 : 3;
    if (shown > wonstars) shown = wonstars;
    draw_stars(SW / 2 - 4, 63, shown, 3);
    snprintf(buf, sizeof buf, "%s %d", T("TRAIL", "IZ"), trailpx);
    ctext(77, buf, 2, 1);
    if (cpar) { snprintf(buf, sizeof buf, "%s %d", T("3 STARS AT", "3 YILDIZ"), cpar); ctext(86, buf, 1, 1); }
}
static void draw_editor(void) {
    memset(g_fb, 0, sizeof g_fb);
    char m[TH][TW + 1]; memcpy(m, emap, sizeof m);
    parse_map(m, 0);
    draw_tiles();
    for (int r = 0; r < TH; r++) for (int c = 0; c < TW; c++) {
        char ch = emap[r][c]; int x = c * 8, y = HUDH + r * 8;
        if (ch == 'P') draw_player_at(x + 1, y, 1, 0);
        else if (ch == 'E') draw_door(x, y);
        else if (ch == 'w' || ch == 'W') draw_enemy(E_WALKER, x, y, 0);
        else if (ch == 'f' || ch == 'F' || ch == 'v' || ch == 'V') draw_enemy(E_HFLY, x, y, 0);
        if (ch && strchr("wfv", ch)) text(x + 2, y - 6 < HUDH ? y + 9 : y - 6, ch == 'v' ? "^" : "<", 2, 1);
        if (ch && strchr("WFV", ch)) text(x + 2, y - 6 < HUDH ? y + 9 : y - 6, ch == 'V' ? "^" : ">", 2, 1);
    }
    int cx = ecx * 8, cy = HUDH + ecy * 8, cc = (frame >> 3) & 1 ? 3 : 1;
    frame_box(cx - 1, cy - 1, 10, 10, cc);
    rect(0, 0, SW, HUDH, 3);
    if (emsgt > 0) text(2, 1, emsg, 0, 1);
    else {
        char buf[48];
        snprintf(buf, sizeof buf, "B: %s", tool_name(etool));
        text(2, 1, buf, 0, 1);
        text(SW - text_w(g_touch == 1 ? "SELECT: TEST" : "R: TEST", 1) - 16, 1, g_touch == 1 ? "SELECT: TEST" : "R: TEST", 1, 1);
    }
    draw_battery(146, ebattery ? 1 : 4, ebattery);
}
static void draw_editmenu(void) {
    draw_editor();
    static const char *en_[6] = { "TEST", "SHARE CODE", "ENTER CODE", "", "CLEAR", "EXIT" };
    static const char *tr[6] = { "TEST ET", "KODU PAYLAS", "KOD GIR", "", "TEMIZLE", "CIKIS" };
    rect(28, 30, 104, 88, 0); frame_box(28, 30, 104, 88, 3); frame_box(30, 32, 100, 84, 2);
    ctext(36, T("EDITOR", "EDITOR"), 3, 1);
    for (int i = 0; i < 6; i++) {
        const char *s = g_lang ? tr[i] : en_[i];
        if (i == 3) s = ebattery ? T("BATTERY: LOW", "PIL: ZAYIF") : T("BATTERY: FULL", "PIL: DOLU");
        int y = 50 + i * 10;
        ctext(y, s, i == msel ? 3 : 1, 1);
        if (i == msel) { text(36, y, ">", 3, 1); text(SW - 39, y, "<", 3, 1); }
    }
}
static void draw_end(void) {
    char buf[32];
    memset(g_fb, 3, sizeof g_fb);
    if (timer < 60) { int w = SW / 2 - timer * (SW / 2) / 60; rect(SW / 2 - w, SH / 2, w * 2 + 1, 1, 0); }
    else if (timer < 110) pset(SW / 2, SH / 2, (timer >> 2) & 1 ? 0 : 2);
    else {
        ctext(46, T("THE BATTERY DIED.", "PIL BITTI."), 1, 1);
        ctext(58, T("YOU DID NOT.", "SEN BITMEDIN."), 0, 1);
        snprintf(buf, sizeof buf, "* %d / %d", total_stars(), NROOMS * 3);
        ctext(78, buf, 2, 1);
        if (timer > 150 && ((frame >> 5) & 1)) ctext(100, g_touch == 1 ? "A" : "Z", 2, 1);
    }
}

void game_render(void) {
    switch (state) {
    case ST_BOOT: draw_boot(); break;
    case ST_TITLE: draw_title(); break;
    case ST_PLAY: draw_room(); draw_enemies(); draw_player(); draw_hud(); break;
    case ST_DEAD:
        draw_room(); draw_enemies(); draw_hud();
        for (int i = 0; i < 8; i++) {
            static const int dx[8] = { 1, 1, 0, -1, -1, -1, 0, 1 }, dy[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
            rect(px + 2 + dx[i] * timer / 2, py + 3 + dy[i] * timer / 2, 2, 2, timer < 24 ? 3 : 2);
        }
        break;
    case ST_WIN: draw_win(); break;
    case ST_END: draw_end(); break;
    case ST_EDIT: draw_editor(); break;
    case ST_EDITMENU: draw_editmenu(); break;
    }
    /* screen shake on death */
    if (shake > 0 && state == ST_DEAD) {
        static uint8_t tmp[SW * SH];
        int sx = ((frame & 1) ? 1 : -1) * (shake + 3) / 6, sy = ((frame & 2) ? 1 : -1) * (shake + 5) / 8;
        memcpy(tmp, g_fb, sizeof tmp);
        for (int y = HUDH; y < SH; y++) for (int x = 0; x < SW; x++) {
            int fx = x - sx, fy = y - sy;
            g_fb[y * SW + x] = (fx >= 0 && fx < SW && fy >= HUDH && fy < SH) ? tmp[fy * SW + fx] : 3;
        }
    }
    /* LCD fade: a fresh room fades in from white; a cleared room fades to black */
    int k = 0, dark = 0;
    if (state == ST_PLAY && fadein && timer < 16) k = 3 - timer / 4;
    if (state == ST_WIN && !testing && timer > 96) { k = (timer - 96) / 4; dark = 1; }
    if (k > 0) for (int i = 0; i < SW * SH; i++) {
        int c = g_fb[i] + (dark ? k : -k);
        g_fb[i] = (uint8_t)(c < 0 ? 0 : c > 3 ? 3 : c);
    }
}
