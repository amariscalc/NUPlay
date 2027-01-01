/* Host smoke test linked to the actual upstream Rust static library.
 * No cloud allocation or credentials; first invalid input is refused, then local UDP
 * is used to check the engine worker start/stop without contacting any service. */
#include "../ports/con-nx2/con_nx2.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <arpa/inet.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
int main(void){
 assert(con_engine_abi_version()==CON_ENGINE_ABI_VERSION);
 const char *version=con_engine_version();assert(version&&*version);
 ConNx2 *b=con_nx2_create();assert(b);
 assert(con_nx2_status(b).state==CNX2_IDLE);
 ConCloudConfig config;
 assert(con_cloud_config_default(&config)==CON_OK);
 config.address=NULL;config.port=0;
 assert(con_nx2_start(b,&config)==CON_ERR_INVALID_ARGUMENT);
 assert(con_nx2_status(b).state==CNX2_FAILED);
 assert(con_nx2_pump(b)==CON_ERR_NOT_READY);
 ConControllerState pad;assert(con_controller_state_idle(&pad)==CON_OK);
 assert(con_nx2_controller(b,&pad)==CON_ERR_INVALID_ARGUMENT);
 ConNx2Video v;unsigned char frame[16];assert(con_nx2_video(b,&v,frame,sizeof(frame))==0);
 ConNx2Audio a;int16_t audio[8];assert(con_nx2_audio(b,&a,audio,8)==0);
 con_nx2_stop(b);assert(con_nx2_status(b).state==CNX2_IDLE);
 assert(con_nx2_start(b,&config)==CON_ERR_INVALID_ARGUMENT);
 /* A local UDP sink, not a PlayStation service or a simulated successful
  * cloud login. No reply is sent and no protocol bytes are retained. */
 con_nx2_stop(b);
 int fd=socket(AF_INET,SOCK_DGRAM,0);assert(fd>=0);
 struct sockaddr_in local={.sin_family=AF_INET,.sin_port=0,.sin_addr.s_addr=htonl(INADDR_LOOPBACK)};
 assert(!bind(fd,(struct sockaddr *)&local,sizeof(local)));socklen_t n=sizeof(local);
 assert(!getsockname(fd,(struct sockaddr *)&local,&n));
 assert(con_cloud_config_default(&config)==CON_OK);
 config.address="127.0.0.1";config.port=ntohs(local.sin_port);
 config.session_id="nuplay-local-test";config.launch_spec="{}";
 /* The upstream worker may send a datagram only to this bound loopback socket. */
 assert(con_nx2_start(b,&config)==CON_OK);
 struct pollfd pfd={fd,POLLIN,0};assert(poll(&pfd,1,5000)==1&&(pfd.revents&POLLIN));
 unsigned char discard[2048];assert(recv(fd,discard,sizeof(discard),0)>0);
 assert(con_nx2_status(b).state!=CNX2_CONNECTED);
 con_nx2_stop(b);assert(con_nx2_status(b).state==CNX2_IDLE);
 close(fd);con_nx2_destroy(b);
 printf("Real Con engine %s / ABI %u: linked adapter, defaults, rejected incomplete session, local UDP worker and clean stop PASS (loopback only)\n",version,CON_ENGINE_ABI_VERSION);
}
