/* The language, asked once: over the first screen, the first time NUPlay opens (and once after an update from a version that didn't
 * ask). The texts are in the language that is marked, and so is the screen behind. Its answer is kept with the settings. */
enum {LG_X=360,LG_W=560,LG_ROW=60};
static const char *const lg_text[][3]={  /* the question, where to change it later, and the thanks */
 {"Elige tu idioma","Puedes cambiarlo más tarde en Ajustes.","Gracias a @KazumacX por la traducción al japonés."},
 {"Choose your language","You can change it later in Settings.","Thanks to @KazumacX for the Japanese translation."},
 {"言語の選択","あとから「設定」で変更できます。","日本語翻訳: @KazumacX"},
 {"Choisis ta langue","Tu pourras la changer dans Réglages.","Merci à @KazumacX pour la traduction japonaise."}};
static int lg_thanks(void){return lang_count()>LANG_JA;}
static int lg_h(void){return 164+lang_count()*LG_ROW+(lg_thanks()?30:0);}
static int lg_y(void){return (LOG_H-40-lg_h())/2;}
static int lg_row(int i){return lg_y()+88+i*LG_ROW;}
static void lg_draw(void){
 const char *const *s=lg_text[ui_lang];int n=lang_count(),y;
 ring_on=0;rect(0,0,LOG_W,LOG_H,C(3,6,14),190);pop_panel(LG_X,lg_y(),LG_W,lg_h());
 text_mid(LG_X+30,lg_y()+48,LG_W-60,s[0],F_HEAD,WHITE);
 for(int i=0;i<n;i++){int on=i==ui_lang;y=lg_row(i);
  if(on)box(BOX_FILL,LG_X+40,y+4,LG_W-80,LG_ROW-8,14,0,ACCENT,255);
  text_mid(LG_X+60,y+LG_ROW/2,LG_W-120,lang_name[i],on?F_BOLD:F_BODY,on?C(7,19,28):WHITE);}
 y=lg_row(n)+34;text_mid(LG_X+30,y,LG_W-60,s[1],F_TEXT,WHITE);
 if(lg_thanks())text_mid(LG_X+30,y+30,LG_W-60,s[2],F_SMALL,MUTED);}
static void prefs_save(void);
static void lg_keys(uint64_t k,int dy){
 int n=lang_count();
 if(dy){ui_lang=(ui_lang+dy+n)%n;dirty=1;}
 if(k&HidNpadButton_A){lang_asked=1;lg_open=0;prefs_save();dirty=1;}}
static __attribute__((unused)) uint64_t lg_touch(int x,int y){
 uint64_t b=bar_hit(x,y);if(b)return b;
 if(x>=LG_X+40&&x<LG_X+LG_W-40&&y>=lg_row(0)&&y<lg_row(lang_count())){ui_lang=(y-lg_row(0))/LG_ROW;dirty=1;return HidNpadButton_A;}
 return 0;}
