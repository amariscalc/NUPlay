#ifndef CON_PLAYER_NX2_H
#define CON_PLAYER_NX2_H
#include "con_output_nx2.h"
typedef struct ConPlayer ConPlayer;
/* Borrows a session. Owner stops it before destruction. No authentication. */
ConPlayer *con_player_create(ConNx2 *);
void con_player_destroy(ConPlayer *);
int con_player_step(ConPlayer *,PadState *);
typedef struct { unsigned pictures, video_errors, audio_errors, audio_backpressure; } ConPlayerStats;
ConPlayerStats con_player_stats(const ConPlayer *);
#endif
