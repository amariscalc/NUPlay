/* Read-only summaries; offsets are never used as callable addresses. */
static const uint8_t *seg_read(const uint8_t *parts[3],const uint64_t sizes[3],const uint64_t bases[3],uint64_t at,uint64_t len){
 for(unsigned i=0;i<3;i++)if(parts[i]&&at>=bases[i]&&within(at-bases[i],len,sizes[i]))return parts[i]+(size_t)(at-bases[i]);
 return NULL;
}
static void symbol_summary(const uint8_t *h,const uint8_t *parts[3],const uint64_t sizes[3]){
 uint64_t base[3]={le32(h+20),le32(h+36),le32(h+52)};
 uint64_t str=le32(h+144),strsize=le32(h+148),sym=le32(h+152),symsize=le32(h+156);
 const uint8_t *strings=NULL,*symbols=NULL;unsigned needed=0;int dynamic_ok=0;
 if(parts[0]&&sizes[0]>=8){uint64_t mod=base[0]+le32(parts[0]+4);const uint8_t *m=seg_read(parts,sizes,base,mod,28);
  if(m&&!memcmp(m,"MOD0",4)){int64_t dyn=(int64_t)mod+(int32_t)le32(m+4);uint64_t dtstr=0,dtsym=0,dtsz=0,dthash=0,dtsyment=0;
   if(dyn>=0)for(unsigned i=0;i<65536;i++){const uint8_t *e=seg_read(parts,sizes,base,(uint64_t)dyn+16u*i,16);if(!e)break;uint64_t tag=le64(e),v=le64(e+8);if(!tag){dynamic_ok=1;break;}switch(tag){case 1:needed++;break;case 4:dthash=v;break;case 5:dtstr=v;break;case 6:dtsym=v;break;case 10:dtsz=v;break;case 11:dtsyment=v;break;default:break;}}
   if(dynamic_ok&&!symsize&&dtsyment==24&&dtsz&&dthash){const uint8_t *hh=seg_read(parts,sizes,base,dthash,8);if(hh){uint64_t bytes=(uint64_t)le32(hh+4)*24;symbols=seg_read(parts,sizes,base,dtsym,bytes);strings=seg_read(parts,sizes,base,dtstr,dtsz);if(symbols&&strings){symsize=bytes;strsize=dtsz;}}}
  }
 }
 if(dynamic_ok)report("  Dependencies: DT_NEEDED entries=%u (declarations only; no runtime resolution)\n",needed);else report("  Dependencies: dynamic table unavailable or invalid\n");
 if(!symbols&&!strings&&parts[1]&&strsize&&symsize&&within(str,strsize,sizes[1])&&within(sym,symsize,sizes[1])){strings=parts[1]+str;symbols=parts[1]+sym;}
 if(!strings||!symbols||symsize%24||symsize/24>1000000){report("  Symbols: unavailable or invalid ranges\n");return;}
 unsigned imports=0,exports=0,local=0,invalid=0,weak=0;for(size_t i=0;i<symsize/24;i++){const uint8_t *s=symbols+24*i;uint32_t name=le32(s);unsigned binding=s[4]>>4,defined=s[6]||s[7],vis=s[5]&3;
  if(name>=strsize||!memchr(strings+name,0,(size_t)strsize-name)){invalid++;continue;}if(!name||!binding){local++;continue;}if(binding==2)weak++;if(!defined)imports++;else if((binding==1||binding==2)&&(vis==0||vis==3))exports++;else local++;
 }
 report("  Symbols: entries=%" PRIu64 " imports=%u exports=%u local/other=%u weak=%u invalid=%u\n",symsize/24,imports,exports,local,weak,invalid);
}
