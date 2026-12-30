/* dump.h's console, for the tests on a computer: a "cartridge" is the folder ./card (exefs/, romfs.bin, control.nacp, icon.jpg). */
static FILE *dm_romfs_f,*dm_out_f;static int dm_read_fail=-1;
static const char *dm_code(void){return "test";}
static unsigned char *dm_whole(const char *p,size_t *n){
 FILE *f=fopen(p,"rb");if(!f)return NULL;fseek(f,0,SEEK_END);*n=(size_t)ftell(f);rewind(f);
 unsigned char *b=malloc(*n+1);if(b&&fread(b,1,*n,f)!=*n){free(b);b=NULL;}fclose(f);return b;}
static int dm_open(void){
 struct stat st;DIR *d=opendir("card/exefs");struct dirent *e;if(!d)return 0;
 dg.id=0x0400123412340000ull;dg.version=0x10000;dm_nexe=0;
 while((e=readdir(d))&&dm_nexe<DM_EXEFS_MAX){if(e->d_name[0]=='.')continue;char p[400];snprintf(p,sizeof(p),"card/exefs/%s",e->d_name);
  if(!stat(p,&st)){snprintf(dm_exe[dm_nexe].name,64,"%.63s",e->d_name);dm_exe[dm_nexe++].size=(uint64_t)st.st_size;}}
 closedir(d);
 if((dm_romfs_f=fopen("card/romfs.bin","rb"))){fseeko(dm_romfs_f,0,SEEK_END);dg.romfs_size=(uint64_t)ftello(dm_romfs_f);}
 dg.nacp=dm_whole("card/control.nacp",&dg.nacp_n);dg.icon=dm_whole("card/icon.jpg",&dg.icon_n);dg.npdm=dm_whole("card/exefs/main.npdm",&dg.npdm_n);return 1;}
static void dm_shut(void){if(dm_romfs_f)fclose(dm_romfs_f);dm_romfs_f=NULL;}
static int dm_read(int kind,uint64_t src,uint64_t off,void *b,size_t n){
 if(dm_read_fail>=0&&!dm_read_fail--)return 0;
 if(kind==DM_ROMFS)return !fseeko(dm_romfs_f,(off_t)off,SEEK_SET)&&fread(b,1,n,dm_romfs_f)==n;
 char p[400];snprintf(p,sizeof(p),"card/exefs/%s",dm_exe[src].name);FILE *f=fopen(p,"rb");if(!f)return 0;
 int ok=!fseeko(f,(off_t)off,SEEK_SET)&&fread(b,1,n,f)==n;fclose(f);return ok;}
static int dm_make(uint64_t size){(void)size;return (dm_out_f=fopen(dm_part,"wb+"))!=NULL;}
static int dm_write(uint64_t at,const void *b,size_t n){return !fseeko(dm_out_f,(off_t)at,SEEK_SET)&&fwrite(b,1,n,dm_out_f)==n;}
static int dm_close(void){int ok=1;if(dm_out_f){if(dm_end)ok=!fflush(dm_out_f)&&!ftruncate(fileno(dm_out_f),(off_t)dm_end);if(fclose(dm_out_f))ok=0;}dm_out_f=NULL;return ok;}
static int dm_test_in=1;static int dm_inserted(void){return dm_test_in;}static void dm_inserted_end(void){}
