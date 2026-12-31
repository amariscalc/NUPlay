/* The picture of a Switch 2 game, wherever it is: covers/<the file's name>.jpg or .png (the user's own, in the games' folder), the NUP's
 * metadata (artwork.h), an icon file kept in the NUP beside the game's folders, and the console's own icon of the game when it has the game. */
#define NC_CONTROL (1u<<20)  /* (a Switch 2 game's control data is larger than NsApplicationControlData: mtp/saves.c) */
static void nc_file(Artwork *a,const char *path){
 FILE *f=fopen(path,"rb");if(!f)return;uint8_t *b=NULL;long z;
 if(!fseek(f,0,SEEK_END)&&(z=ftell(f))>0&&(unsigned long)z<=ART_CAP&&!fseek(f,0,SEEK_SET)&&(b=malloc((size_t)z))&&fread(b,1,(size_t)z,f)==(size_t)z)meta_image(a,b,(size_t)z);
 free(b);fclose(f);}
/* the cover the user chose for a game (pick.h): NUPlay's own copy, by the game's console and file */
static void pick_path(char *o,size_t cap,const char *tag,const char *file){
 uint64_t h=0xcbf29ce484222325ull;for(const unsigned char *p=(const unsigned char*)file;*p;p++)h=(h^(*p>='A'&&*p<='Z'?*p+32u:*p))*0x100000001b3ull;
 snprintf(o,cap,"%s/covers/%s/%016llx.png",ROOT,tag,(unsigned long long)h);}
/* covers/<the file's name>.jpg, .png or .jpeg of a folder: 0 when its path is too long */
static int covers_path(char *o,size_t cap,const char *dir,const char *file,int k){
 static const char *const ext[]={"jpg","png","jpeg"};const char *s=strrchr(file,'/');if(s)file=s+1;const char *dot=strrchr(file,'.');
 int n=snprintf(o,cap,"%s/covers/%.*s.%s",dir,dot?(int)(dot-file):(int)strlen(file),file,ext[k]);return n>0&&(size_t)n<cap;}
static void nc_covers(Artwork *a,const char *path){
 static const char *const ext[]={"jpg","png","jpeg"};const char *slash=strrchr(path,'/'),*name=slash?slash+1:path,*dot=strrchr(name,'.');char p[1200];
 for(int k=0;k<3&&!a->art;k++){
  int n=snprintf(p,sizeof(p),"%.*scovers/%.*s.%s",(int)(name-path),path,dot?(int)(dot-name):(int)strlen(name),name,ext[k]);
  if(n>0&&(size_t)n<sizeof(p))nc_file(a,p);}}
/* the pictures among a folder's own files. pass 0: the American English icon; 1: any icon */
static void nc_folder(Artwork *a,GNup *n,uint32_t dir,int pass){
 uint32_t first,count;if(!g_children(n,dir,&first,&count))return;
 for(uint32_t k=0;k<count&&k<256&&!a->art;k++){
  uint32_t node=g_child(n,first,k);if(node<n->ndirs||node-n->ndirs>=n->nfiles)continue;
  const uint8_t *f=g_file(n,node-n->ndirs);uint32_t l=g_le32(f+4);const uint8_t *s=g_name(n,g_le32(f),l);uint64_t z=g_le64(f+8);
  if(!s||l<4||l>255||strncasecmp((const char*)s,"icon",4)||z<8||z>ART_CAP)continue;
  char name[256];memcpy(name,s,l);name[l]=0;if(!pass&&!strstr(name,"AmericanEnglish"))continue;
  uint8_t *b=malloc((size_t)z);if(b&&g_prefix(n,node-n->ndirs,b,(size_t)z))meta_image(a,b,(size_t)z);free(b);}}
static void nc_inside(Artwork *a,GNup *n){
 for(uint32_t i=0;i<n->npk&&!a->art;i++){
  const uint8_t *p=g_pk(n,i);uint32_t root=g_le32(p+8),first,count;
  for(int pass=0;pass<2&&!a->art;pass++){
   nc_folder(a,n,root,pass);
   if(!g_children(n,root,&first,&count))continue;
   for(uint32_t k=0;k<count&&k<16&&!a->art;k++){uint32_t d=g_child(n,first,k);if(d<n->ndirs&&d!=root&&d!=g_le32(p+12)&&d!=g_le32(p+16))nc_folder(a,n,d,pass);}}}}
/* the numbers the console can know a package's game by: its own, and the Switch game's that a Switch 2 Edition is made on */
static int nc_titles(const GNup *n,uint64_t *out,int cap){
 int c=0;for(uint32_t i=0;i<n->npk;i++){
  const uint8_t *p=g_pk(n,i);uint64_t t=g_le64(p)&~0xFFFull;if(!t||p[0x18]>2)continue;
  if(p[0x18]==2)t&=~0x1FFFull;  /* (add-on content's numbers are the game's and 0x1000) */
  uint64_t both[2]={t,(t>>56)==4?(t&0x00FFFFFFFFFFFFFFull)|1ull<<56:t};
  for(int k=0;k<2;k++){int had=0;for(int j=0;j<c;j++)had|=out[j]==both[k];if(!had&&c<cap)out[c++]=both[k];}}
 return c;}
static void nc_console(Artwork *a,const GNup *n){
 uint64_t id[8];int c=nc_titles(n,id,8);(void)a;(void)id;(void)c;
#ifndef HOST_TEST
 if(!c||R_FAILED(nsInitialize()))return;
 NsApplicationControlData *d=malloc(NC_CONTROL);
 for(int i=0;d&&i<c&&!a->art;i++)for(int how=0;how<4&&!a->art;how++){
  u64 z=0;u32 more=0;
  Result rc=how?nsGetApplicationControlData2(NsApplicationControlSource_Storage,id[i],d,NC_CONTROL,how==2,how==3,&z,&more):nsGetApplicationControlData(NsApplicationControlSource_Storage,id[i],d,NC_CONTROL,&z);
  if(R_SUCCEEDED(rc)&&z>sizeof(d->nacp)&&z<=NC_CONTROL)meta_image(a,(const uint8_t*)d+sizeof(d->nacp),(size_t)z-sizeof(d->nacp));}
 free(d);nsExit();
#endif
}
/* the game's own, without the user's */
static int cover_own(const char *path,Artwork *a){
 int ok=artwork_read(path,a);if(a->art)return ok;
 GNup n;if(!g_open(&n,path)){nc_inside(a,&n);if(!a->art)nc_console(a,&n);}
 g_close(&n);return ok;}
/* mine: the one the user chose (pick_path), or NULL. It goes first, then the one in covers/ (the pixels stay as they were when there is none) */
static int cover_find(const char *path,const char *mine,Artwork *a){
 int ok=artwork_read(path,a),art=a->art;
 a->art=0;if(mine)nc_file(a,mine);if(!a->art)nc_covers(a,path);if(!a->art)a->art=art;
 return a->art?ok:cover_own(path,a);}
