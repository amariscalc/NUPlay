#ifndef NX2_HOMEBREW_H
#define NX2_HOMEBREW_H
#include <stdio.h>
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
#endif
