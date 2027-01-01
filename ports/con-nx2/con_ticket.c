#define _POSIX_C_SOURCE 200809L
#include "con_ticket.h"
#include <arpa/inet.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/socket.h>
#include <errno.h>
/* Stable public libsodium C ABI (crypto_secretbox.h and utils.h), declared
 * here so the small diagnostic can also build with minimal SDK headers. */
extern int crypto_secretbox_open_easy(unsigned char *,const unsigned char *,unsigned long long,const unsigned char *,const unsigned char *);
extern void sodium_memzero(void *,size_t);
static unsigned r16(const uint8_t *p){return ((unsigned)p[0]<<8)|p[1];}
static uint32_t r32(const uint8_t *p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
void con_ticket_clear(ConTicket *t){if(t)sodium_memzero(t,sizeof(*t));}
static int public_address(const uint8_t *a){
    return a[0]>0&&a[0]<224&&a[0]!=10&&a[0]!=127&&
        !(a[0]==169&&a[1]==254)&&!(a[0]==172&&a[1]>=16&&a[1]<=31)&&
        !(a[0]==192&&a[1]==168)&&!(a[0]==100&&a[1]>=64&&a[1]<=127);
}
int con_ticket_open(ConTicket *t,const uint8_t *cipher,size_t n,const uint8_t *nonce,const uint8_t *key){
    if(!t)return -1;
    con_ticket_clear(t);
    if(!cipher||!nonce||!key||n<CN_TICKET_HEADER+CN_TICKET_MAC||n>CN_TICKET_MAX)return -1;
    size_t plain_n=n-CN_TICKET_MAC;
    uint8_t *p=malloc(plain_n);if(!p)return -1;
    int rc=-1;
    if(crypto_secretbox_open_easy(p,cipher,n,nonce,key))goto done;
    if(memcmp(p,"CNX2T001",8)||!public_address(p+8))goto done;
    unsigned port=r16(p+12),prefix=p[14],ps5=p[15],mi=r16(p+16),mo=r16(p+18);
    uint32_t rtt=r32(p+20);
    unsigned sid=r16(p+24),spec=r16(p+26);
    if(!port||ps5>1||mi>2000||mo>2000||rtt>10000000u||!sid||sid>127||!spec||
       spec>CN_TICKET_SPEC||plain_n!=CN_TICKET_HEADER+sid+spec)goto done;
    if(memchr(p+CN_TICKET_HEADER,0,sid+spec))goto done;
    unsigned nonzero=0;for(int i=0;i<16;i++)nonzero|=p[28+i];
    if(!nonzero||con_cloud_config_default(&t->config)!=CON_OK)goto done;
    if(!inet_ntop(AF_INET,p+8,t->address,sizeof(t->address)))goto done;
    memcpy(t->session,p+CN_TICKET_HEADER,sid);
    memcpy(t->spec,p+CN_TICKET_HEADER+sid,spec);
    memcpy(t->config.handshake_key,p+28,16);
    t->config.address=t->address;t->config.session_id=t->session;t->config.launch_spec=t->spec;
    t->config.port=(uint16_t)port;t->config.prefix=(uint8_t)prefix;t->config.ps5=(uint8_t)ps5;
    t->config.mtu_in=mi;t->config.mtu_out=mo;t->config.rtt_us=rtt;
    t->config.codec=ps5?CON_CODEC_H265:CON_CODEC_H264;t->config.max_fps=60;
    rc=0;
done:
    sodium_memzero(p,plain_n);free(p);
    if(rc)con_ticket_clear(t);
    return rc;
}
static uint64_t millis(void){struct timespec t;if(clock_gettime(CLOCK_MONOTONIC,&t))return 0;return (uint64_t)t.tv_sec*1000+t.tv_nsec/1000000;}
static int read_exact(int fd,uint8_t *p,size_t n,uint64_t deadline){
    while(n){
        uint64_t now=millis();if(!now||now>=deadline)return -1;
        struct pollfd poller={fd,POLLIN,0};int r=poll(&poller,1,(int)(deadline-now));
        if(r<0&&errno==EINTR)continue;
        if(r<=0||!(poller.revents&POLLIN))return -1;
        ssize_t got=recv(fd,p,n,0);if(got<=0)return -1;p+=got;n-=(size_t)got;
    }
    return 0;
}
int con_ticket_receive(ConTicket *t,int fd,const uint8_t *key,unsigned timeout_ms){
    if(!t||fd<0||!key||!timeout_ms||timeout_ms>60000)return -1;
    con_ticket_clear(t);
    uint8_t frame[4+CN_TICKET_NONCE];uint64_t deadline=millis()+timeout_ms;
    if(read_exact(fd,frame,sizeof(frame),deadline))return -1;
    size_t n=r32(frame);if(n<CN_TICKET_HEADER+CN_TICKET_MAC||n>CN_TICKET_MAX)return -1;
    uint8_t *cipher=malloc(n);if(!cipher)return -1;
    int rc=read_exact(fd,cipher,n,deadline);
    if(!rc)rc=con_ticket_open(t,cipher,n,frame+4,key);
    sodium_memzero(cipher,n);free(cipher);return rc;
}
