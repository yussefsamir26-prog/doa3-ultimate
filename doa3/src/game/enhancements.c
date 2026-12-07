/**
 * Extra graphics option added in this fork: audience density.
 * Persisted in the [Enhancements] section of doa3_settings.ini.
 * (Custom resolution lives in video_settings.h.)
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "enhancements.h"
#include "video_settings.h"   /* doa3_settings_ini_path */

static volatile int g_aud = 100;

int  enh_audience_density(void) { return g_aud; }
void enh_set_audience_density(int pct) { g_aud = pct < 0 ? 0 : (pct > 100 ? 100 : pct); }

/* Batches (texture, vertex count, index count) seen >= AUD_MIN times in the
 * previous frame count as crowd-like repeats; the caller also requires the
 * draw to be small and far on screen. Of those, keep d% of each frame's
 * occurrences, chosen by draw order so nothing flickers. */
#define AUD_N 512
#define AUD_MIN 16
static unsigned g_aud_key[2][AUD_N], g_aud_cnt[2][AUD_N];
static unsigned g_aud_frame, g_aud_cur;
static unsigned g_aud_seen[AUD_N];

int enh_audience_skip(unsigned frame, unsigned tex0, unsigned nv, unsigned ni, int small_far)
{
    unsigned key = (tex0 * 2654435761u) ^ (nv * 40503u) ^ (ni * 9973u) ^ 1u;
    unsigned slot = (key >> 7) % AUD_N, prev = g_aud_cur ^ 1u, k;
    int skip = 0;
    if (frame != g_aud_frame) {            /* new frame: swap histograms */
        g_aud_frame = frame;
        g_aud_cur = prev; prev = g_aud_cur ^ 1u;
        memset(g_aud_key[g_aud_cur], 0, sizeof g_aud_key[0]);
        memset(g_aud_cnt[g_aud_cur], 0, sizeof g_aud_cnt[0]);
        memset(g_aud_seen, 0, sizeof g_aud_seen);
    }
    for (k = 0; k < 4; k++) {              /* small open-addressed table */
        unsigned s = (slot + k) % AUD_N;
        if (g_aud_key[g_aud_cur][s] == key || !g_aud_key[g_aud_cur][s]) {
            g_aud_key[g_aud_cur][s] = key; g_aud_cnt[g_aud_cur][s]++; break;
        }
    }
    if (g_aud >= 100) return 0;
    for (k = 0; k < 4; k++) {
        unsigned s = (slot + k) % AUD_N;
        if (g_aud_key[prev][s] == key) {
            if (small_far && g_aud_cnt[prev][s] >= AUD_MIN) {
                unsigned i = g_aud_seen[s]++;
                unsigned d = (unsigned)g_aud;
                skip = ((i * d) / 100u) == (((i + 1u) * d) / 100u);
            }
            break;
        }
        if (!g_aud_key[prev][s]) break;
    }
    return skip;
}

int  enh_fog_disabled(void)       { return g_no_fog; }
int  enh_particles_disabled(void) { return g_no_particles; }
int  enh_texture_filter(void) { return g_tex_filter; }
void enh_set_texture_filter(int mode) { g_tex_filter = (mode >= 0 && mode <= 2) ? mode : 0; }
void enh_set_fog_disabled(int on)       { g_no_fog = on ? 1 : 0; }
void enh_set_particles_disabled(int on) { g_no_particles = on ? 1 : 0; }

void enh_load(void)
{
    enh_set_audience_density((int)GetPrivateProfileIntA("Enhancements", "AudienceDensity", 100, doa3_settings_ini_path()));
}

int enh_save(void)
{
    char ad[8];
    _snprintf_s(ad, sizeof ad, _TRUNCATE, "%d", g_aud);
    return WritePrivateProfileStringA("Enhancements", "AudienceDensity", ad, doa3_settings_ini_path());
}

void enh_reset(void) { g_aud = 100; }
