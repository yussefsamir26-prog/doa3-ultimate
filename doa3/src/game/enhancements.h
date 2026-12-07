/**
 * Audience density option added in this fork (see enhancements.c).
 */
#ifndef DOA3_ENHANCEMENTS_H
#define DOA3_ENHANCEMENTS_H

#ifdef __cplusplus
extern "C" {
#endif

/* Audience density, percent (100 = as the game draws). Thins out small, far
 * batches that the game repeats many times per frame (crowd figures). */
int  enh_audience_density(void);
void enh_set_audience_density(int pct);
/* Called per GPU draw while the density is below 100: non-zero means skip
 * this draw. small_far is non-zero for a small, distant batch (the only kind
 * that may be thinned); screen_x/y is its centre in 960x720 units, used to
 * keep the choice stable per object from frame to frame. */
int  enh_audience_skip(unsigned frame, unsigned tex0, unsigned nverts, unsigned nidx, int small_far,
                       float screen_x, float screen_y, float box_w, float box_h, float depth_w, int offscreen);
/* Diagnostic: record ~900 frames of what the thinning sees and decides into
 * doa3_audience_log.txt next to DOA3.exe (works at any density, at 100% it
 * only observes). */
void enh_audience_log_start(void);
int  enh_audience_log_active(void);   /* non-zero while recording */
int  enh_audience_log_frames_left(void);
void enh_load(void);          /* reads doa3_settings.ini */
int  enh_save(void);          /* non-zero on success */
void enh_reset(void);         /* defaults (not saved until enh_save) */

#ifdef __cplusplus
}
#endif

#endif
