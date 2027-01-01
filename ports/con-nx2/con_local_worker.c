#include "con_local_worker.h"
#include <arpa/inet.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
int con_local_worker_start(ConNx2 *s,int *fd){
    if(!s||!fd)return -1;
    *fd=-1;
    int sock=socket(AF_INET,SOCK_DGRAM,0);
    if(sock<0)return -1;
    struct sockaddr_in local={0};
#ifdef __SWITCH__
    local.sin_len=sizeof(local);
#endif
    local.sin_family=AF_INET;local.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    if(bind(sock,(struct sockaddr *)&local,sizeof(local)))goto fail;
    socklen_t len=sizeof(local);
    if(getsockname(sock,(struct sockaddr *)&local,&len))goto fail;
    ConCloudConfig cfg;
    if(con_cloud_config_default(&cfg)!=CON_OK)goto fail;
    cfg.address="127.0.0.1";cfg.port=ntohs(local.sin_port);
    cfg.session_id="con-nx2-local-combined";cfg.launch_spec="{}";
    if(con_nx2_start(s,&cfg)!=CON_OK)goto fail;
    *fd=sock;return 0;
fail:
    close(sock);return -1;
}
int con_local_worker_seen(int fd){
    if(fd<0)return 0;
    struct pollfd p={fd,POLLIN,0};
    unsigned char discard[2048];
    return poll(&p,1,5000)==1&&(p.revents&POLLIN)&&recv(fd,discard,sizeof(discard),0)>0;
}
void con_local_worker_stop(ConNx2 *s,int *fd){
    con_nx2_stop(s);
    if(fd&&*fd>=0){close(*fd);*fd=-1;}
}
