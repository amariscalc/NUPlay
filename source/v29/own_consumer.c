#include <stdint.h>
extern const uint32_t own_table[4];
extern uint32_t own_mix(uint32_t);
int own_relink_selftest(void){
 const uint32_t reference[4]={3,5,7,11};uint32_t (*volatile fn)(uint32_t)=own_mix;
 for(uint32_t i=0;i<4096;i++){uint32_t x=i*2654435761u;if(own_table[x&3]!=reference[x&3]||fn(x)!=((x^0x5a5a5a5au)*33u+reference[x&3]))return 0;}return 1;
}
