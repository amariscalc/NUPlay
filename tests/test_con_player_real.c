/* True Rust + FFmpeg + portable player in the same process, local UDP sink
 * only. The video is an independent generated fixture, not a received stream. */
#include "con_player_core.h"
#include "con_local_worker.h"
#include "bench_fixtures.h"
#include <assert.h>
#include <stdio.h>
static int show(void *u,const uint8_t *rgba,int w,int h,int pitch){
    unsigned *n=u;assert(rgba&&w==1280&&h==720&&pitch==5120);(*n)++;return 0;
}
int main(void){
    ConNx2 *s=con_nx2_create();assert(s);int fd=-1;
    unsigned seen=0;
    ConPlayerCore *p=con_player_core_create(s,show,NULL,&seen);assert(p);
    assert(con_local_worker_start(s,&fd)==0);
    assert(con_local_worker_seen(fd));
    ConControllerState pad;
    assert(con_controller_state_idle(&pad)==CON_OK);
    assert(con_player_core_step(p,&pad)==CON_OK);
    /* Independent local decode while the real UDP worker is active. */
    ConBenchResult r=con_bench_run(bench_h264,sizeof(bench_h264),packets_h264,120,CON_CODEC_H264,1280,720,show,&seen);
    assert(!r.errors&&r.frames==120&&seen==120);
    r=con_bench_run(bench_h265,sizeof(bench_h265),packets_h265,120,CON_CODEC_H265,1280,720,show,&seen);
    assert(!r.errors&&r.frames==120&&seen==240);
    assert(con_nx2_status(s).state!=CNX2_CONNECTED);
    con_local_worker_stop(s,&fd);assert(fd==-1&&con_nx2_status(s).state==CNX2_IDLE);
    con_player_core_destroy(p);con_nx2_destroy(s);
    printf("Rust %s ABI %u + FFmpeg: co-resident loopback worker, player setup and 240 local decoded frames PASS; no cloud session\n",con_engine_version(),con_engine_abi_version());
}
