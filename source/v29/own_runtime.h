#ifndef OWN_RUNTIME_H
#define OWN_RUNTIME_H
#include <stdint.h>
#include <stddef.h>
#define OWN_ABI 1u
#define OWN_BYTES 64u
typedef struct { uint32_t version; size_t size; int (*read)(void *,size_t,uint32_t *); int (*write)(void *,size_t,uint32_t); } OwnHost;
typedef struct { uint32_t counter; uint32_t seed; int live; } OwnState;
typedef struct { uint32_t version; size_t size; int (*init)(OwnState *,uint32_t); int (*step)(OwnState *,const OwnHost *,void *,uint32_t *); int (*stop)(OwnState *); } OwnModule;
extern const OwnModule own_module;
#endif
