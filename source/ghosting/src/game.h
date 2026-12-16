/* GHOSTING - shared declarations between the game core and the platform layers. */
#ifndef GHOSTING_GAME_H
#define GHOSTING_GAME_H
#include <stdint.h>

#define SW 160          /* screen width in pixels */
#define SH 144          /* screen height in pixels */
#define TW 20           /* room width in tiles */
#define TH 17           /* room height in tiles */
#define HUDH 8          /* height of the status bar */

enum {
    BTN_LEFT = 1, BTN_RIGHT = 2, BTN_A = 4, BTN_B = 8, BTN_START = 16, BTN_RESET = 32,
    BTN_PAL = 64, BTN_LANG = 128, BTN_ESC = 256, BTN_MUTE = 512, BTN_UP = 1024, BTN_DOWN = 2048
};
enum { SFX_JUMP, SFX_LAND, SFX_DIE, SFX_EXIT, SFX_MENU, SFX_BOOT, SFX_STAR, SFX_COUNT };

extern uint8_t g_fb[SW * SH];   /* 4-shade framebuffer, values 0 (lightest) .. 3 (darkest) */
extern int g_quit, g_palette, g_lang, g_mute, g_music, g_touch;

/* game core (game.c) */
void game_init(void);
void game_update(unsigned buttons);
void game_render(void);
int  game_just_died(void);              /* 1 on the frame the player died (for rumble / haptics) */
int  game_on_title(void);
int  game_load_save(const char *s);     /* returns 1 if the string was a valid save */
const char *game_save_string(void);
int  game_room_count(void);
void game_receive_code(const char *code);   /* answer to plat_request_code() when it returned -1 */

/* audio synth (audio.c) */
void audio_init(void);
void audio_sfx(int id);
void audio_fill(short *out, int n);
#define SR 22050

/* provided by each platform layer */
void plat_sfx(int id);
void plat_save(const char *s);
int  plat_share(const char *code);           /* 1 = copied / shared */
int  plat_request_code(char *buf, int max);  /* ask for a room code: its length, 0 = cancelled, -1 = answered later */

#endif
