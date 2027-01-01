#ifndef NX2_HOMEBREW_H
#define NX2_HOMEBREW_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>
#include <dirent.h>
#include <sys/stat.h>
typedef struct {int count;char names[128][256];} HbList;
static inline int hb_name(const char *n){size_t z=strlen(n);if(z<5||z>255||n[0]=='.'||strcasecmp(n+z-4,".nro"))return 0;for(size_t i=0;i<z;i++){unsigned char c=n[i];if(c<32||c==127||c=='/'||c=='\\'||c==':')return 0;}return 1;}
static inline int hb_path(char *out,size_t cap,const char *dir,const char *name){if(!hb_name(name))return 0;int n=snprintf(out,cap,"%s/%s",dir,name);return n>0&&(size_t)n<cap;}
static inline int hb_valid(const char *path){struct stat st;if(stat(path,&st)||!S_ISREG(st.st_mode)||st.st_size<128)return 0;FILE *f=fopen(path,"rb");if(!f)return 0;unsigned char b[32];size_t n=fread(b,1,sizeof(b),f);fclose(f);if(n!=sizeof(b)||memcmp(b+16,"NRO0",4))return 0;uint32_t z=(uint32_t)b[24]|(uint32_t)b[25]<<8|(uint32_t)b[26]<<16|(uint32_t)b[27]<<24;return z>=128&&(uint64_t)z<=(uint64_t)st.st_size;}
static inline int hb_cmp(const void *a,const void *b){return strcasecmp((const char*)a,(const char*)b);}
static inline void hb_scan(const char *dir,HbList *l){l->count=0;DIR *d=opendir(dir);if(!d)return;struct dirent *e;while(l->count<128&&(e=readdir(d))){char path[600];if(hb_path(path,sizeof(path),dir,e->d_name)&&hb_valid(path)){strcpy(l->names[l->count++],e->d_name);}}closedir(d);qsort(l->names,l->count,sizeof(l->names[0]),hb_cmp);}

/* Recursive discovery is separate from the legacy flat list API. */
typedef struct { int count; int truncated; char paths[128][600]; } HbCatalog;
static inline int hb_safe_component(const char *n) {
    if (!n || !*n || n[0]=='.') return 0;
    for (;*n;n++) { unsigned char c=(unsigned char)*n;
        if(c<32 || c==127 || c=='/' || c=='\\' || c==':') return 0;
    }
    return 1;
}
static inline void hb_catalog_walk(const char *dir,HbCatalog *l,unsigned depth) {
    if(depth>8) { l->truncated=1; return; }
    DIR *d=opendir(dir); if(!d)return;
    struct dirent *e;
    while((e=readdir(d))) {
        if(!hb_safe_component(e->d_name))continue;
        char path[600]; int n=snprintf(path,sizeof(path),"%s/%s",dir,e->d_name);
        if(n<0 || (size_t)n>=sizeof(path)){l->truncated=1;continue;}
        struct stat st; if(lstat(path,&st))continue;
        if(S_ISDIR(st.st_mode))hb_catalog_walk(path,l,depth+1);
        else if(S_ISREG(st.st_mode)&&hb_name(e->d_name)&&hb_valid(path)){
            if(l->count>=128){l->truncated=1;break;}
            strcpy(l->paths[l->count++],path);
        }
        if(l->count>=128){l->truncated=1;break;}
    }
    closedir(d);
}
static inline void hb_catalog_scan(const char *dir,HbCatalog *l) {
    l->count=0;l->truncated=0;
    hb_catalog_walk(dir,l,0);
    qsort(l->paths,l->count,sizeof(l->paths[0]),hb_cmp);
}

#endif
