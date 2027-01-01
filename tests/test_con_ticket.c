#include "../ports/con-nx2/con_ticket.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv){
    assert(argc==3);
    int fd=atoi(argv[1]);uint8_t key[32];memset(key,7,sizeof(key));
    ConTicket *t=calloc(1,sizeof(*t));assert(t);
    int rc=con_ticket_receive(t,fd,key,1000);
    if(atoi(argv[2])){
        assert(!rc&&t->config.port==2053&&t->config.codec==CON_CODEC_H265&&t->config.max_fps==60);
        assert(!strcmp(t->config.address,"8.8.8.8")&&!strcmp(t->config.session_id,"synthetic-id")&&!strcmp(t->config.launch_spec,"{}"));
        assert(t->config.handshake_key[0]==42&&t->config.rtt_us==30000);
    }else{
        assert(rc<0);
        for(size_t i=0;i<sizeof(*t);i++)assert(!((unsigned char *)t)[i]);
    }
    con_ticket_clear(t);for(size_t i=0;i<sizeof(*t);i++)assert(!((unsigned char *)t)[i]);
    free(t);return 0;
}
