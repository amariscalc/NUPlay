#ifndef CON_TICKET_H
#define CON_TICKET_H
#include "con_nx2.h"
enum { CN_TICKET_KEY=32,CN_TICKET_NONCE=24,CN_TICKET_MAC=16,CN_TICKET_HEADER=44,CN_TICKET_SPEC=32768,CN_TICKET_MAX=CN_TICKET_HEADER+127+CN_TICKET_SPEC+CN_TICKET_MAC };
typedef struct {
    ConCloudConfig config;
    char address[16],session[128],spec[CN_TICKET_SPEC+1];
} ConTicket;
/* Secretbox (XSalsa20-Poly1305) authenticated session handoff. No PSN tokens. */
int con_ticket_open(ConTicket *,const uint8_t *,size_t,const uint8_t *,const uint8_t *);
void con_ticket_clear(ConTicket *);
int con_ticket_receive(ConTicket *,int fd,const uint8_t *,unsigned timeout_ms);
#endif
