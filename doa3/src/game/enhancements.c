/**
 * Audience density (see enhancements.h).
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "enhancements.h"
#include "video_settings.h"   /* doa3_settings_ini_path */

static volatile int g_aud = 100;

int  enh_audience_density(void) { return g_aud; }
void enh_set_audience_density(int pct) { g_aud = pct < 0 ? 0 : (pct > 100 ? 100 : pct); }

/*
 * How it decides. A batch "group" is (texture, vertex count, index count).
 * A group the game drew AUD_MIN or more times in either of the last two
 * frames is crowd-like (two frames of memory so it cannot switch on and off
 * at the threshold). Only small, far draws of such a group may be thinned.
 *
 * To keep the picture stable, a draw does not get its keep/skip choice from
 * its position in the draw order (that shifts whenever one figure is culled,
 * which made figures and trees blink). Instead each thinned candidate is
 * remembered with its screen position; next frame a draw of the same group
 * near that spot inherits the same choice. Figures and scenery move a few
 * pixels per frame, so the choice follows the object. Only draws with no
 * match nearby get a fresh choice, spread evenly to reach the chosen share.
 */
#define AUD_GROUPS 1024
#define AUD_MIN    12
#define AUD_MAX    4096
#define AUD_CELLS  1024
#define AUD_CELL_PX 16.0f
#define AUD_MATCH_PX 14.0f

typedef struct { unsigned key; short x, y; unsigned char skip, dens, used, pad; int next; } AudEnt;
typedef struct { AudEnt e[AUD_MAX]; int head[AUD_CELLS]; int n; } AudTab;

static unsigned g_gkey[3][AUD_GROUPS], g_gcnt[3][AUD_GROUPS];
static AudTab g_tab[2];
static unsigned g_frame_seen, g_cur;          /* g_cur: slot of the running frame */
static int g_acc;                              /* even spreading of fresh choices */

static unsigned group_key(unsigned tex0, unsigned nv, unsigned ni)
{
    unsigned k = (tex0 * 2654435761u) ^ (nv * 40503u) ^ (ni * 9973u) ^ 1u;
    return k ? k : 1u;
}

static unsigned *group_slot(int t, unsigned key, int create)
{
    unsigned s = (key >> 7) % AUD_GROUPS, k;
    for (k = 0; k < 8; k++) {
        unsigned i = (s + k) % AUD_GROUPS;
        if (g_gkey[t][i] == key) return &g_gcnt[t][i];
        if (!g_gkey[t][i]) {
            if (!create) return NULL;
            g_gkey[t][i] = key;
            return &g_gcnt[t][i];
        }
    }
    return NULL;
}

static unsigned cell_of(int cx, int cy) { return ((unsigned)(cx * 73856093) ^ (unsigned)(cy * 19349663)) % AUD_CELLS; }

static void tab_clear(AudTab *t)
{
    int i;
    t->n = 0;
    for (i = 0; i < AUD_CELLS; i++) t->head[i] = -1;
}

int enh_audience_skip(unsigned frame, unsigned tex0, unsigned nv, unsigned ni, int small_far, float x, float y)
{
    unsigned key = group_key(tex0, nv, ni);
    unsigned *c, *p1, *p2;
    int t1 = (int)((g_cur + 2u) % 3u), t2 = (int)((g_cur + 1u) % 3u);
    AudTab *cur, *prev;

    if (frame != g_frame_seen) {            /* new frame: rotate the histories */
        static int inited;
        if (!inited) { tab_clear(&g_tab[0]); tab_clear(&g_tab[1]); inited = 1; }
        g_frame_seen = frame;
        g_cur = (g_cur + 1u) % 3u;
        memset(g_gkey[g_cur], 0, sizeof g_gkey[0]);
        memset(g_gcnt[g_cur], 0, sizeof g_gcnt[0]);
        tab_clear(&g_tab[g_cur & 1u]);
        g_acc = 0;
        t1 = (int)((g_cur + 2u) % 3u); t2 = (int)((g_cur + 1u) % 3u);
    }
    c = group_slot((int)g_cur, key, 1);
    if (c) (*c)++;
    if (g_aud >= 100 || !small_far) return 0;

    p1 = group_slot(t1, key, 0);
    p2 = group_slot(t2, key, 0);
    if (!((p1 && *p1 >= AUD_MIN) || (p2 && *p2 >= AUD_MIN))) return 0;

    cur = &g_tab[g_cur & 1u];
    prev = &g_tab[(g_cur + 1u) & 1u];
    {
        int cx = (int)floorf(x / AUD_CELL_PX), cy = (int)floorf(y / AUD_CELL_PX), dx, dy;
        int best = -1; float bd = AUD_MATCH_PX * AUD_MATCH_PX;
        int skip, found = 0;
        for (dy = -1; dy <= 1; dy++)
            for (dx = -1; dx <= 1; dx++) {
                int i = prev->head[cell_of(cx + dx, cy + dy)];
                while (i >= 0) {
                    AudEnt *e = &prev->e[i];
                    if (e->key == key && !e->used && e->dens == (unsigned char)g_aud) {
                        float ex = (float)e->x - x, ey = (float)e->y - y, d = ex * ex + ey * ey;
                        if (d <= bd) { bd = d; best = i; }
                    }
                    i = e->next;
                }
            }
        if (best >= 0) { prev->e[best].used = 1; skip = prev->e[best].skip; found = 1; }
        else {                               /* fresh choice, evenly spread */
            g_acc += g_aud;
            if (g_acc >= 100) { g_acc -= 100; skip = 0; } else skip = 1;
        }
        (void)found;
        if (cur->n < AUD_MAX) {
            AudEnt *e = &cur->e[cur->n];
            unsigned h = cell_of((int)floorf(x / AUD_CELL_PX), (int)floorf(y / AUD_CELL_PX));
            e->key = key;
            e->x = (short)(x < -30000.f ? -30000 : x > 30000.f ? 30000 : (int)x);
            e->y = (short)(y < -30000.f ? -30000 : y > 30000.f ? 30000 : (int)y);
            e->skip = (unsigned char)skip; e->dens = (unsigned char)g_aud; e->used = 0;
            e->next = cur->head[h]; cur->head[h] = cur->n++;
        }
        return skip;
    }
}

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
