/* NX2 NUP Explorer v0.29 - relink plan (read-only, bounded).
 *
 * C port of the *analysis* parts of tools/relink.py from NX2 Relink by Olmectron (MIT,
 * commit 314bb4eab2bae6310ec490b4e14ea08b2661f39d): the instruction scan (adrp / adr / svc /
 * ldr-literal reaching the data segment), has_own_tls(), loads_modules() and choose_whole().
 * Copyright (c) 2026 Olmectron. See THIRD_PARTY_NOTICES.md.
 *
 * Nothing here maps, patches or executes module bytes. It tells the user, before a port is
 * built, which modules NX2 Relink would keep whole and which it would relink, and why.
 * Behaviour is cross-checked against the upstream relink.py by test_modules.py (differential test).
 */
#define RP_MODS 12
#define RP_PAGE 0x1000u
#define RP_NOT_ASKED 0x36u
typedef struct {
 char name[24];
 int valid;                   /* analysis completed */
 uint64_t text_len,data_off,end,mod0;
 unsigned adrp,adr,svc,svc_all,literal;
 uint8_t svc_seen[32];        /* bitmap of svc numbers < 256 */
 unsigned svc_big;            /* svc numbers >= 256 (counted only) */
 int own_tls,loads_modules;
} RpModule;
typedef struct {unsigned count;RpModule m[RP_MODS];} RpSet;
static RpSet rp_set;
static char rp_short[200],rp_summary[760];   /* last plan, for the Run NUP screen */

static int rp_name_ok(const char *n,size_t len){
 if(len==4&&!memcmp(n,"main",4))return 1;
 if(len==3&&!memcmp(n,"sdk",3))return 1;
 return len==7&&!memcmp(n,"subsdk",6)&&n[6]>='0'&&n[6]<='9';
}
static int32_t rp_sx(uint32_t v,unsigned bits){return (int32_t)((v^(1u<<(bits-1)))-(1u<<(bits-1)));}
/* Read from the module image (text|rodata|data, bss excluded) exactly as Nso.image() lays it out. */
static const uint8_t *rp_at(const uint8_t *parts[3],const uint64_t sizes[3],const uint64_t bases[3],uint64_t at,uint64_t len){
 return seg_read(parts,sizes,bases,at,len);
}
/* Dynamic tags: first occurrence wins (Nso.dyn_entries uses setdefault). Returns 1 if the table was walked. */
typedef struct {int has[32];uint64_t v[32];} RpDyn;
static void rp_dyn(const uint8_t *parts[3],const uint64_t sizes[3],const uint64_t bases[3],uint64_t dyn,RpDyn *d){
 memset(d,0,sizeof(*d));
 for(unsigned i=0;i<65536;i++){const uint8_t *e=rp_at(parts,sizes,bases,dyn+16u*i,16);if(!e)break;
  int64_t tag=(int64_t)le64(e);uint64_t val=le64(e+8);if(tag==0)break;
  if(tag>0&&tag<32&&!d->has[tag]){d->has[tag]=1;d->v[tag]=val;}}
}
static int rp_has_own_tls(const uint8_t *parts[3],const uint64_t sizes[3],const uint64_t bases[3],const RpDyn *d){
 static const unsigned table[2]={7,23},size_tag[2]={8,2};
 for(unsigned t=0;t<2;t++){
  if(!d->has[table[t]]||!d->has[size_tag[t]])continue;
  uint64_t n=d->v[size_tag[t]]/24,base=d->v[table[t]];if(n>1000000)n=1000000;
  for(uint64_t k=0;k<n;k++){const uint8_t *r=rp_at(parts,sizes,bases,base+k*24,16);if(!r)break;
   uint32_t type=le32(r+8);if(type>=1028&&type<=1031)return 1;}
 }
 return 0;
}
static int rp_loads_modules(const uint8_t *h,const uint8_t *parts[3],const uint64_t sizes[3],const uint64_t bases[3],const RpDyn *d){
 uint64_t ro_off=bases[1],symtab=ro_off+le32(h+152),nsyms=le32(h+156)/24,strtab=ro_off+le32(h+144),strsz=le32(h+148);
 if(!nsyms){
  symtab=d->has[6]?d->v[6]:0;strtab=d->has[5]?d->v[5]:0;strsz=d->has[10]?d->v[10]:0;
  if(d->has[4]){const uint8_t *hh=rp_at(parts,sizes,bases,d->v[4]+4,4);nsyms=hh?le32(hh):0;}
  else if(strtab>symtab)nsyms=(strtab-symtab)/24;
 }
 if(nsyms>1000000)nsyms=1000000;
 static const char want[]="_ZN2nn2ro10LoadModule";
 for(uint64_t k=0;k<nsyms;k++){
  const uint8_t *s=rp_at(parts,sizes,bases,symtab+k*24,24);if(!s)break;
  uint32_t name=le32(s);uint64_t value=le64(s+8);if(value)continue;     /* "not s[1]": undefined imports only */
  const uint8_t *str=rp_at(parts,sizes,bases,strtab+name,sizeof(want)-1);
  if(name<strsz&&str&&!memcmp(str,want,sizeof(want)-1))return 1;
 }
 return 0;
}
/* Scan one module. h: the NSO header; parts: decoded text/rodata/data (NULL if unavailable). */
static void rp_analyze(const char *name,size_t name_len,const uint8_t *h,const uint8_t *parts[3],const uint64_t sizes[3]){
 if(!rp_name_ok(name,name_len)||rp_set.count>=RP_MODS)return;
 RpModule *m=&rp_set.m[rp_set.count];memset(m,0,sizeof(*m));
 memcpy(m->name,name,name_len);
 if(!parts[0]||!parts[1]||!parts[2]){report("  Relink plan: unavailable (segment not verified)\n");rp_set.count++;return;}
 uint64_t bases[3]={le32(h+20),le32(h+36),le32(h+52)};
 if(bases[0]!=0){report("  Relink plan: text does not start the module (upstream refuses this)\n");rp_set.count++;return;}
 m->text_len=sizes[0];m->data_off=bases[2];
 const uint8_t *mo=rp_at(parts,sizes,bases,4,4);
 if(!mo){report("  Relink plan: no MOD0 pointer\n");rp_set.count++;return;}
 uint64_t mod0=le32(mo);const uint8_t *md=rp_at(parts,sizes,bases,mod0,28);
 if(!md||memcmp(md,"MOD0",4)){report("  Relink plan: no MOD0 at %#" PRIx64 " (upstream refuses this)\n",mod0);rp_set.count++;return;}
 int32_t dyn=(int32_t)le32(md+4),bss1=(int32_t)le32(md+12);
 uint64_t dynamic=mod0+(int64_t)dyn,bss_end=mod0+(int64_t)bss1;
 uint64_t end=bases[2]+sizes[2]+le32(h+60);if(bss_end>end)end=bss_end;
 end=(end+RP_PAGE-1)&~(uint64_t)(RP_PAGE-1);m->end=end;m->mod0=mod0;
 const uint8_t *text=parts[0];uint64_t words=sizes[0]/4;
 for(uint64_t i=0;i<words;i++){
  uint32_t w=le32(text+i*4);uint64_t a=i*4;
  if((w&0x9F000000u)==0x90000000u){
   int64_t t=(int64_t)(a&~(uint64_t)(RP_PAGE-1))+((int64_t)rp_sx((((w>>5)&0x7FFFFu)<<2)|((w>>29)&3u),21)<<12);
   if(t>=(int64_t)m->data_off&&t<(int64_t)end)m->adrp++;
  }else if((w&0x9F000000u)==0x10000000u){
   int64_t t=(int64_t)a+rp_sx((((w>>5)&0x7FFFFu)<<2)|((w>>29)&3u),21);
   if(t>=(int64_t)m->data_off&&t<(int64_t)end)m->adr++;
  }else if((w&0xFFE0001Fu)==0xD4000001u){
   unsigned n=(w>>5)&0xFFFFu;m->svc_all++;
   if(n!=RP_NOT_ASKED){m->svc++;}
   if(n<256)m->svc_seen[n>>3]|=(uint8_t)(1u<<(n&7));else m->svc_big++;
  }else if((w&0x3B000000u)==0x18000000u){
   int64_t t=(int64_t)a+((int64_t)rp_sx((w>>5)&0x7FFFFu,19)<<2);
   if(t>=(int64_t)m->data_off&&t<(int64_t)end)m->literal++;
  }
 }
 RpDyn d;rp_dyn(parts,sizes,bases,dynamic,&d);
 m->own_tls=rp_has_own_tls(parts,sizes,bases,&d);
 m->loads_modules=rp_loads_modules(h,parts,sizes,bases,&d);
 m->valid=1;rp_set.count++;
 report("  Relink scan [%s]: adrp=%u adr=%u svc=%u svc_all=%u literal=%u tls=%d loadmodule=%d code+ro=%#" PRIx64 " data+bss=%#" PRIx64 "\n",
  m->name,m->adrp,m->adr,m->svc,m->svc_all,m->literal,m->own_tls,m->loads_modules,m->data_off,end-m->data_off);
 if(m->literal)report("  WARNING [%s]: %u literal load(s) reach into the data; upstream relink does not handle them in relinked mode\n",m->name,m->literal);
}
/* choose_whole(): all kept whole if none loads modules and there are <= 7; else main/sdk + own-TLS modules. */
static int rp_choose(char *why,size_t cap,int keep[RP_MODS]){
 unsigned n=rp_set.count;int any_load=0,all_valid=n>0;
 for(unsigned i=0;i<n;i++){any_load|=rp_set.m[i].loads_modules;all_valid&=rp_set.m[i].valid;}
 if(!all_valid){snprintf(why,cap,"plan unavailable: at least one module could not be analyzed");return 0;}
 if(!any_load&&n<=7){for(unsigned i=0;i<n;i++)keep[i]=1;snprintf(why,cap,"the game loads no modules as it runs: all kept whole, as on its console");return 1;}
 unsigned kept=0;char list[200]="";
 for(unsigned i=0;i<n;i++){const RpModule *m=&rp_set.m[i];keep[i]=!strcmp(m->name,"main")||!strcmp(m->name,"sdk")||m->own_tls;
  if(keep[i]){kept++;size_t l=strlen(list);snprintf(list+l,sizeof(list)-l,"%s%s",l?", ":"",m->name);}}
 snprintf(why,cap,"the game loads modules as it runs (or has more than 7): %s kept whole, the rest relinked; %d image slot(s) left for the game",list,7-(int)kept);
 return 1;
}
static void rp_report(void){
 if(!rp_set.count)return;
 int keep[RP_MODS]={0};char why[320];
 int ok=rp_choose(why,sizeof(why),keep);
 char whole[160]="",relinked[160]="";
 if(ok)for(unsigned i=0;i<rp_set.count;i++){char *dst=keep[i]?whole:relinked;size_t cap=160,l=strlen(dst);snprintf(dst+l,cap-l,"%s%s",l?",":"",rp_set.m[i].name);}
 snprintf(rp_short,sizeof(rp_short),"%s whole=[%s] linked=[%s]",ok?"":"UNAVAILABLE",whole,relinked);snprintf(rp_summary,sizeof(rp_summary),"%s | %s",rp_short,why);
 report("Relink plan: whole=[%s] relinked=[%s] | %s\n",whole,relinked,why);
 if(ok&&rp_set.count>8)report("Relink plan: WARNING %u modules exceed the loader service's eight images\n",rp_set.count);
}
