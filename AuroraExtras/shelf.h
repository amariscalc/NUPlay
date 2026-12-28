/* a game's picture in a grid: its own cover from covers/ (<its file's name>.jpg, .png), else the icon it carries */
static void auBox(const Artwork *a,const char *file,int slot,int x,int y,int size,int ic){
 static EmuCover cache[8];static char paths[8][768];
 char path[768];const char *base=strrchr(file,'/');base=base?base+1:file;
 int n=snprintf(path,sizeof path,"%s/covers/%s",ARCHIVES,base);
 if(n<0||n>=(int)sizeof path-6){tile_art(a,x,y,size,ic);return;}
 char *dot=strrchr(path,'.');if(dot)*dot=0;
 EmuCover *cv=&cache[slot%8];
 if(strcmp(paths[slot%8],path)){
  free(cv->px);*cv=(EmuCover){0};strcpy(paths[slot%8],path);
  char full[800];const char *ext[]={".jpg",".png",".jpeg"};
  for(int e=0;e<3&&!cv->px;e++){snprintf(full,sizeof full,"%s%s",path,ext[e]);cover_read(cv,full);}
 }
 if(cv->px)tile(cv->px,cv->w,cv->h,x,y,size,14);
 else tile_art(a,x,y,size,ic);
}
