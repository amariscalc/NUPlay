#ifndef CON_MEDIA_H
#define CON_MEDIA_H
#include "con_nx2.h"
typedef struct ConMedia ConMedia;
typedef int (*ConMediaPresent)(void *, const uint8_t *, int, int, int);
/* Complete Annex-B access units from Con, not arbitrary transport fragments.
 * The callback receives borrowed RGBA pixels valid until return. */
ConMedia *con_media_create(ConMediaPresent, void *);
void con_media_destroy(ConMedia *);
void con_media_reset(ConMedia *);
void con_media_discontinuity(ConMedia *);
int con_media_submit(ConMedia *, const ConNx2Video *, const uint8_t *);
int con_media_flush(ConMedia *);
/* 48 kHz mono/stereo signed PCM -> interleaved stereo. Returns frames, or -1. */
int con_media_stereo(const ConNx2Audio *,const int16_t *,int16_t *,size_t);
#endif
