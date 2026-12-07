/**
 * Audience density (see enhancements.h).
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "enhancements.h"
#include "video_settings.h"   /* doa3_settings_ini_path */
#include "exe_path.h"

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

#define AUD_HOLD_N 512
#define AUD_HOLD_FRAMES 240u
static struct { unsigned key, last; } g_hold[AUD_HOLD_N];
static unsigned g_gkey[3][AUD_GROUPS], g_gcnt[3][AUD_GROUPS], g_gsf[3][AUD_GROUPS];
static AudTab g_tab[2];
static unsigned g_frame_seen, g_cur, g_par;          /* g_cur: slot of the running frame */
static int g_acc;                              /* even spreading of fresh choices */
static float g_goff[2], g_gsum[2]; static int g_gn;   /* camera motion between frames, from matches */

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

static int g_last_active, g_last_fresh;       /* set by audience_decide, read by the log */

static int audience_decide(unsigned frame, unsigned tex0, unsigned nv, unsigned ni, int small_far, float x, float y, float bw, float bh, float dw)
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
        g_par ^= 1u;                        /* tab parity must alternate every frame (g_cur has period 3) */
        memset(g_gkey[g_cur], 0, sizeof g_gkey[0]);
        memset(g_gcnt[g_cur], 0, sizeof g_gcnt[0]);
        memset(g_gsf[g_cur], 0, sizeof g_gsf[0]);
        tab_clear(&g_tab[g_par]);
        g_acc = 0;
        if (g_gn >= 4) { g_goff[0] = g_gsum[0] / (float)g_gn; g_goff[1] = g_gsum[1] / (float)g_gn; }
        else g_goff[0] = g_goff[1] = 0.0f;
        g_gsum[0] = g_gsum[1] = 0.0f; g_gn = 0;
        t1 = (int)((g_cur + 2u) % 3u); t2 = (int)((g_cur + 1u) % 3u);
    }
    g_last_active = 0; g_last_fresh = 0;
    c = group_slot((int)g_cur, key, 1);
    if (c) { (*c)++; if (small_far) g_gsf[g_cur][c - g_gcnt[g_cur]]++; }
    if (g_aud >= 100) return 0;

    /* Group-level rule, no per-object memory: a group that was crowd-like in
     * either of the last two frames (12+ draws, at least half small and far) is
     * removed as a whole, every draw up to a generous size cap. Nothing depends
     * on screen position or on a size threshold that figures cross as they move. */
    p1 = group_slot(t1, key, 0);
    p2 = group_slot(t2, key, 0);
    {
        int crowd = 0, hi = -1, k;
        unsigned hs = (key >> 5) & (AUD_HOLD_N - 1u);
        /* qualifies: 6+ draws in a frame, at least 4 (and an eighth) small and far. Crowd groups mix near and far figures, so a looser entry plus a long hold keeps the whole group on or off. */
        if (p1 && *p1 >= 6u && g_gsf[t1][p1 - g_gcnt[t1]] >= 4u && g_gsf[t1][p1 - g_gcnt[t1]] * 8u >= *p1) crowd = 1;
        if (p2 && *p2 >= 6u && g_gsf[t2][p2 - g_gcnt[t2]] >= 4u && g_gsf[t2][p2 - g_gcnt[t2]] * 8u >= *p2) crowd = 1;
        for (k = 0; k < 4; k++) {
            unsigned i = (hs + (unsigned)k) & (AUD_HOLD_N - 1u);
            if (g_hold[i].key == key) { hi = (int)i; break; }
            if (hi < 0 && (g_hold[i].key == 0 || frame - g_hold[i].last > AUD_HOLD_FRAMES * 4u)) hi = (int)i;
        }
        if (crowd && hi >= 0) { g_hold[hi].key = key; g_hold[hi].last = frame; }
        else if (!crowd && hi >= 0 && g_hold[hi].key == key && frame - g_hold[hi].last <= AUD_HOLD_FRAMES) crowd = 1;   /* sticky: no flip at the threshold */
        if (!crowd) return 0;
        g_last_active = 1;
        if (small_far) return 1;
        return (bw > 0.0f && bw <= 220.0f && bh <= 300.0f && dw >= 4.0f) ? 1 : 0;
    }
#if 0
    cur = &g_tab[g_par];
    prev = &g_tab[g_par ^ 1u];
    {
        float qx = x - g_goff[0], qy = y - g_goff[1];   /* where it was last frame, if the whole view moved */
        int cx = (int)floorf(qx / AUD_CELL_PX), cy = (int)floorf(qy / AUD_CELL_PX), dx, dy;
        int best = -1; float bd = AUD_MATCH_PX * AUD_MATCH_PX;
        int skip, found = 0;
        for (dy = -1; dy <= 1; dy++)
            for (dx = -1; dx <= 1; dx++) {
                int i = prev->head[cell_of(cx + dx, cy + dy)];
                while (i >= 0) {
                    AudEnt *e = &prev->e[i];
                    if (e->key == key && !e->used && e->dens == (unsigned char)g_aud) {
                        float ex = (float)e->x - qx, ey = (float)e->y - qy, d = ex * ex + ey * ey;
                        if (d <= bd) { bd = d; best = i; }
                    }
                    i = e->next;
                }
            }
        if (small_far == 1 && (best < 0 || !prev->e[best].skip)) {
            /* Just over the limit: an object only keeps being removed if it was removed last frame,
             * so one growing past the limit does not pop in and out. */
            if (best >= 0) prev->e[best].used = 1;
            return 0;
        }
        if (best >= 0) {
            prev->e[best].used = 1; skip = prev->e[best].skip; found = 1;
            g_gsum[0] += x - (float)prev->e[best].x; g_gsum[1] += y - (float)prev->e[best].y; g_gn++;
        }
        else {                               /* fresh choice, evenly spread */
            g_last_fresh = 1;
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
#endif
}

/* ---- diagnostic log ---- */
#define LOG_FRAMES 900
#define LG_N 768
typedef struct {
    unsigned key, tex0, nv, ni, off, draws, sf, cand, skipped, fresh;
    double sbw, sbh; float wmin, wmax;
} LogGroup;
static FILE *g_log;
static int g_log_left, g_log_arm;
static LogGroup g_lg[LG_N];
static unsigned g_lf_frame, g_lf_draws, g_lf_sf, g_lf_cand, g_lf_skip, g_lf_fresh, g_lf_idx;

void enh_audience_log_start(void) { g_log_arm = 1; }
int  enh_audience_log_active(void) { return g_log_arm || g_log != NULL; }
int  enh_audience_log_frames_left(void) { return g_log ? g_log_left : 0; }

static void log_frame_line(void)
{
    if (!g_log) return;
    fprintf(g_log, "F %u draws %u small_far %u candidates %u skipped %u fresh_choices %u\n",
            g_lf_frame, g_lf_draws, g_lf_sf, g_lf_cand, g_lf_skip, g_lf_fresh);
    g_lf_draws = g_lf_sf = g_lf_cand = g_lf_skip = g_lf_fresh = 0;
}

static void log_finish(void)
{
    int i;
    if (!g_log) return;
    fprintf(g_log, "\nGROUPS (over the recording; only groups drawn 20+ times in total)\n"
                   "tex0 verts idx offscreen | draws small_far candidates skipped fresh | avg box w x h (px at 960x720) | camera depth w min..max\n");
    for (i = 0; i < LG_N; i++) {
        const LogGroup *g = &g_lg[i];
        if (!g->key || g->draws < 20) continue;
        fprintf(g_log, "%08X %u %u %u | %u %u %u %u %u | %.0f x %.0f | %.1f..%.1f\n", g->tex0, g->nv, g->ni, g->off,
                g->draws, g->sf, g->cand, g->skipped, g->fresh, g->sbw / g->draws, g->sbh / g->draws, g->wmin, g->wmax);
    }
    fprintf(g_log, "END\n");
    fclose(g_log);
    g_log = NULL;
}

static void log_draw(unsigned tex0, unsigned nv, unsigned ni, int small_far, int skip, float bw, float bh, float dw, int off)
{
    unsigned key = group_key(tex0 ^ (off ? 0x5BD1E995u : 0u), nv, ni), s = (key >> 5) % LG_N, k;
    LogGroup *g = NULL;
    for (k = 0; k < 16; k++) {
        LogGroup *q = &g_lg[(s + k) % LG_N];
        if (q->key == key || !q->key) { g = q; break; }
    }
    g_lf_draws++;
    if (small_far) g_lf_sf++;
    if (g_last_active) g_lf_cand++;
    if (skip) g_lf_skip++;
    if (g_last_fresh) g_lf_fresh++;
    if (!g) return;
    if (!g->key) { g->key = key; g->tex0 = tex0; g->nv = nv; g->ni = ni; g->off = off ? 1u : 0u; g->wmin = 1e30f; g->wmax = 0.0f; }
    g->draws++; if (small_far) g->sf++; if (g_last_active) g->cand++; if (skip) g->skipped++; if (g_last_fresh) g->fresh++;
    g->sbw += bw; g->sbh += bh;
    if (dw > 0.0f) { if (dw < g->wmin) g->wmin = dw; if (dw > g->wmax) g->wmax = dw; }
}

int enh_audience_skip(unsigned frame, unsigned tex0, unsigned nv, unsigned ni, int small_far,
                      float x, float y, float bw, float bh, float dw, int off)
{
    int skip;
    if (g_log_arm && !g_log) {               /* start recording at a frame boundary */
        char path[MAX_PATH];
        g_log_arm = 0;
        doa3_exe_file_ansi("doa3_audience_log.txt", path, sizeof path);
        g_log = fopen(path, "w");
        if (g_log) {
            memset(g_lg, 0, sizeof g_lg);
            g_log_left = LOG_FRAMES; g_lf_frame = frame;
            g_lf_draws = g_lf_sf = g_lf_cand = g_lf_skip = g_lf_fresh = 0;
            fprintf(g_log, "DOA3 audience density log. density=%d%% (100 = observe only, nothing skipped)\n"
                           "Per frame: all draws, small_far = small and far enough to be thinned, candidates = small_far draws of\n"
                           "a group repeated %d+ times, skipped, fresh_choices = candidates with no match from the last frame.\n\n",
                    g_aud, AUD_MIN);
        }
    }
    if (g_log && frame != g_lf_frame) {
        log_frame_line();
        g_lf_frame = frame;
        if (--g_log_left <= 0) log_finish();
    }
    skip = audience_decide(frame, tex0, nv, ni, small_far, x, y, bw, bh, dw);
    if (g_log) log_draw(tex0, nv, ni, small_far, skip, bw, bh, dw, off);
    return skip;
}

void enh_load(void)
{
    {   /* on/off: anything below 100 means the audience is removed */
        int v = (int)GetPrivateProfileIntA("Enhancements", "AudienceDensity", 100, doa3_settings_ini_path());
        enh_set_audience_density(v < 100 ? 0 : 100);
    }
}

int enh_save(void)
{
    char ad[8];
    _snprintf_s(ad, sizeof ad, _TRUNCATE, "%d", g_aud);
    return WritePrivateProfileStringA("Enhancements", "AudienceDensity", ad, doa3_settings_ini_path());
}

void enh_reset(void) { g_aud = 100; }
