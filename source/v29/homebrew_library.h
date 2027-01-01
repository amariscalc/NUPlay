#ifndef NX2_HOMEBREW_LIBRARY_H
#define NX2_HOMEBREW_LIBRARY_H
#include "homebrew.h"
typedef struct { int count; char paths[128][600]; } HbLibrary;
/* Paths are explicitly selected by the user; discovery never calls add. */
static inline int hb_library_path(const char *p) {
    if(!p || strlen(p)>=600) return 0;
    if(!strncmp(p,"sdmc:/",6)) p+=5;
    if(*p!='/') return 0;
    const char *s=p+1;
    while(*s){
        const char *e=strchr(s,'/'); size_t n=e?(size_t)(e-s):strlen(s);
        if(!n || (n==1&&s[0]=='.') || (n==2&&s[0]=='.'&&s[1]=='.'))return 0;
        for(size_t i=0;i<n;i++){unsigned char c=s[i];if(c<32||c==127||c==':'||c=='\\')return 0;}
        if(!e)return hb_name(s);
        s=e+1;
    }
    return 0;
}
static inline int hb_library_find(const HbLibrary *l,const char *p){
    for(int i=0;i<l->count;i++)if(!strcasecmp(l->paths[i],p))return i;
    return -1;
}
static inline int hb_library_add(HbLibrary *l,const char *p){
    if(!hb_library_path(p)||!hb_valid(p)||l->count>=128||hb_library_find(l,p)>=0)return 0;
    strcpy(l->paths[l->count++],p);return 1;
}
static inline int hb_library_remove(HbLibrary *l,int i){
    if(i<0||i>=l->count)return 0;
    memmove(l->paths+i,l->paths+i+1,(size_t)(l->count-i-1)*sizeof(l->paths[0]));
    --l->count;return 1;
}
static inline int hb_library_load(HbLibrary *l,const char *file){
    l->count=0;FILE *f=fopen(file,"r");if(!f)return 0;
    char line[602];
    while(l->count<128&&fgets(line,sizeof(line),f)){
        size_t n=strlen(line);
        if(n&&line[n-1]!='\n'&&!feof(f)){int c;while((c=fgetc(f))!=EOF&&c!='\n'){}continue;}
        line[strcspn(line,"\r\n")]=0;
        /* Preserve missing files so the UI can offer relinking. */
        if(hb_library_path(line)&&hb_library_find(l,line)<0)strcpy(l->paths[l->count++],line);
    }
    int ok=!ferror(f);fclose(f);return ok;
}
/* Write a staged file; caller commits it using NUPlay's existing fop_replace. */
static inline int hb_library_stage(const HbLibrary *l,const char *temp){
    FILE *f=fopen(temp,"w");if(!f)return 0;
    int ok=1;
    for(int i=0;i<l->count&&ok;i++)ok=fprintf(f,"%s\n",l->paths[i])>0;
    if(fclose(f))ok=0;
    if(!ok)remove(temp);
    return ok;
}
#endif
