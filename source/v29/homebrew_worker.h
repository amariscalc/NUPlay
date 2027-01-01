#ifndef NX2_HOMEBREW_WORKER_H
#define NX2_HOMEBREW_WORKER_H
#include "homebrew_upstream_net.h"
#include "homebrew_sources.h"
enum {HB_JOB_IDLE,HB_JOB_SEARCH,HB_JOB_CHECK};
typedef struct {
 int mode,count,success;
 HbMetadata metadata;
 HbUpstream source,candidates[10];
 MMRelease release;
 MMJob transport;
} HbJob;
static HbJob hb_job;
#ifndef UI_PREVIEW
static Thread hb_thread;
static int hb_thread_open;
#endif
static void hb_worker(void *arg){
 HbJob *j=arg;
#ifdef NX2_NET
#ifndef UI_PREVIEW
 media_net_lock();
 int net=R_SUCCEEDED(socketInitializeDefault());
#else
 int net=1;
#endif
 if(net&&!mm_cancelled(&j->transport)&&!curl_global_init(CURL_GLOBAL_DEFAULT)){
  CURL *c=mm_curl(&j->transport);
  if(c){
   if(j->mode==HB_JOB_SEARCH){
    int n=hb_search_online(c,&j->transport,&j->metadata,j->candidates,10);
    j->count=n>0?n:0;j->success=n>=0;
   }else if(j->mode==HB_JOB_CHECK)j->success=hb_check_online(c,&j->transport,&j->source,&j->release);
   curl_easy_cleanup(c);
  }
  curl_global_cleanup();
 }
#ifndef UI_PREVIEW
 if(net)socketExit();
 media_net_unlock();
#endif
#endif
 if(mm_cancelled(&j->transport))j->success=0;
 atomic_store(&j->transport.done,1);
}
static int hb_job_start(int mode,const HbMetadata *m,const HbUpstream *u){
 if(hb_job.mode!=HB_JOB_IDLE||(mode!=HB_JOB_SEARCH&&mode!=HB_JOB_CHECK))return 0;
 if((mode==HB_JOB_SEARCH&&!m)||(mode==HB_JOB_CHECK&&!u))return 0;
 hb_job.mode=mode;hb_job.count=hb_job.success=0;
 if(m)hb_job.metadata=*m;
 if(u)hb_job.source=*u;
 memset(&hb_job.release,0,sizeof(hb_job.release));
 atomic_store(&hb_job.transport.stop,0);atomic_store(&hb_job.transport.done,0);
#ifndef UI_PREVIEW
 if(R_SUCCEEDED(threadCreate(&hb_thread,hb_worker,&hb_job,NULL,0x40000,0x2D,-2))){
  if(R_SUCCEEDED(threadStart(&hb_thread))){hb_thread_open=1;return 1;}
  threadClose(&hb_thread);
 }
#endif
 hb_job.mode=HB_JOB_IDLE;return 0;
}
static int hb_job_ready(void){return hb_job.mode!=HB_JOB_IDLE&&atomic_load(&hb_job.transport.done);}
static void hb_job_cancel(void){if(hb_job.mode!=HB_JOB_IDLE)atomic_store(&hb_job.transport.stop,1);}
static void hb_job_finish(void){
#ifndef UI_PREVIEW
 if(hb_thread_open){threadWaitForExit(&hb_thread);threadClose(&hb_thread);hb_thread_open=0;}
#endif
 hb_job.mode=HB_JOB_IDLE;
}
static void hb_job_shutdown(void){hb_job_cancel();hb_job_finish();}
#endif
