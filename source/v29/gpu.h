#ifdef NX2_GPU
#include <EGL/egl.h>
#include <GLES2/gl2.h>
static EGLDisplay gd=EGL_NO_DISPLAY;static EGLSurface gs=EGL_NO_SURFACE;static EGLContext gc=EGL_NO_CONTEXT;static int gi,gm,gready;
static GLuint gp,gt,gv;static GLint ga,gu,gfade;
#define GF(X) \
 X(PFNGLGETSTRINGPROC,glGetString) X(PFNGLGETERRORPROC,glGetError) \
 X(PFNGLCREATESHADERPROC,glCreateShader) X(PFNGLSHADERSOURCEPROC,glShaderSource) X(PFNGLCOMPILESHADERPROC,glCompileShader) X(PFNGLGETSHADERIVPROC,glGetShaderiv) X(PFNGLDELETESHADERPROC,glDeleteShader) \
 X(PFNGLCREATEPROGRAMPROC,glCreateProgram) X(PFNGLATTACHSHADERPROC,glAttachShader) X(PFNGLLINKPROGRAMPROC,glLinkProgram) X(PFNGLGETPROGRAMIVPROC,glGetProgramiv) X(PFNGLDELETEPROGRAMPROC,glDeleteProgram) X(PFNGLUSEPROGRAMPROC,glUseProgram) \
 X(PFNGLGETATTRIBLOCATIONPROC,glGetAttribLocation) X(PFNGLGETUNIFORMLOCATIONPROC,glGetUniformLocation) X(PFNGLUNIFORM1IPROC,glUniform1i) X(PFNGLUNIFORM1FPROC,glUniform1f) \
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
static void gpu_close(void){if(gready){if(gt)g_glDeleteTextures(1,&gt);if(gv)g_glDeleteBuffers(1,&gv);if(gp)g_glDeleteProgram(gp);}if(gm)eglMakeCurrent(gd,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);if(gc!=EGL_NO_CONTEXT)eglDestroyContext(gd,gc);if(gs!=EGL_NO_SURFACE)eglDestroySurface(gd,gs);if(gi)eglTerminate(gd);gready=gm=gi=0;gd=EGL_NO_DISPLAY;gc=EGL_NO_CONTEXT;gs=EGL_NO_SURFACE;gp=gt=gv=0;}
static int gpu_init(NWindow *win){GLuint v=0,f=0;EGLint count=0;EGLConfig cfg;const EGLint attr[]={EGL_SURFACE_TYPE,EGL_WINDOW_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_NONE};const EGLint ctx[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};
 gd=eglGetDisplay(EGL_DEFAULT_DISPLAY);if(gd==EGL_NO_DISPLAY||!eglInitialize(gd,NULL,NULL))goto fail;gi=1;if(!eglBindAPI(EGL_OPENGL_ES_API)||!eglChooseConfig(gd,attr,&cfg,1,&count)||!count)goto fail;
 gs=eglCreateWindowSurface(gd,cfg,(EGLNativeWindowType)win,NULL);if(gs==EGL_NO_SURFACE)goto fail;gc=eglCreateContext(gd,cfg,EGL_NO_CONTEXT,ctx);if(gc==EGL_NO_CONTEXT||!eglMakeCurrent(gd,gs,gs,gc))goto fail;gm=1;if(!gpu_functions())goto fail;gready=1;
 v=gpu_shader(GL_VERTEX_SHADER,"attribute vec2 p; attribute vec2 u; varying vec2 t; void main(){gl_Position=vec4(p,0.,1.);t=u;}");f=gpu_shader(GL_FRAGMENT_SHADER,"precision mediump float; varying vec2 t; uniform sampler2D img; uniform float fade; void main(){vec4 c=texture2D(img,t);gl_FragColor=vec4(c.rgb*fade,1.);}");if(!v||!f)goto fail;
 gp=g_glCreateProgram();if(!gp)goto fail;g_glAttachShader(gp,v);g_glAttachShader(gp,f);g_glLinkProgram(gp);GLint linked=0;g_glGetProgramiv(gp,GL_LINK_STATUS,&linked);g_glDeleteShader(v);g_glDeleteShader(f);v=f=0;if(!linked)goto fail;
 ga=g_glGetAttribLocation(gp,"p");gu=g_glGetAttribLocation(gp,"u");gfade=g_glGetUniformLocation(gp,"fade");GLint image=g_glGetUniformLocation(gp,"img");if(ga<0||gu<0||gfade<0||image<0)goto fail;
 const float quad[]={-1,-1,0,1,1,-1,1,1,-1,1,0,0,1,1,1,0};g_glUseProgram(gp);g_glGenBuffers(1,&gv);g_glBindBuffer(GL_ARRAY_BUFFER,gv);g_glBufferData(GL_ARRAY_BUFFER,sizeof(quad),quad,GL_STATIC_DRAW);g_glVertexAttribPointer(ga,2,GL_FLOAT,GL_FALSE,16,(void*)0);g_glVertexAttribPointer(gu,2,GL_FLOAT,GL_FALSE,16,(void*)8);g_glEnableVertexAttribArray(ga);g_glEnableVertexAttribArray(gu);
 g_glGenTextures(1,&gt);g_glActiveTexture(GL_TEXTURE0);g_glBindTexture(GL_TEXTURE_2D,gt);g_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);g_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);g_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);g_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);g_glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,W,H,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);g_glUniform1i(image,0);if(g_glGetError()!=GL_NO_ERROR)goto fail;eglSwapInterval(gd,1);const GLubyte *renderer=g_glGetString(GL_RENDERER);report("GPU presentation: %s\n",renderer?(const char*)renderer:"unknown");EGLint sw=0,sh=0;eglQuerySurface(gd,gs,EGL_WIDTH,&sw);eglQuerySurface(gd,gs,EGL_HEIGHT,&sh);report("UI render: %dx%d; EGL surface: %dx%d\n",W,H,sw,sh);return 1;
 fail:if(gready){if(v)g_glDeleteShader(v);if(f)g_glDeleteShader(f);}report("EGL initialization failed: %04X\n",(unsigned)eglGetError());gpu_close();return 0;}
static int gpu_present(int upload,float fade){EGLint w=0,h=0;if(!eglQuerySurface(gd,gs,EGL_WIDTH,&w)||!eglQuerySurface(gd,gs,EGL_HEIGHT,&h)||w<=0||h<=0)return 0;g_glViewport(0,0,w,h);if(upload)g_glTexSubImage2D(GL_TEXTURE_2D,0,0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,screen);g_glUniform1f(gfade,fade);g_glDrawArrays(GL_TRIANGLE_STRIP,0,4);return g_glGetError()==GL_NO_ERROR&&eglSwapBuffers(gd,gs);}
#endif
