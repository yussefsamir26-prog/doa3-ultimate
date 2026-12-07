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
/* Called per GPU draw: non-zero means skip this draw. small_far is non-zero
 * for a small, distant batch (the only kind that may be thinned). */
int  enh_audience_skip(unsigned frame, unsigned tex0, unsigned nverts, unsigned nidx, int small_far);
void enh_load(void);          /* reads doa3_settings.ini */
int  enh_save(void);          /* non-zero on success */
void enh_reset(void);         /* defaults (not saved until enh_save) */

#ifdef __cplusplus
}
#endif

#endif
