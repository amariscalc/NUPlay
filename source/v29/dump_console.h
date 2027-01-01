/* dump.h's console: the cartridge's game found (ncm), its files opened as the console opens them, and the NUP file on the card.
 * How each part is reached was learnt from kaiHEN's documentation, and from what YADT (porwao) and KaiDump document; the code is
 * NUPlay's own. */
#include <kaihen.h>
static Service dm_fs,dm_ldr,dm_own;static FsFileSystem dm_code_fs;static FsStorage dm_data_st;static FsFile dm_exe_f,dm_out_f;
static int dm_code_open,dm_data_open,dm_out_open,dm_exe_open=-1,dm_ncm;static Result dm_rc;
static const char *dm_code(void){static char s[24];snprintf(s,sizeof(s),"%04u-%04u",2000+(unsigned)R_MODULE(dm_rc),(unsigned)R_DESCRIPTION(dm_rc));return s;}
static int dm_ok(const char *what,Result r){dm_rc=r;if(R_FAILED(r))dm_log("%s: %08X (%s)",what,(unsigned)r,dm_code());return R_SUCCEEDED(r);}
typedef struct {NcmContentMetaKey key;NcmStorageId place;NcmContentInfo info[64];int n;} DmMeta;
typedef struct {char path[FS_MAX_PATH];u64 program;u8 attr,offset;NcmStorageId place;} DmContent;

static int dm_infos(NcmContentMetaDatabase *db,DmMeta *m){
 m->n=0;for(;;){s32 n=0;if(!dm_ok("ListContentInfo",ncmContentMetaDatabaseListContentInfo(db,&n,m->info+m->n,16,&m->key,m->n)))return 0;
  m->n+=n;if(n<16||m->n+16>64)return 1;}}
static int dm_content(const DmMeta *m,const NcmContentInfo *i,DmContent *c){
 NcmContentStorage s;memset(c,0,sizeof(*c));c->place=m->place;c->attr=i->attr&FsContentAttributes_All;c->offset=i->id_offset;
 if(!dm_ok("OpenContentStorage",ncmOpenContentStorage(&s,m->place)))return 0;
 int ok=dm_ok("GetPath",ncmContentStorageGetPath(&s,c->path,sizeof(c->path),&i->content_id));
 if(R_FAILED(ncmContentStorageGetProgramId(&s,&c->program,&i->content_id,(FsContentAttributes)c->attr)))c->program=(m->key.id&~0xfffull)+i->id_offset;
 ncmContentStorageClose(&s);return ok;}
/* the newest one of a title in a storage */
static int dm_meta(u64 id,NcmStorageId place,DmMeta *m){
 NcmContentMetaDatabase db;m->place=place;if(R_FAILED(ncmOpenContentMetaDatabase(&db,place)))return 0;
 int ok=R_SUCCEEDED(ncmContentMetaDatabaseGetLatestContentMetaKey(&db,&m->key,id))&&dm_infos(&db,m);
 ncmContentMetaDatabaseClose(&db);return ok;}
/* the Switch 2 program of a title (the first one, when it has several); "want" when a given one is looked for */
static int dm_program(const DmMeta *m,u64 want,DmContent *best){
 int found=0;DmContent c;
 for(int i=0;i<m->n;i++){if(m->info[i].content_type!=NcmContentType_Program||!dm_content(m,&m->info[i],&c))continue;
  dm_log(" program %016lX, attributes %u, %s",c.program,c.attr,c.path);
  if(want?c.program!=want:c.program>>56!=4)continue;
  if(!found||(c.program&0xfff)<(best->program&0xfff)){*best=c;found=1;}}
 return found;}
static int dm_control(const DmMeta *m,u8 offset,DmContent *c){
 for(int pass=0;pass<2;pass++)for(int i=0;i<m->n;i++)if(m->info[i].content_type==NcmContentType_Control&&(pass||m->info[i].id_offset==offset))return dm_content(m,&m->info[i],c);
 return 0;}

/* a session of its own with the file system's service: should it be closed on NUPlay, the card's stays */
static int dm_session(void){
 if(serviceIsActive(&dm_fs))return 1;
 Result r=smGetServiceWrapper(&dm_fs,smEncodeName("fsp-srv"));if(R_SUCCEEDED(r))r=serviceConvertToDomain(&dm_fs);
 if(!dm_ok("fsp-srv",r)){serviceClose(&dm_fs);memset(&dm_fs,0,sizeof(dm_fs));return 0;}
 return 1;}
static Result dm_fs_open(u32 cmd,const void *in,size_t n,const char *path,Service *out){
 u8 b[0x30];Result r=0;
 for(int longer=0;longer<2;longer++){  /* (a newer system may ask for more than is known: zeros, then) */
  if(!dm_session())return dm_rc;
  memset(b,0,sizeof(b));memcpy(b,in,n);SfDispatchParams p;memset(&p,0,sizeof(p));
  p.buffer_attrs.attr0=SfBufferAttr_HipcPointer|SfBufferAttr_In;p.buffers[0].ptr=path;p.buffers[0].size=FS_MAX_PATH;p.out_num_objects=1;p.out_objects=out;
  serviceAssumeDomain(&dm_fs);r=serviceDispatchImpl(&dm_fs,cmd,b,(u32)(longer?n+0x10:n),NULL,0,p);
  if(R_VALUE(r)!=0xf601)return r;
  dm_log("fsp-srv closed the session on command %u",cmd);serviceClose(&dm_fs);memset(&dm_fs,0,sizeof(dm_fs));}
 return r;}

/* Where the console looks for a program, told for a moment: with an update installed it would open that one's files. It is the
 * path service's memory only, and what it said before is put back. */
typedef struct {LrRegisteredLocationResolver r;u64 program,owner;u8 attr[16];char path[FS_MAX_PATH];int open,had,set;} DmPlace;
static Result dm_place_put(DmPlace *p,const char *path,u8 attr){
 struct {u64 program,owner;u8 attr[16];} in={p->program,p->owner,{attr}};
 return serviceDispatchIn(&p->r.s,1,in,.buffer_attrs={SfBufferAttr_FixedSize|SfBufferAttr_HipcPointer|SfBufferAttr_In},.buffers={{path,FS_MAX_PATH}});}
static int dm_place_set(DmPlace *p,const DmContent *c,u64 owner){
 memset(p,0,sizeof(*p));p->program=c->program;p->owner=owner;
 if(!dm_ok("lr",lrInitialize()))return 0;
 if(!dm_ok("OpenRegisteredLocationResolver",lrOpenRegisteredLocationResolver(&p->r))){lrExit();return 0;}
 p->open=1;
 Result r=serviceDispatchInOut(&p->r.s,0,p->program,p->attr,.buffer_attrs={SfBufferAttr_FixedSize|SfBufferAttr_HipcPointer|SfBufferAttr_Out},.buffers={{p->path,FS_MAX_PATH}});
 p->had=R_SUCCEEDED(r);
 if(p->had&&!strncmp(p->path,c->path,FS_MAX_PATH))return 1;
 if(!p->had&&R_MODULE(r)!=8){dm_ok("ResolveProgramPath",r);return 0;}  /* (not "it isn't known": what to put back isn't either) */
 p->set=dm_ok("RegisterProgramPath",dm_place_put(p,c->path,c->attr));return p->set;}
static void dm_place_back(DmPlace *p){
 if(!p->open)return;
 if(p->set)for(int i=0;i<3;i++)if(dm_ok("the path put back",p->had?dm_place_put(p,p->path,p->attr[0]):serviceDispatchIn(&p->r.s,2,p->program)))break;
 serviceClose(&p->r.s);lrExit();p->open=0;}

/* the program's files, by the loader's service, which kaiHEN gives to homebrew */
static int dm_loader(void){
 Handle h=smGetServiceOverride(smEncodeName("fsp-ldr"));
 if(h!=INVALID_HANDLE){serviceCreate(&dm_ldr,h);dm_ldr.own_handle=0;return 1;}
 Service ro,hen;Result r=kaihenGetRoSession(&ro);if(R_SUCCEEDED(r))r=kaihenOpenHomebrewSession(&ro,&hen);
 if(R_SUCCEEDED(r)){r=serviceDispatch(&hen,23,.out_handle_attrs={SfOutHandleAttr_HipcCopy},.out_handles=&h);serviceClose(&hen);}  /* (GetLoaderRoot) */
 if(!dm_ok("kaiHEN's loader service",r))return 0;
 serviceCreate(&dm_ldr,h);return 1;}
static Result dm_exefs_try(const DmContent *c,NcmStorageId place){
 static u8 info[0x1a4];const struct {u8 attr,storage;u64 program;} in={c->attr,(u8)place,c->program};
 return serviceDispatchIn(&dm_ldr,0,in,.buffer_attrs={SfBufferAttr_HipcMapAlias|SfBufferAttr_Out},.buffers={{info,sizeof(info)}},.out_num_objects=1,.out_objects=&dm_code_fs.s);}
static int dm_exefs_open(const DmContent *c,NcmStorageId place,u64 owner,int updated){
 if(!dm_loader())return 0;
 Result r=updated?1:dm_exefs_try(c,place);if(!updated)dm_ok("exefs",r);
 if(R_FAILED(r)){DmPlace p;if(dm_place_set(&p,c,owner)){r=dm_exefs_try(c,place);dm_ok("exefs, with its path",r);}dm_place_back(&p);}
 dm_rc=r;dm_code_open=R_SUCCEEDED(r);return dm_code_open;}
/* one of its modules, that kaiHEN or a plugin of it adds to every game: the same bytes as a .nso of its folder */
static int dm_equal(const char *path,int k){
 FILE *f=fopen(path,"rb");if(!f)return 0;uint8_t *a=malloc(0x40000),*b=malloc(0x40000);int same=a&&b;
 for(uint64_t at=0;same&&at<dm_exe[k].size;){uint64_t n=dm_exe[k].size-at;if(n>0x40000)n=0x40000;same=fread(a,1,n,f)==n&&dm_read(DM_EXEFS,(uint64_t)k,at,b,n)&&!memcmp(a,b,n);at+=n;}
 free(a);free(b);fclose(f);return same;}
static int dm_added(const char *dir,int k,int depth){
 DIR *d=opendir(dir);struct dirent *e;struct stat st;int yes=0;if(!d)return 0;
 while(!yes&&(e=readdir(d))){char p[600];if(e->d_name[0]=='.'||snprintf(p,sizeof(p),"%s/%s",dir,e->d_name)>=(int)sizeof(p)||stat(p,&st))continue;
  if(S_ISDIR(st.st_mode))yes=depth<4&&dm_added(p,k,depth+1);else yes=(uint64_t)st.st_size==dm_exe[k].size&&dm_equal(p,k);}
 closedir(d);return yes;}
static int dm_exefs_list(void){
 FsDir d;dm_nexe=0;char root[FS_MAX_PATH]="/";
 if(!dm_ok("exefs folder",fsFsOpenDirectory(&dm_code_fs,root,FsDirOpenMode_ReadFiles,&d)))return 0;
 static FsDirectoryEntry e[8];s64 n;Result r;
 while(R_SUCCEEDED(r=fsDirRead(&d,&n,8,e))&&n>0)for(s64 i=0;i<n&&dm_nexe<DM_EXEFS_MAX;i++){
  if(strlen(e[i].name)>=sizeof(dm_exe[0].name))continue;
  if(dm_exe_open>=0){fsFileClose(&dm_exe_f);dm_exe_open=-1;}  /* (a file left out gives its number to the next one) */
  snprintf(dm_exe[dm_nexe].name,sizeof(dm_exe[0].name),"%s",e[i].name);dm_exe[dm_nexe].size=(uint64_t)e[i].file_size;
  if(!strncmp(e[i].name,"subsdk",6)&&dm_added(SD_PREFIX "/kaihen",dm_nexe,0)){dm_log(" exefs %s left out: it is kaiHEN's or a plugin's",e[i].name);continue;}
  dm_log(" exefs %s, %" PRIu64,dm_exe[dm_nexe].name,dm_exe[dm_nexe].size);dm_nexe++;}
 fsDirClose(&d);if(dm_exe_open>=0){fsFileClose(&dm_exe_f);dm_exe_open=-1;}
 int main_there=0;for(int k=0;k<dm_nexe;k++)main_there|=!strcmp(dm_exe[k].name,"main");
 return dm_ok("exefs list",r)&&main_there;}

/* the game's data. "joined": with its update, as the console gives it to the running game */
static int dm_romfs_open(const DmContent *c,int joined){
 Result r;
 if(joined){Handle h;r=smGetServiceOriginal(&h,smEncodeName("fsp-srv"));
  if(R_SUCCEEDED(r)){serviceCreate(&dm_own,h);const u64 pid=0;r=serviceDispatchIn(&dm_own,1,pid,.in_send_pid=true);}
  if(R_SUCCEEDED(r))r=serviceDispatch(&dm_own,200,.out_num_objects=1,.out_objects=&dm_data_st.s);
 }else{const struct {u8 attr,pad[3];u32 type;} in={c->attr,{0},1};r=dm_fs_open(206,&in,sizeof(in),c->path,&dm_data_st.s);}
 if(!dm_ok(joined?"romfs, with the update":"romfs",r))return 0;
 dm_data_open=1;s64 size=0;if(!dm_ok("romfs size",fsStorageGetSize(&dm_data_st,&size)))return 0;
 dg.romfs_size=(uint64_t)size;dm_log(" romfs %" PRIu64,dg.romfs_size);return 1;}
static unsigned char *dm_whole(FsFileSystem *fs,const char *name,size_t cap,size_t *n){
 char p[FS_MAX_PATH]={0};snprintf(p,sizeof(p),"/%s",name);FsFile f;s64 size=0;u64 got=0;*n=0;
 if(R_FAILED(fsFsOpenFile(fs,p,FsOpenMode_Read,&f)))return NULL;
 unsigned char *b=NULL;
 if(R_SUCCEEDED(fsFileGetSize(&f,&size))&&size>0&&(uint64_t)size<=cap&&(b=malloc((size_t)size))){
  if(R_FAILED(fsFileRead(&f,0,b,(u64)size,FsReadOption_None,&got))||got!=(u64)size){free(b);b=NULL;}else *n=(size_t)size;}
 fsFileClose(&f);return b;}
/* the name and the icon: a game without them is dumped all the same */
static void dm_about(const DmContent *c,u64 program){
 FsFileSystem fs;const u8 tries[2]={FsContentAttributes_All,c->attr};Result r=1;
 for(int i=0;i<2&&R_FAILED(r);i++){const struct {u8 attr,pad[3];u32 type;u64 id;} in={tries[i],{0},FsFileSystemType_ContentControl,program};r=dm_fs_open(10,&in,sizeof(in),c->path,&fs.s);}
 if(!dm_ok("name and icon",r))return;
 dg.nacp=dm_whole(&fs,"control.nacp",0x100000,&dg.nacp_n);
 static const char *const es[]={"icon_Spanish.dat","icon_LatinAmericanSpanish.dat","icon_AmericanEnglish.dat","icon_BritishEnglish.dat"},*const en[]={"icon_AmericanEnglish.dat","icon_BritishEnglish.dat"},
  *const fr[]={"icon_French.dat","icon_CanadianFrench.dat","icon_BritishEnglish.dat","icon_AmericanEnglish.dat"};
 for(int i=0;i<4&&!dg.icon;i++){const char *n=ui_lang==LANG_ES?es[i]:ui_lang==LANG_FR?fr[i]:i<2?en[i]:NULL;if(n)dg.icon=dm_whole(&fs,n,2u<<20,&dg.icon_n);}
 if(!dg.icon){FsDir d;char root[FS_MAX_PATH]="/";static FsDirectoryEntry e;s64 n;
  if(R_SUCCEEDED(fsFsOpenDirectory(&fs,root,FsDirOpenMode_ReadFiles,&d))){while(!dg.icon&&R_SUCCEEDED(fsDirRead(&d,&n,1,&e))&&n>0)if(!strncmp(e.name,"icon_",5))dg.icon=dm_whole(&fs,e.name,2u<<20,&dg.icon_n);fsDirClose(&d);}}
 dm_log(" control data %u bytes, icon %u bytes",(unsigned)dg.nacp_n,(unsigned)dg.icon_n);fsFsClose(&fs);}
/* a mod kaiHEN lays over the game would go in as if it were its own */
static int dm_modded(u64 id){
 static const char *const part[]={"exefs","exefs.nsp","romfs","romfs.bin"};struct stat st;char p[200];
 for(int i=0;i<4;i++){snprintf(p,sizeof(p),SD_PREFIX "/kaihen/contents/%016" PRIx64 "/%s",(uint64_t)id,part[i]);if(!stat(p,&st)&&(i||!mem_only(id))){dm_log("a mod: %s",p);return 1;}}
 return 0;}
static int dm_no(const char *why){snprintf(dm_why,sizeof(dm_why),"%s",why);return -1;}
static int dm_nope(const char *fmt){char s[300];snprintf(s,sizeof(s),fmt,dm_code());return dm_no(s);}

static int dm_open(void){
 dm_nexe=0;dm_exe_open=-1;
 if(!dm_ok("ncm",ncmInitialize()))return dm_nope(T("The console does not list its games (%s)."));
 dm_ncm=1;
 NcmContentMetaDatabase db;Result r=ncmOpenContentMetaDatabase(&db,NcmStorageId_GameCard);
 if(!dm_ok("the cartridge",r))return 0;
 static NcmApplicationContentMetaKey keys[64];s32 total=0,n=0;r=ncmContentMetaDatabaseListApplication(&db,&total,&n,keys,64,NcmContentMetaType_Application);
 static DmMeta base,update;DmContent prog,ctrl;int found=0;u64 app=0;
 if(!dm_ok("ListApplication",r))n=0;
 dm_log("titles in the cartridge: %d",n);
 for(s32 i=0;i<n&&!found;i++){
  base.key=keys[i].key;base.place=NcmStorageId_GameCard;app=keys[i].application_id;dm_log("title %016lX v%u",app,base.key.version);
  found=dm_infos(&db,&base)&&dm_program(&base,0,&prog);}
 ncmContentMetaDatabaseClose(&db);
 if(!n)return 0;
 if(!found)return dm_no(T("It is a Switch 1 cartridge, or one this can't read: only Switch 2 ones can be dumped."));
 if(dm_modded(prog.program))return dm_no(T("This game has a mod in /kaihen/contents. Take it out first, so that it does not end up in the dump."));
 /* the update that is installed, or that came in the cartridge */
 static DmMeta m;int updated=0;const NcmStorageId places[]={NcmStorageId_SdCard,NcmStorageId_BuiltInUser,NcmStorageId_GameCard};
 for(int i=0;i<3;i++)if(dm_meta(app|0x800,places[i],&m)&&(!updated||m.key.version>update.key.version)){update=m;updated=1;}
 u64 self=0;svcGetInfo(&self,InfoType_ProgramId,CUR_PROCESS_HANDLE,0);
 dm_log("NUPlay runs as %016lX; update: %s%u",self,updated?"v":"none ",updated?update.key.version:0);
 DmContent newer;int joined=updated&&self==prog.program&&dm_program(&update,prog.program,&newer);
 if(joined&&!dm_romfs_open(&newer,1)){joined=0;if(dm_data_open)fsStorageClose(&dm_data_st);dm_data_open=0;}
 dg.id=prog.program;dg.joined=joined;dg.version=joined?update.key.version:base.key.version;dg.left_out=updated&&!joined?update.key.version:0;
 if(!joined&&!dm_romfs_open(&prog,0))return dm_nope(T("The game's data could not be opened (%s)."));
 mem_aside(prog.program,1);int opened=dm_exefs_open(joined?&newer:&prog,NcmStorageId_GameCard,app,updated);mem_aside(prog.program,0);
 if(!opened)return dm_nope(T("The game's program could not be opened (%s)."));
 if(!dm_exefs_list())return dm_nope(T("The game's program could not be read (%s)."));
 if((joined&&dm_control(&update,newer.offset,&ctrl))||dm_control(&base,prog.offset,&ctrl))dm_about(&ctrl,prog.program);
 char npdm[]="main.npdm";dg.npdm=dm_whole(&dm_code_fs,npdm,0x100000,&dg.npdm_n);
 return 1;}
static void dm_shut(void){
 if(dm_exe_open>=0)fsFileClose(&dm_exe_f);
 dm_exe_open=-1;
 if(dm_code_open)fsFsClose(&dm_code_fs);
 if(dm_data_open)fsStorageClose(&dm_data_st);
 dm_code_open=dm_data_open=0;
 serviceClose(&dm_own);serviceClose(&dm_ldr);serviceClose(&dm_fs);memset(&dm_own,0,sizeof(dm_own));memset(&dm_ldr,0,sizeof(dm_ldr));memset(&dm_fs,0,sizeof(dm_fs));
 if(dm_ncm)ncmExit();
 dm_ncm=0;}
static int dm_read_once(int kind,uint64_t src,uint64_t off,void *b,size_t n){
 if(kind==DM_ROMFS){dm_rc=fsStorageRead(&dm_data_st,(s64)off,b,n);return R_SUCCEEDED(dm_rc);}
 if(dm_exe_open!=(int)src){char p[FS_MAX_PATH]={0};if(dm_exe_open>=0)fsFileClose(&dm_exe_f);
  dm_exe_open=-1;snprintf(p,sizeof(p),"/%s",dm_exe[src].name);dm_rc=fsFsOpenFile(&dm_code_fs,p,FsOpenMode_Read,&dm_exe_f);if(R_FAILED(dm_rc))return 0;
  dm_exe_open=(int)src;}
 for(size_t at=0;at<n;){u64 got=0;dm_rc=fsFileRead(&dm_exe_f,(s64)(off+at),(char*)b+at,n-at,FsReadOption_None,&got);if(R_FAILED(dm_rc)||!got)return 0;at+=got;}
 return 1;}
static int dm_read(int kind,uint64_t src,uint64_t off,void *b,size_t n){  /* (a cartridge fails now and then for a moment) */
 for(int i=0;i<3;i++){if(dm_read_once(kind,src,off,b,n))return 1;svcSleepThread(20000000);}
 dm_log("read %d %" PRIu64 " at %" PRIu64 ", %u bytes: %08X",kind,src,off,(unsigned)n,(unsigned)dm_rc);return 0;}
static int dm_make(uint64_t size){  /* a card of the FAT32 kind takes no file of 4 GB: then in the console's own way of parts, one file to all */
 char p[FS_MAX_PATH]={0};FsFileSystem *sd=fsdevGetDeviceFileSystem("sdmc");snprintf(p,sizeof(p),"%s",sd_less(dm_part));
 if(!sd)return 0;
 dm_rc=fsFsCreateFile(sd,p,(s64)size,0);
 if(R_FAILED(dm_rc)){dm_log("the file, whole: %08X",(unsigned)dm_rc);fsFsDeleteFile(sd,p);dm_rc=fsFsCreateFile(sd,p,0,size>=0xFFFFFFFFull?FsCreateOption_BigFile:0);}
 if(!dm_ok("the file on the card",dm_rc))return 0;
 if(!dm_ok("opening it",fsFsOpenFile(sd,p,FsOpenMode_Write|FsOpenMode_Append,&dm_out_f)))return 0;
 dm_out_open=1;return 1;}
static int dm_write(uint64_t at,const void *b,size_t n){return dm_ok("write",fsFileWrite(&dm_out_f,(s64)at,b,n,FsWriteOption_None));}
static int dm_close(void){
 if(!dm_out_open)return 1;
 int ok=dm_ok("its size",fsFileSetSize(&dm_out_f,(s64)dm_end));ok=dm_ok("flush",fsFileFlush(&dm_out_f))&&ok;fsFileClose(&dm_out_f);dm_out_open=0;return ok;}
/* Whether there is a cartridge, and which: from the console's list of its games. Never from fsp-srv's device operator: the Switch 2
 * doesn't have the Switch 1's commands for the slot, and hangs up on whoever asks, which here is the session the SD card is on. */
static int dm_inserted(void){
 static NcmApplicationContentMetaKey k;NcmContentMetaDatabase db;s32 total=0,n=0;int in=0;
 if(R_FAILED(ncmInitialize()))return -1;
 if(R_SUCCEEDED(ncmOpenContentMetaDatabase(&db,NcmStorageId_GameCard))){
  if(R_SUCCEEDED(ncmContentMetaDatabaseListApplication(&db,&total,&n,&k,1,NcmContentMetaType_Application))&&n>0)in=1|(int)((k.application_id>>8)&0x3ffffffe);
  ncmContentMetaDatabaseClose(&db);}
 ncmExit();return in;}
