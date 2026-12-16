/* GHOSTING - a four-voice chiptune synth (lead, arpeggio, bass, noise) and sound effects. */
#include "game.h"

/* ---------- audio: a four-voice chiptune synth (lead, arpeggio, bass, noise) + effects ---------- */
static float nfreq[128];
/* An original tune in A minor. One row per bar, one entry per 8th note:
   MIDI note, -1 = hold, 0 = rest. */
static const signed char lead[16][8] = {
    { 69, 76, 74, 72, 71, 72, 69, -1 }, { 74, 77, 76, 74, 72, 74, 71, -1 },
    { 76, 80, 77, 76, 74, 76, 71, -1 }, { 72, 71, 69, -1, 64, -1, 69, -1 },
    { 69, 72, 77, 76, 74, 72, 69, -1 }, { 71, 74, 79, 77, 76, 74, 71, -1 },
    { 72, 76, 74, 71, 68, 71, 76, 74 }, { 72, 71, 69, -1, 69, -1,  0,  0 },
    { 76, -1, -1, 79, 76, -1, 72, -1 }, { 74, -1, -1, 79, 74, -1, 71, -1 },
    { 72, -1, -1, 76, 72, -1, 69, -1 }, { 71, -1, 68, -1, 71, -1, 76, -1 },
    { 81, -1, 79, 77, 76, -1, 72, -1 }, { 77, -1, 76, 74, 72, -1, 69, -1 },
    { 68, 71, 76, 71, 80, 76, 71, 76 }, { 69, -1, 76, -1, 81, -1,  0,  0 },
};
static const signed char chord[16][2] = {   /* bass root, third (3 = minor, 4 = major) */
    { 45, 3 }, { 50, 3 }, { 40, 4 }, { 45, 3 }, { 41, 4 }, { 43, 4 }, { 40, 4 }, { 45, 3 },
    { 48, 4 }, { 43, 4 }, { 45, 3 }, { 40, 4 }, { 41, 4 }, { 50, 3 }, { 40, 4 }, { 45, 3 },
};
typedef struct { float f0, f1; int len, noise, pos, on; float ph; } SfxVoice;
static SfxVoice sv[SFX_COUNT] = {
    { 300, 620, SR * 90 / 1000, 0, 0, 0, 0 },    /* jump */
    { 140, 90, SR * 40 / 1000, 0, 0, 0, 0 },     /* land */
    { 400, 60, SR * 320 / 1000, 1, 0, 0, 0 },    /* die */
    { 500, 1200, SR * 260 / 1000, 0, 0, 0, 0 },  /* exit */
    { 700, 700, SR * 40 / 1000, 0, 0, 0, 0 },    /* menu */
    { 1046, 2093, SR * 420 / 1000, 0, 0, 0, 0 }, /* boot chime */
    { 1568, 3136, SR * 120 / 1000, 0, 0, 0, 0 }, /* star */
};
void audio_init(void) { float f = 8.1757989f; for (int i = 0; i < 128; i++) { nfreq[i] = f; f *= 1.0594631f; } }
void audio_sfx(int id) { sv[id].pos = 0; sv[id].ph = 0; sv[id].on = 1; }
void audio_fill(short *out, int n) {
    static unsigned rng = 1;
    static int step, spos, ln, lage, bn, bage, an, aage, nlen, npos, namp;
    static float pl, pb, pa;
    for (int k = 0; k < n; k++) {
        int low = g_music == 1, slen = low ? SR / 8 : SR / 10;   /* one step = a 16th note */
        float pm = low ? 0.9439f : 1.0f, v = 0;                   /* dying battery: slower and a semitone flat */
        if (spos == 0) {
            int bar = (step / 16) % 16, s16 = step % 16, e8 = s16 / 2, root = chord[bar][0], third = chord[bar][1];
            static const int boff[4] = { 0, 12, 7, 12 };
            if (!(s16 & 1)) {
                int nt = lead[bar][e8];
                if (nt >= 0) { ln = nt; lage = 0; }
                bn = root + boff[e8 & 3]; bage = 0;
                if (e8 == 2 || e8 == 6) { nlen = SR * 50 / 1000; npos = 0; namp = 2000; }
                else if (e8 & 1) { nlen = SR * 12 / 1000; npos = 0; namp = 1100; }
            }
            an = root + 24 + ((s16 & 3) == 0 ? 0 : (s16 & 3) == 2 ? 7 : third); aage = 0;
        }
        if (g_mute == 0 && g_music != 2) {
            float e;
            if (ln > 0) {
                pl += nfreq[ln] * pm / SR; if (pl >= 1) pl -= 1;
                e = 1 - (float)lage / (slen * 6); if (e < 0.35f) e = 0.35f;
                v += (pl < 0.25f ? 1 : -1) * 4200 * e;
            }
            pb += nfreq[bn] * pm / SR; if (pb >= 1) pb -= 1;
            e = 1 - 0.5f * bage / (slen * 2);
            v += (pb < 0.5f ? 4 * pb - 1 : 3 - 4 * pb) * 7000 * e;
            pa += nfreq[an] * pm / SR; if (pa >= 1) pa -= 1;
            v += (pa < 0.5f ? 1 : -1) * 1200 * (1 - (float)aage / slen);
            if (npos < nlen) { rng = rng * 1103515245u + 12345u; v += ((rng >> 16) & 1 ? 1 : -1) * namp * (1 - (float)npos / nlen); }
        }
        lage++; bage++; aage++; if (npos < nlen) npos++;
        for (int i = 0; i < SFX_COUNT; i++) if (sv[i].on) {
            SfxVoice *s = &sv[i]; float t = (float)s->pos / s->len; int hi;
            s->ph += (s->f0 + (s->f1 - s->f0) * t) / SR; if (s->ph >= 1) s->ph -= 1;
            if (s->noise) { rng = rng * 1103515245u + 12345u; hi = (rng >> 16) & 1; } else hi = s->ph < 0.5f;
            v += (hi ? 1 : -1) * 5000 * (1 - 0.8f * t);
            if (++s->pos >= s->len) s->on = 0;
        }
        out[k] = (short)(v > 32000 ? 32000 : v < -32000 ? -32000 : v);
        if (++spos >= slen) { spos = 0; if (++step >= 256) step = 0; }
    }
}

