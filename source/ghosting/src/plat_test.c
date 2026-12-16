/* GHOSTING - headless test harness.
   Replays one input script per room to prove every room can be finished, and prints the trail
   count of each solution (used to set the three-star par).

   Script line:  <room> [D<deaths>] token token ...
   Token:        [x][j][d]{L|R|N}<frames>   x = run, j = jump, d = down (drop through echoes)
                 Q                           clean restart (clears the echo)
   A death ends the current token; the game respawns with the echo and the script carries on.
   D<n> states how many deaths the solution uses (default 0); any other number fails the room. */
#include "game.c"

void plat_sfx(int id) { (void)id; }
void plat_save(const char *s) { (void)s; }
int plat_share(const char *code) { printf("share: %s\n", code); return 1; }
static const char *next_code;
int plat_request_code(char *buf, int max) {
    if (!next_code) return 0;
    int n = (int)strlen(next_code); if (n > max) n = max;
    memcpy(buf, next_code, n); return n;
}

static void dump(const char *path) {
    static const uint8_t pal[4] = { 232, 160, 80, 16 };
    FILE *f = fopen(path, "wb"); if (!f) return;
    fprintf(f, "P5\n%d %d\n255\n", SW, SH);
    for (int i = 0; i < SW * SH; i++) fputc(pal[g_fb[i]], f);
    fclose(f);
}

/* round-trip every built-in room through the share code */
static int test_codes(void) {
    int bad = 0;
    for (int r = 0; r < NROOMS; r++) {
        char m[TH][TW + 1], back[TH][TW + 1], code[512]; int bat = 0;
        for (int i = 0; i < TH; i++) memcpy(m[i], rooms[r].map[i], TW + 1);
        encode_room(m, rooms[r].solid_frames > 300, code, sizeof code);
        if (!decode_room(code, back, &bat) || memcmp(m, back, sizeof m) || bat != (rooms[r].solid_frames > 300)) { printf("room %d: CODE ROUND TRIP FAILED\n", r + 1); bad++; }
        else printf("room %d: code %d chars\n", r + 1, (int)strlen(code));
        char msg[600]; snprintf(msg, sizeof msg, "GHOSTING: %s  (play it!)", code);
        if (!decode_room(msg, back, &bat) || memcmp(m, back, sizeof m)) { printf("room %d: code inside a message not found\n", r + 1); bad++; }
        code[8] ^= 1;   /* a typo must be caught */
        if (decode_room(code, back, &bat) && !memcmp(m, back, sizeof m)) { printf("room %d: typo not detected\n", r + 1); bad++; }
    }
    return bad;
}

int main(int argc, char **argv) {
    if (argc == 4 && !strcmp(argv[1], "-wav")) {   /* render <seconds> of music to a raw 16-bit mono file */
        FILE *w = fopen(argv[3], "wb"); short buf[SR]; if (!w) return 2;
        audio_init();
        for (int s = 0; s < atoi(argv[2]); s++) { if (s == atoi(argv[2]) * 3 / 4) g_music = 1; audio_fill(buf, SR); fwrite(buf, 2, SR, w); }
        fclose(w); return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "-codes")) return test_codes() ? 1 : 0;
    if (argc < 2) { fprintf(stderr, "usage: %s solutions.txt [-v] [-d everyN dir] [-only N] | -codes | -wav seconds out.raw\n", argv[0]); return 2; }
    int verbose = 0, every = 0, only = 0, tail = 0; const char *dir = ".";
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "-v")) verbose = 1;
        else if (!strcmp(argv[i], "-d") && i + 2 < argc) { every = atoi(argv[i + 1]); dir = argv[i + 2]; i += 2; }
        else if (!strcmp(argv[i], "-only") && i + 1 < argc) only = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-tail") && i + 1 < argc) tail = atoi(argv[++i]);
    }
    FILE *f = fopen(argv[1], "r"); if (!f) { perror(argv[1]); return 2; }
    char line[8192]; int fails = 0, seen[64] = { 0 };
    unlocked = NROOMS;
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        char *tok = strtok(line, " \t\r\n"); int r = atoi(tok) - 1, fr = 0, won = 0, want_deaths = 0;
        if (r < 0 || r >= NROOMS || (only && r + 1 != only)) continue;
        load_room(r, 1); prevb = 0;
        while (!won && (tok = strtok(NULL, " \t\r\n"))) {
            if (tok[0] == 'D' && tok[1] >= '0' && tok[1] <= '9') { want_deaths = atoi(tok + 1); continue; }
            if (tok[0] == 'Q') { game_update(BTN_RESET); game_update(0); fr += 2; if (verbose) printf("  Q        -> clean restart\n"); continue; }
            unsigned b = 0; const char *p = tok;
            for (; *p; p++) {
                if (*p == 'x') b |= BTN_B; else if (*p == 'j') b |= BTN_A; else if (*p == 'd') b |= BTN_DOWN;
                else if (*p == 'L') b |= BTN_LEFT; else if (*p == 'R') b |= BTN_RIGHT; else if (*p == 'N') ; else break;
            }
            int n = atoi(p), died = 0;
            for (int k = 0; k < n && !won; k++) {
                game_update(b); fr++;
                if (state == ST_WIN) won = 1;
                if (state == ST_DEAD) {
                    died = 1;
                    if (verbose) printf("  DIED at frame %d (%d,%d)\n", fr, px, py);
                    while (state == ST_DEAD) {
                        game_update(0); fr++;
                        if (every && fr % every == 0) { char path[256]; game_render(); snprintf(path, sizeof path, "%s/r%02d_%04d.pgm", dir, r + 1, fr); dump(path); }
                    }
                    break;
                }
                if (every && fr % every == 0) { char path[256]; game_render(); snprintf(path, sizeof path, "%s/r%02d_%04d.pgm", dir, r + 1, fr); dump(path); }
            }
            if (verbose) {
                printf("  %-8s -> f=%d x=%d y=%d ground=%d state=%d%s", tok, fr, px, py, pground, state, died ? " (died)" : "");
                for (int q = 0; q < nen; q++) printf("  e%d(%d,%d,%+d)", q, en[q].x, en[q].y, en[q].dir);
                printf("\n");
            }
        }
        int ok = won && deaths == want_deaths, tp = trailpx, nd = deaths;
        for (int k = 0; won && k < tail; k++) {   /* keep running after the win to capture the room-clear screen */
            game_update(0); fr++;
            if (every && fr % every == 0) { char path[256]; game_render(); snprintf(path, sizeof path, "%s/r%02d_%04d.pgm", dir, r + 1, fr); dump(path); }
        }
        printf("room %d: %s (%d frames, trail %d, deaths %d)\n", r + 1, ok ? "PASS" : won ? "FAIL (death count)" : "FAIL", fr, tp, nd);
        if (ok) seen[r] = 1; else fails++;
    }
    if (!only) for (int r = 0; r < NROOMS; r++) if (!seen[r]) { printf("room %d: NO PASSING SOLUTION\n", r + 1); fails++; }
    return fails ? 1 : 0;
}
