#include <stdint.h>
const uint32_t own_table[4]={3,5,7,11};
uint32_t own_mix(uint32_t x){return (x^0x5a5a5a5au)*33u+own_table[x&3];}
