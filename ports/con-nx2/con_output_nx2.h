#ifndef CON_OUTPUT_NX2_H
#define CON_OUTPUT_NX2_H
#include "con_media.h"
#include <switch.h>
typedef struct ConOutput ConOutput;
ConOutput *con_output_create(void);
void con_output_destroy(ConOutput *);
int con_output_present(void *, const uint8_t *, int, int, int);
int con_output_audio_open(ConOutput *);
int con_output_audio(ConOutput *,const ConNx2Audio *,const int16_t *);
void con_input_read(PadState *,ConControllerState *);
#endif
