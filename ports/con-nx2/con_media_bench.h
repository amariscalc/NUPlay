#ifndef CON_MEDIA_BENCH_H
#define CON_MEDIA_BENCH_H
#include "con_media.h"
#include <stdio.h>
typedef struct {
    uint32_t offset,size,key;
} ConBenchPacket;
typedef struct {
    unsigned frames,errors,packets,deadline_misses;
    uint64_t wall_ns,present_ns,submit_ns,max_submit_ns,p95_submit_ns;
    uint64_t checksum;
} ConBenchResult;
/* Offline complete access units. Timings are for the host runtime executing
 * this function, not network/streaming latency. */
ConBenchResult con_bench_run(const uint8_t *,size_t,const ConBenchPacket *,size_t,
    uint32_t,int,int,ConMediaPresent,void *);
void con_bench_report(FILE *,const char *,ConBenchResult);
#endif
