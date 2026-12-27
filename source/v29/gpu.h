#ifdef NX2_GPU
#include <EGL/egl.h>
#include <GLES2/gl2.h>
static EGLDisplay gd=EGL_NO_DISPLAY;static EGLSurface gs=EGL_NO_SURFACE;static EGLContext gc=EGL_NO_CONTEXT;static int gi,gm,gready;
static GLuint gp,gt,gv,gsky;static GLint ga,gu,genter,gshow,gveil,gring,glight;
static double presented; /* when the last picture was shown */
/* The picture: the northern lights (a small texture, worked out for each picture), darkened by `veil` so that the letters read well,
 * and over them the screen, premultiplied. `enter` brings in the content of a new section; the sidebar stays. `ring` is the frame
 * around the chosen cover: its centre and half its size, in 1280 x 720. The console's GPU may work with half precision, which ends
 * at 65504 and gives black after it: no number here gets near that. */
static const char gpu_corners[]=
"precision highp float; attribute vec2 p,u; varying vec2 t,r; uniform vec4 ring;\n"
"void main(){gl_Position=vec4(p,0.,1.); t=u; r=u*vec2(1280.,720.)-ring.xy;}\n";
static const char gpu_picture[]=
"precision highp float; varying vec2 t,r; uniform sampler2D img,sky; uniform float enter,show,veil,light; uniform vec4 ring;\n"
"void main(){\n"
" vec3 s=mix(texture2D(sky,t).rgb,vec3(.0235,.0431,.0863),veil*(.12+.38*max(0.,1.-t.x/.3)));\n"
" vec2 g=mod(floor(gl_FragCoord.xy),64.);\n"  /* (a grain hides the steps of a dark gradient) */
" s=(s+(fract(52.98*fract(dot(g,vec2(.06711,.00584))))-.5)/255.)*show;\n"
" vec2 q=t; float a=1.;\n"
" if(enter<1.&&t.x>.2188){q.x-=(1.-enter)*.0203; a=q.x>.2188?enter:0.;}\n"
" vec4 c=texture2D(img,q)*a; float l=0.;\n"
" if(light>0.){\n"
"  vec2 p=min(abs(r)-ring.zw+21.,120.); float d=length(max(p,0.))+min(max(p.x,p.y),0.)-21.;\n"
"  l=clamp((2.-abs(d+2.))*1.5+.5,0.,1.)*light*a;\n"
"  if(d>0.)s+=vec3(.41,.89,1.)*.62*exp(-d*d/150.)*light*a;\n"
" }\n"
" gl_FragColor=vec4(mix(c.rgb+s*(1.-c.a),vec3(1.),l),1.);\n"
"}\n";
#define GF(X) \
 X(PFNGLGETSTRINGPROC,glGetString) X(PFNGLGETERRORPROC,glGetError) \
 X(PFNGLCREATESHADERPROC,glCreateShader) X(PFNGLSHADERSOURCEPROC,glShaderSource) X(PFNGLCOMPILESHADERPROC,glCompileShader) X(PFNGLGETSHADERIVPROC,glGetShaderiv) X(PFNGLDELETESHADERPROC,glDeleteShader) \
 X(PFNGLCREATEPROGRAMPROC,glCreateProgram) X(PFNGLATTACHSHADERPROC,glAttachShader) X(PFNGLLINKPROGRAMPROC,glLinkProgram) X(PFNGLGETPROGRAMIVPROC,glGetProgramiv) X(PFNGLDELETEPROGRAMPROC,glDeleteProgram) X(PFNGLUSEPROGRAMPROC,glUseProgram) \
 X(PFNGLGETATTRIBLOCATIONPROC,glGetAttribLocation) X(PFNGLGETUNIFORMLOCATIONPROC,glGetUniformLocation) X(PFNGLUNIFORM1IPROC,glUniform1i) X(PFNGLUNIFORM1FPROC,glUniform1f) X(PFNGLUNIFORM4FPROC,glUniform4f) \
 X(PFNGLGENBUFFERSPROC,glGenBuffers) X(PFNGLBINDBUFFERPROC,glBindBuffer) X(PFNGLBUFFERDATAPROC,glBufferData) X(PFNGLDELETEBUFFERSPROC,glDeleteBuffers) X(PFNGLVERTEXATTRIBPOINTERPROC,glVertexAttribPointer) X(PFNGLENABLEVERTEXATTRIBARRAYPROC,glEnableVertexAttribArray) \
 X(PFNGLGENTEXTURESPROC,glGenTextures) X(PFNGLBINDTEXTUREPROC,glBindTexture) X(PFNGLTEXIMAGE2DPROC,glTexImage2D) X(PFNGLTEXSUBIMAGE2DPROC,glTexSubImage2D) X(PFNGLTEXPARAMETERIPROC,glTexParameteri) X(PFNGLDELETETEXTURESPROC,glDeleteTextures) X(PFNGLACTIVETEXTUREPROC,glActiveTexture) \
 X(PFNGLVIEWPORTPROC,glViewport) X(PFNGLDRAWARRAYSPROC,glDrawArrays)
#define GDECL(t,n) static t g_##n;
GF(GDECL)
#undef GDECL
static int gpu_functions(void){
#define GLOAD(t,n) g_##n=(t)eglGetProcAddress(#n);if(!g_##n)return 0;
 GF(GLOAD)
#undef GLOAD
 return 1;
}
static GLuint gpu_shader(GLenum type,const char *source){GLuint s=g_glCreateShader(type);if(!s)return 0;g_glShaderSource(s,1,&source,NULL);g_glCompileShader(s);GLint ok=0;g_glGetShaderiv(s,GL_COMPILE_STATUS,&ok);if(!ok){g_glDeleteShader(s);return 0;}return s;}
static void gpu_close(void){if(gready){if(gt)g_glDeleteTextures(1,&gt);if(gsky)g_glDeleteTextures(1,&gsky);if(gv)g_glDeleteBuffers(1,&gv);if(gp)g_glDeleteProgram(gp);}if(gm)eglMakeCurrent(gd,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);if(gc!=EGL_NO_CONTEXT)eglDestroyContext(gd,gc);if(gs!=EGL_NO_SURFACE)eglDestroySurface(gd,gs);if(gi)eglTerminate(gd);gready=gm=gi=0;gd=EGL_NO_DISPLAY;gc=EGL_NO_CONTEXT;gs=EGL_NO_SURFACE;gp=gt=gv=gsky=0;}
static int gpu_init(NWindow *win){GLuint v=0,f=0;EGLint count=0;EGLConfig cfg;const EGLint attr[]={EGL_SURFACE_TYPE,EGL_WINDOW_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_NONE};const EGLint ctx[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};
 gd=eglGetDisplay(EGL_DEFAULT_DISPLAY);if(gd==EGL_NO_DISPLAY||!eglInitialize(gd,NULL,NULL))goto fail;gi=1;if(!eglBindAPI(EGL_OPENGL_ES_API)||!eglChooseConfig(gd,attr,&cfg,1,&count)||!count)goto fail;
 gs=eglCreateWindowSurface(gd,cfg,(EGLNativeWindowType)win,NULL);if(gs==EGL_NO_SURFACE)goto fail;gc=eglCreateContext(gd,cfg,EGL_NO_CONTEXT,ctx);if(gc==EGL_NO_CONTEXT||!eglMakeCurrent(gd,gs,gs,gc))goto fail;gm=1;if(!gpu_functions())goto fail;gready=1;
 v=gpu_shader(GL_VERTEX_SHADER,gpu_corners);f=gpu_shader(GL_FRAGMENT_SHADER,gpu_picture);if(!v||!f)goto fail;
 gp=g_glCreateProgram();if(!gp)goto fail;g_glAttachShader(gp,v);g_glAttachShader(gp,f);g_glLinkProgram(gp);GLint linked=0;g_glGetProgramiv(gp,GL_LINK_STATUS,&linked);g_glDeleteShader(v);g_glDeleteShader(f);v=f=0;if(!linked)goto fail;
 ga=g_glGetAttribLocation(gp,"p");gu=g_glGetAttribLocation(gp,"u");genter=g_glGetUniformLocation(gp,"enter");gshow=g_glGetUniformLocation(gp,"show");gveil=g_glGetUniformLocation(gp,"veil");glight=g_glGetUniformLocation(gp,"light");gring=g_glGetUniformLocation(gp,"ring");GLint skyimg=g_glGetUniformLocation(gp,"sky");GLint image=g_glGetUniformLocation(gp,"img");if(ga<0||gu<0||genter<0||gshow<0||gveil<0||glight<0||gring<0||skyimg<0||image<0)goto fail;
 const float quad[]={-1,-1,0,1,1,-1,1,1,-1,1,0,0,1,1,1,0};g_glUseProgram(gp);g_glGenBuffers(1,&gv);g_glBindBuffer(GL_ARRAY_BUFFER,gv);g_glBufferData(GL_ARRAY_BUFFER,sizeof(quad),quad,GL_STATIC_DRAW);g_glVertexAttribPointer(ga,2,GL_FLOAT,GL_FALSE,16,(void*)0);g_glVertexAttribPointer(gu,2,GL_FLOAT,GL_FALSE,16,(void*)8);g_glEnableVertexAttribArray(ga);g_glEnableVertexAttribArray(gu);
 g_glGenTextures(1,&gsky);g_glGenTextures(1,&gt);
 for(int i=1;i>=0;i--){g_glActiveTexture(i?GL_TEXTURE1:GL_TEXTURE0);g_glBindTexture(GL_TEXTURE_2D,i?gsky:gt);g_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);g_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);g_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);g_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);g_glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,i?SKY_W:W,i?SKY_H:H,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);}
 g_glUniform1i(image,0);g_glUniform1i(skyimg,1);if(g_glGetError()!=GL_NO_ERROR)goto fail;eglSwapInterval(gd,1);const GLubyte *renderer=g_glGetString(GL_RENDERER);report("GPU presentation: %s\n",renderer?(const char*)renderer:"unknown");EGLint sw=0,sh=0;eglQuerySurface(gd,gs,EGL_WIDTH,&sw);eglQuerySurface(gd,gs,EGL_HEIGHT,&sh);report("UI render: %dx%d; EGL surface: %dx%d\n",W,H,sw,sh);return 1;
 fail:if(gready){if(v)g_glDeleteShader(v);if(f)g_glDeleteShader(f);}report("EGL initialization failed: %04X\n",(unsigned)eglGetError());gpu_close();return 0;}
/* `upload`: the screen has been drawn again; without it only the sky, and what glides, move */
static int gpu_present(int upload){
 EGLint w=0,h=0;if(!eglQuerySurface(gd,gs,EGL_WIDTH,&w)||!eglQuerySurface(gd,gs,EGL_HEIGHT,&h)||w<=0||h<=0)return 0;
 static int waits=-1;int wait=!busy&&!(xfer.on&&xfer.busy);if(wait!=waits){waits=wait;eglSwapInterval(gd,wait);}  /* (a copy or a check is not held back by the screen) */
 g_glViewport(0,0,w,h);
 if(upload)g_glTexSubImage2D(GL_TEXTURE_2D,0,0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,screen);
 if(!sky_hidden){static unsigned char px[SKY_H][SKY_W][4];sky_draw(sky_time(),sky_light);
  for(int y=0;y<SKY_H;y++)for(int x=0;x<SKY_W;x++){for(int c=0;c<3;c++)px[y][x][c]=(unsigned char)(fminf(sky_px[y][x][c],247)+.5f);px[y][x][3]=255;}
  g_glActiveTexture(GL_TEXTURE1);g_glTexSubImage2D(GL_TEXTURE_2D,0,0,0,SKY_W,SKY_H,GL_RGBA,GL_UNSIGNED_BYTE,px);g_glActiveTexture(GL_TEXTURE0);}
 Place r=ring_place();
 g_glUniform1f(genter,motion&&!busy&&!sky_hidden?ease(now()-transition,-.03,.22):1);g_glUniform1f(gshow,sky_hidden?0:1);g_glUniform1f(gveil,sky_veil);
 g_glUniform1f(glight,ring_on&&!sky_hidden?ring_light:0);g_glUniform4f(gring,r.x+r.w/2,r.y+r.h/2,r.w/2,r.h/2);
 g_glDrawArrays(GL_TRIANGLE_STRIP,0,4);presented=now();
 return g_glGetError()==GL_NO_ERROR&&eglSwapBuffers(gd,gs);}
/* shows again what is drawn, when something in it moves */
static int gpu_moves(double every){
 double t=now(),last=fmax(fmax(transition+.25,ring_at+.2),tint_at+.95);
 return using_gpu&&(sky_move||(motion&&t<last))&&t-presented>=every;}
#endif
