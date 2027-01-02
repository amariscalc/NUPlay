#ifndef NX2_HOMEBREW_CATALOG_H
#define NX2_HOMEBREW_CATALOG_H
#include "homebrew_upstream.h"
typedef struct {const char *title,*repo,*asset,*nro,*description;} HbRecommendation;
/* Only entries with verified release assets should be enabled.
 * DreamNX2 is deliberately omitted until its first published release. */
static const HbRecommendation hb_recommended[]={
 {"JKSV","J-D-K/JKSV","JKSV.nro","JKSV.nro","Save data manager"},
 {"Checkpoint","FlagBrew/Checkpoint","Checkpoint.nro","Checkpoint.nro","Save data manager"},
 {"NX-Shell","joel16/NX-Shell","NX-Shell.nro","NX-Shell.nro","File manager"}
};
#define HB_RECOMMENDED_COUNT (sizeof(hb_recommended)/sizeof(hb_recommended[0]))
static int hb_recommended_source(unsigned i,HbUpstream *u){
 if(!u||i>=HB_RECOMMENDED_COUNT)return 0;
 const HbRecommendation *r=&hb_recommended[i];
 if(!hb_repo_valid(r->repo)||strlen(r->asset)>=sizeof(u->asset))return 0;
 memset(u,0,sizeof(*u));strcpy(u->repo,r->repo);strcpy(u->asset,r->asset);return 1;
}
#endif
