/* Standalone Switch 2 diagnostic. Never signs in or contacts a cloud service. */
#include <switch.h>
#include "con_nx2.h"
#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#ifdef CON_NX2_WITH_OPUS
#include <opus.h>
#endif

static FILE *log_file;

static void report(const char *fmt, ...)
{
    va_list ap, copy;
    va_start(ap,fmt);
    va_copy(copy,ap);
    vprintf(fmt,ap);
    if (log_file) { vfprintf(log_file,fmt,copy); fflush(log_file); }
    va_end(copy); va_end(ap);
    consoleUpdate(NULL);
}

static int loopback_probe(void)
{
    int fd=-1, ok=0;
    ConNx2 *client=con_nx2_create();
    if (!client) { report("FAIL: adapter allocation/ABI\n"); return 0; }
    ConCloudConfig cfg;
    if (con_cloud_config_default(&cfg)!=CON_OK) goto done;
    cfg.address=NULL; cfg.port=0;
    if (con_nx2_start(client,&cfg)!=CON_ERR_INVALID_ARGUMENT) goto done;
    report("Incomplete session rejected\n");
    con_nx2_stop(client);
    fd=socket(AF_INET,SOCK_DGRAM,0);
    if (fd<0) goto done;
    struct sockaddr_in local={0};
    local.sin_len=sizeof(local); local.sin_family=AF_INET;
    local.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    if (bind(fd,(struct sockaddr *)&local,sizeof(local))) goto done;
    socklen_t len=sizeof(local);
    if (getsockname(fd,(struct sockaddr *)&local,&len)) goto done;
    if (con_cloud_config_default(&cfg)!=CON_OK) goto done;
    cfg.address="127.0.0.1"; cfg.port=ntohs(local.sin_port);
    cfg.session_id="con-nx2-local-probe"; cfg.launch_spec="{}";
    report("Starting local Rust worker...\n");
    if (con_nx2_start(client,&cfg)!=CON_OK) goto done;
    struct pollfd pfd={fd,POLLIN,0};
    if (poll(&pfd,1,5000)!=1 || !(pfd.revents&POLLIN)) goto done;
    unsigned char discard[2048];
    if (recv(fd,discard,sizeof(discard),0)<=0) goto done;
    if (con_nx2_status(client).state==CNX2_CONNECTED) goto done;
    con_nx2_stop(client);
    ok=con_nx2_status(client).state==CNX2_IDLE;
done:
    con_nx2_destroy(client);
    if (fd>=0) close(fd);
    return ok;
}

#ifdef CON_NX2_WITH_OPUS
/* Local codec round trip of silence, no content or audio hardware needed. */
static int opus_probe(void)
{
    int err;
    OpusEncoder *enc=opus_encoder_create(48000,1,OPUS_APPLICATION_AUDIO,&err);
    if (!enc || err!=OPUS_OK) { if(enc) opus_encoder_destroy(enc); return 0; }
    OpusDecoder *dec=opus_decoder_create(48000,1,&err);
    if (!dec || err!=OPUS_OK) {
        if(dec) opus_decoder_destroy(dec);
        opus_encoder_destroy(enc); return 0;
    }
    opus_int16 pcm[960]={0}, out[960];
    unsigned char packet[1500];
    int n=opus_encode(enc,pcm,960,packet,sizeof(packet));
    int samples=n>0?opus_decode(dec,packet,n,out,960,0):n;
    opus_decoder_destroy(dec); opus_encoder_destroy(enc);
    return samples==960;
}
#endif

int main(void)
{
    consoleInit(NULL);
    (void)mkdir("sdmc:/switch/con-nx2-diagnostic",0777);
    log_file=fopen("sdmc:/switch/con-nx2-diagnostic/probe.log","w");
    if (!log_file) report("Warning: cannot create probe.log\n");
    padConfigureInput(1,HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    report("Con NX2 - local engine diagnostic\nNo login, cloud streaming or external server.\n");
    report("Rust engine: %s / ABI %u\n",con_engine_version(),(unsigned)con_engine_abi_version());
    struct timespec now;
    report("Monotonic clock: %s\n",clock_gettime(CLOCK_MONOTONIC,&now)==0?"PASS":"FAIL");
#ifdef CON_NX2_WITH_OPUS
    report("Opus codec round trip: %s\n",opus_probe()?"PASS":"FAIL");
#else
    report("Opus: not included in this build\n");
#endif
    Result rc=socketInitializeDefault();
    if (R_SUCCEEDED(rc)) {
        report("Local UDP worker lifecycle: %s\n",loopback_probe()?"PASS":"FAIL");
        socketExit();
    } else report("Socket init FAIL: 0x%08x\n",(unsigned)rc);
    report("\nPress PLUS to exit.\n");
    if (log_file) { fclose(log_file); log_file=NULL; }
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad)&HidNpadButton_Plus) break;
        consoleUpdate(NULL);
    }
    consoleExit(NULL);
    return 0;
}
