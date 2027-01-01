/* Experimental direct streaming client: desktop Con authorizes/account/allocates.
 * Switch receives an authenticated one-use session ticket, never PSN credentials. */
#include "con_ticket.h"
#include "con_player_nx2.h"
#include <arpa/inet.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
extern void sodium_memzero(void *,size_t);
static uint64_t millis(void){struct timespec t;if(clock_gettime(CLOCK_MONOTONIC,&t))return 0;return (uint64_t)t.tv_sec*1000+t.tv_nsec/1000000;}
static int pairing(ConTicket *ticket,PadState *pad){
    uint8_t key[CN_TICKET_KEY]={0};
    int fd=-1,ok=-1;
    if(R_FAILED(csrngInitialize()))return -1;
    Result rr=csrngGetRandomBytes(key,sizeof(key));csrngExit();
    if(R_FAILED(rr))goto done;
    fd=socket(AF_INET,SOCK_STREAM,0);if(fd<0)goto done;
    struct sockaddr_in local={0};
    local.sin_len=sizeof(local);local.sin_family=AF_INET;
    local.sin_addr.s_addr=(uint32_t)gethostid();local.sin_port=0;
    if(!local.sin_addr.s_addr||local.sin_addr.s_addr==htonl(INADDR_NONE)||
       (ntohl(local.sin_addr.s_addr)>>24)==127)goto done;
    if(bind(fd,(struct sockaddr *)&local,sizeof(local))||listen(fd,2))goto done;
    socklen_t len=sizeof(local);if(getsockname(fd,(struct sockaddr *)&local,&len))goto done;
    char ip[16];if(!inet_ntop(AF_INET,&local.sin_addr,ip,sizeof(ip)))goto done;
    printf("Con NX2 - private LAN pairing\n\nAddress: %s\nPort: %u\nKey (one use):\n",ip,ntohs(local.sin_port));
    for(unsigned i=0;i<sizeof(key);i++)printf("%02x",key[i]);
    printf("\n\nAuthorize the game on Con desktop.\nOnly the allocated stream is transferred.\nPLUS cancels. Pairing expires in 10 minutes.\n");
    consoleUpdate(NULL);
    uint64_t start=millis();if(!start)goto done;
    uint64_t until=start+600000;
    while(appletMainLoop()&&millis()<until){
        padUpdate(pad);if(padGetButtonsDown(pad)&HidNpadButton_Plus)break;
        struct pollfd p={fd,POLLIN,0};int ret=poll(&p,1,100);
        if(ret<0)break;
        if(!ret||!(p.revents&POLLIN))continue;
        int client=accept(fd,NULL,NULL);if(client<0)continue;
        if(!con_ticket_receive(ticket,client,key,5000)){
            /* No replay: close listener and wipe pairing key after first valid packet. */
            unsigned char ack=1;(void)send(client,&ack,1,0);ok=0;close(client);break;
        }
        close(client);
    }
done:
    if(fd>=0)close(fd);
    sodium_memzero(key,sizeof(key));return ok;
}
int main(void){
    consoleInit(NULL);padConfigureInput(1,HidNpadStyleSet_NpadStandard);
    PadState pad;padInitializeDefault(&pad);
    mkdir("sdmc:/switch/con-nx2",0777);
    FILE *f=fopen("sdmc:/switch/con-nx2/client.log","w");
    ConTicket *t=calloc(1,sizeof(*t));ConNx2 *s=NULL;ConPlayer *p=NULL;
    int socket_ok=R_SUCCEEDED(socketInitializeDefault());
    int paired=t&&socket_ok&&pairing(t,&pad)==0;
    consoleExit(NULL);
    if(paired){
        s=con_nx2_create();
        int rc=s?con_nx2_start(s,&t->config):CON_ERR_NOT_READY;
        if(f){fprintf(f,"Allocated session start result: %d\n",rc);fflush(f);}
        /* Rust copies the configuration during start. Do not retain ticket. */
        con_ticket_clear(t);
        if(rc==CON_OK)p=con_player_create(s);
        if(p){
            uint64_t begin=millis();unsigned last=CNX2_IDLE;
            const uint64_t exit_buttons=HidNpadButton_L|HidNpadButton_R|HidNpadButton_Plus;
            while(appletMainLoop()){
                ConNx2Status st=con_nx2_status(s);
                if(last!=st.state){if(f){fprintf(f,"State %u reason %u stage %u\n",st.state,st.reason,st.stage);fflush(f);}last=st.state;}
                if(st.state==CNX2_FINISHED||st.state==CNX2_FAILED||st.state==CNX2_IDLE)break;
                if(st.state==CNX2_CONNECTING&&millis()-begin>120000)break;
                int step=con_player_step(p,&pad);
                if((padGetButtons(&pad)&exit_buttons)==exit_buttons||step!=CON_OK)break;
                svcSleepThread(1000000);
            }
            ConPlayerStats st=con_player_stats(p);
            if(f)fprintf(f,"Pictures %u video errors %u audio errors %u audio sent %u input errors %u\n",st.pictures,st.video_errors,st.audio_errors,st.audio_submitted,st.input_errors);
        }
    }else if(f)fprintf(f,"Pairing cancelled or unavailable.\n");
    con_nx2_stop(s);con_player_destroy(p);con_nx2_destroy(s);
    con_ticket_clear(t);free(t);if(socket_ok)socketExit();
    if(f){fprintf(f,"Exit\n");fclose(f);}
    return 0;
}
