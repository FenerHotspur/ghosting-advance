/* GHOSTING - WebAssembly platform layer for browsers and the Android app.
   The page (web/shell.html) drives the 60 Hz loop, draws the framebuffer and plays the audio. */
#include <string.h>
#include "game.h"

#define EXPORT(n) __attribute__((export_name(n)))
#define IMPORT(n) __attribute__((import_module("env"), import_name(n)))
IMPORT("js_save") void js_save(const char *s, int len);
IMPORT("js_share") int js_share(const char *s, int len);
IMPORT("js_request_code") int js_request_code(char *buf, int max);

void plat_sfx(int id) { if (g_mute < 2) audio_sfx(id); }
void plat_save(const char *s) { js_save(s, (int)strlen(s)); }
int plat_share(const char *code) { return js_share(code, (int)strlen(code)); }
int plat_request_code(char *buf, int max) { return js_request_code(buf, max); }

static short wbuf[8192];
static char inbuf[1024];

EXPORT("inbuf") char *w_inbuf(void) { return inbuf; }   /* the page writes the saved string here before init */
EXPORT("init") void w_init(int savelen, int lang, int touch) {
    g_touch = touch; g_lang = lang & 1;
    if (savelen > 0 && savelen < (int)sizeof inbuf) { inbuf[savelen] = 0; game_load_save(inbuf); }
    audio_init(); game_init();
}
EXPORT("step") int w_step(unsigned b) { game_update(b); return game_just_died(); }
EXPORT("render") void w_render(void) { game_render(); }
EXPORT("fb") uint8_t *w_fb(void) { return g_fb; }
EXPORT("palette") int w_palette(void) { return g_palette; }
EXPORT("mute") int w_mute(void) { return g_mute; }
EXPORT("lang") int w_lang(void) { return g_lang; }
EXPORT("on_title") int w_on_title(void) { return game_on_title(); }
EXPORT("set_touch") void w_set_touch(int t) { g_touch = t; }
EXPORT("code_in") void w_code_in(int len) { if (len < 0 || len >= (int)sizeof inbuf) return; inbuf[len] = 0; game_receive_code(inbuf); }
EXPORT("audio") short *w_audio(int n) { if (n > 8192) n = 8192; audio_fill(wbuf, n); return wbuf; }
