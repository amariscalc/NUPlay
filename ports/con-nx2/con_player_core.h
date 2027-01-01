#ifndef CON_PLAYER_CORE_H
#define CON_PLAYER_CORE_H
#include "con_media.h"
typedef struct ConPlayerCore ConPlayerCore;
typedef int (*ConPlayerAudio)(void *,const ConNx2Audio *,const int16_t *);
typedef struct {
    unsigned pictures,video_errors,audio_errors,audio_backpressure;
    unsigned audio_submitted,audio_discarded,video_discontinuities,input_errors;
    unsigned recovery_errors;
} ConPlayerStats;
/* Portable owner-thread controller. Session and sink are borrowed.
 * Audio callback: 0 submitted, 1 try again later, negative permanent error.
 * Native rendering is a separate sink; no auth or cloud allocation here. */
ConPlayerCore *con_player_core_create(ConNx2 *,ConMediaPresent,ConPlayerAudio,void *);
void con_player_core_destroy(ConPlayerCore *);
int con_player_core_step(ConPlayerCore *,const ConControllerState *);
ConPlayerStats con_player_core_stats(const ConPlayerCore *);
#endif
