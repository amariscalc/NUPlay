#ifndef CON_LOCAL_WORKER_H
#define CON_LOCAL_WORKER_H
#include "con_nx2.h"
/* Diagnostic-only local UDP sink; no reply, no external traffic or credentials. */
int con_local_worker_start(ConNx2 *,int *);
int con_local_worker_seen(int);
void con_local_worker_stop(ConNx2 *,int *);
#endif
