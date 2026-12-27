#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include <math.h>
#include <SDL3/SDL.h>
#define SDL_USE_BUILTIN_OPENGL_DEFINITIONS
#include <SDL3/SDL_egl.h>
#include <SDL3/SDL_opengl.h>
#include "ally_gpu.h"
#include "runtime.h"

#define GLF(X) \
    X(PFNGLCREATESHADERPROC, glCreateShader) X(PFNGLSHADERSOURCEPROC, glShaderSource) \
    X(PFNGLCOMPILESHADERPROC, glCompileShader) X(PFNGLGETSHADERIVPROC, glGetShaderiv) \
    X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog) X(PFNGLCREATEPROGRAMPROC, glCreateProgram) \
    X(PFNGLATTACHSHADERPROC, glAttachShader) X(PFNGLLINKPROGRAMPROC, glLinkProgram) \
    X(PFNGLGETPROGRAMIVPROC, glGetProgramiv) X(PFNGLUSEPROGRAMPROC, glUseProgram) \
    X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation) X(PFNGLUNIFORM1IPROC, glUniform1i) \
    X(PFNGLUNIFORM2IPROC, glUniform2i) X(PFNGLUNIFORM3IPROC, glUniform3i) X(PFNGLUNIFORM2FPROC, glUniform2f) \
    X(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays) X(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray) \
    X(PFNGLGENBUFFERSPROC, glGenBuffers) X(PFNGLBINDBUFFERPROC, glBindBuffer) X(PFNGLBUFFERDATAPROC, glBufferData) \
    X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer) X(PFNGLVERTEXATTRIBIPOINTERPROC, glVertexAttribIPointer) \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray) \
    X(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers) X(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer) \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D) X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, glCheckFramebufferStatus) \
    X(PFNGLBLENDFUNCSEPARATEPROC, glBlendFuncSeparate) X(PFNGLACTIVETEXTUREPROC, glActiveTexture)
/* OpenGL 1.x, also taken from EGL so that nothing depends on the window's libGL */
#define GL1(X) \
    X(void, GenTextures, (GLsizei, GLuint *)) X(void, BindTexture, (GLenum, GLuint)) \
    X(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) \
    X(void, TexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *)) \
    X(void, TexParameteri, (GLenum, GLenum, GLint)) X(void, PixelStorei, (GLenum, GLint)) \
    X(void, Enable, (GLenum)) X(void, Disable, (GLenum)) X(void, Viewport, (GLint, GLint, GLsizei, GLsizei)) \
    X(void, Scissor, (GLint, GLint, GLsizei, GLsizei)) X(void, DrawArrays, (GLenum, GLint, GLsizei)) \
    X(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *)) \
    X(GLenum, GetError, (void)) X(const GLubyte *, GetString, (GLenum))
#define D(T, n) static T p_##n;
GLF(D)
#undef D
#define D(R, n, A) static R (APIENTRY *gl_##n) A;
GL1(D)
#undef D

static __typeof__(&eglMakeCurrent) p_make_current;
static bool g_on;

static const char *VS =
"#version 330 core\n"
"layout(location=0) in vec4 pos;\n"            /* x, y, rhw */
"layout(location=1) in vec2 uv;\n"
"layout(location=2) in vec4 color;\n"          /* BGRA bytes */
"layout(location=3) in vec4 spec;\n"
"layout(location=4) in uint mat;\n"
"uniform vec2 size;\n"
"out vec2 t;\n"
"noperspective out vec4 c;\n"
"noperspective out vec4 s;\n"
"noperspective out float rhw;\n"
"flat out int m;\n"
"void main(){\n"
"  float w=1.0/pos.z;\n"
"  gl_Position=vec4((pos.xy/size*2.0-1.0)*w,0.0,w);\n"
"  t=uv; c=color.bgra*255.0; s=spec.bgra*255.0; rhw=pos.z; m=int(mat);\n"
"}\n";

/* Same arithmetic as span_fast / draw_tri, in 0..255 units. */
static const char *FS =
"#version 330 core\n"
"in vec2 t;\n"
"noperspective in vec4 c;\n"
"noperspective in vec4 s;\n"
"noperspective in float rhw;\n"
"flat in int m;\n"
"uniform sampler2D tex;\n"
"uniform sampler2D sand;\n"
"uniform ivec2 ts;\n"                          /* 0 = untextured */
"uniform ivec3 mode;\n"                        /* tex_blend, address, linear */
"uniform ivec3 keys;\n"                        /* colorkey, tex_has_alpha, fast */
"uniform ivec3 atest;\n"                       /* on, func, ref */
"uniform ivec3 fx;\n"                          /* specular, fog, blend */
"uniform ivec3 fogc;\n"
"out vec4 o;\n"
"int wrap(int i,int n){\n"
"  if(mode.y==3) return clamp(i,0,n-1);\n"
"  if(mode.y==2){int p=i%(2*n); if(p<0)p+=2*n; return p<n?p:2*n-1-p;}\n"
"  int r=i%n; return r<0?r+n:r;\n"
"}\n"
"ivec4 px(int x,int y){return ivec4(texelFetch(tex,ivec2(wrap(x,ts.x),wrap(y,ts.y)),0)*255.0+0.5);}\n"
"int grain(ivec2 p){return int(texelFetch(sand,p&255,0).r*255.0+0.5)-16;}\n"
"void main(){\n"
"  vec4 q=c; bool fast=keys.z!=0; int tag=3;\n"
"  vec2 f=t*vec2(ts)*256.0;\n"
"  float slope=max(abs(dFdx(f.x)),abs(dFdx(f.y)));\n"
"  if(fast) q=floor(clamp(q,0.0,255.0));\n"
"  if(ts.x!=0){\n"
"    vec4 k;\n"
"    if(mode.z!=0){\n"
"      ivec2 i=ivec2(floor(f))-128, b=i>>8, a=i&255;\n"
"      ivec4 A=px(b.x,b.y),B=px(b.x+1,b.y),C=px(b.x,b.y+1),D=px(b.x+1,b.y+1);\n"
"      if((A.a&B.a&C.a&D.a)==255){\n"
"        ivec4 u=(A*(256-a.x)+B*a.x)>>8, v=(C*(256-a.x)+D*a.x)>>8;\n"
"        k=vec4((u*(256-a.y)+v*a.y)>>8); k.a=255.0;\n"
"      }else{\n"
"        vec2 r=fract(f/256.0-0.5);\n"
"        vec4 w=vec4((1.0-r.x)*(1.0-r.y),r.x*(1.0-r.y),(1.0-r.x)*r.y,r.x*r.y)*vec4(A.a,B.a,C.a,D.a);\n"
"        float sum=w.x+w.y+w.z+w.w;\n"
"        k=sum<=0.0?vec4(0.0):vec4((vec3(A)*w.x+vec3(B)*w.y+vec3(C)*w.z+vec3(D)*w.w)/sum,sum);\n"
"        if(fast) k.rgb=floor(k.rgb);\n"
"      }\n"
"    }else{ ivec2 i=ivec2(floor(f/256.0)); k=vec4(px(i.x,i.y)); }\n"
"    if(keys.x!=0 && k.a<127.5) discard;\n"
"    if(fast){\n"
"      if(mode.x==1||mode.x==7) q=k;\n"
"      else q=vec4(floor((k.rgb*q.rgb+255.0)/256.0),255.0);\n"
"      tag=m==1?1:m+int(clamp(rhw*160000.0,0.0,79.0));\n"
"    }else if(mode.x==1||mode.x==7) q=k;\n"
"    else if(mode.x==3) q.rgb=c.rgb+(k.rgb-c.rgb)*k.a/255.0;\n"
"    else if(mode.x==4) q=k*c/255.0;\n"
"    else if(mode.x==8) q.rgb=k.rgb+c.rgb;\n"
"    else q=vec4(k.rgb*c.rgb/255.0,keys.y!=0?k.a:c.a);\n"
"  }else if(fast) tag=m==1?1:2;\n"
"  if(fx.x!=0){ q.rgb+=fast?floor(s.rgb):s.rgb; if(fast) q.rgb=clamp(q.rgb,0.0,255.0); }\n"
"  if(fx.y!=0){\n"
"    float g=clamp(s.a,0.0,255.0);\n"
"    if(fast){ g=floor(g); q.rgb=floor((q.rgb*g+vec3(fogc)*(255.0-g)+127.0)/255.0); }\n"
"    else q.rgb=mix(vec3(fogc),q.rgb,g/255.0);\n"
"  }\n"
"  if(fast && m==83 && ts.x!=0){\n"
"    int d=int(clamp((rhw-0.00003)*9800.0,0.0,1.0)*clamp((80.0-slope)/54.0,0.0,1.0)*256.0);\n"
"    ivec2 i=ivec2(floor(f));\n"
"    int n=((grain(i>>4)*3+grain(i>>6)*2)*d*min(int(q.g),40))>>16;\n"
"    q.rgb+=float(n);\n"
"  }\n"
"  if(atest.x!=0){\n"
"    int v=int(q.a+0.5),r=atest.z; bool ok=true;\n"
"    if(atest.y==1) ok=false; else if(atest.y==2) ok=v<r; else if(atest.y==3) ok=v==r;\n"
"    else if(atest.y==4) ok=v<=r; else if(atest.y==5) ok=v>r; else if(atest.y==6) ok=v!=r;\n"
"    else if(atest.y==7) ok=v>=r;\n"
"    if(!ok) discard;\n"
"  }\n"
"  o=vec4(clamp(q.rgb,0.0,255.0),fx.z!=0?clamp(q.a,0.0,255.0):float(tag))/255.0;\n"
"}\n";

typedef struct { float x, y, rhw, u, v; uint32_t color, spec, mat; } Vtx;
static struct { GLint size, tex, sand, ts, mode, keys, atest, fx, fogc; } U;
static GLuint g_vbo, g_sand_tex;
static Vtx *g_v;
static int *g_first;
static int g_cap_v, g_cap_first;

/* ------------------------------------------------------------- textures */
typedef struct { const uint32_t *src; GLuint id; int w, h; bool stale; } Tex;
#define NTEX 4096                    /* open addressing by source pointer */
static Tex g_texs[NTEX];
static int g_ntexs;

static Tex *tex_slot(const uint32_t *src)
{
    uint32_t i = (uint32_t)(((uintptr_t)src >> 4) * 2654435761u) >> 20;
    while (g_texs[i].src && g_texs[i].src != src) i = (i + 1) & (NTEX - 1);
    return &g_texs[i];
}

void gpu_texture_changed(const uint32_t *src)
{
    if (!g_on) return;
    Tex *t = tex_slot(src);
    if (t->src) t->stale = true;
}

static GLuint new_texture(void)
{
    GLuint id;
    gl_GenTextures(1, &id);
    gl_BindTexture(GL_TEXTURE_2D, id);
    gl_TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl_TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl_TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    return id;
}

static void bind_texture(const RasterState *st)
{
    Tex *t = tex_slot(st->tex);
    if (!t->src) {
        t->src = st->tex;
        t->id = new_texture();
        t->stale = true;
        g_ntexs++;
    } else gl_BindTexture(GL_TEXTURE_2D, t->id);
    if (t->stale || t->w != st->tex_w || t->h != st->tex_h) {
        gl_TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, st->tex_w, st->tex_h, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, st->tex);
        t->w = st->tex_w;
        t->h = st->tex_h;
        t->stale = false;
    }
}

/* -------------------------------------------------------------- targets */
#define MAXROWS 4096
typedef struct { const uint32_t *px; int w, h; GLuint tex, fbo; uint8_t dirty[MAXROWS]; } Target;
static Target g_targets[8];

void gpu_target_dirty(const uint32_t *px, int y0, int y1)
{
    if (!g_on) return;
    for (int i = 0; i < 8; i++)
        if (g_targets[i].px == px) memset(g_targets[i].dirty + y0, 1, (size_t)(y1 - y0));
}

static Target *target(const RasterState *st)
{
    Target *t = NULL;
    for (int i = 0; i < 8 && !t; i++)
        if (g_targets[i].px == st->dst || !g_targets[i].px) t = &g_targets[i];
    if (!t || st->dst_h > MAXROWS) return NULL;
    if (!t->px) {
        t->tex = new_texture();
        gl_TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, st->dst_pitch, st->dst_h, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, NULL);
        p_glGenFramebuffers(1, &t->fbo);
        p_glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
        p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->tex, 0);
        if (p_glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return NULL;
        t->px = st->dst;
        t->w = st->dst_pitch;
        t->h = st->dst_h;
        memset(t->dirty, 1, sizeof t->dirty);
    }
    gl_BindTexture(GL_TEXTURE_2D, t->tex);
    for (int y = 0; y < t->h;) {
        if (!t->dirty[y]) { y++; continue; }
        int e = y;
        while (e < t->h && t->dirty[e]) t->dirty[e++] = 0;
        gl_TexSubImage2D(GL_TEXTURE_2D, 0, 0, y, t->w, e - y, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, t->px + (size_t)y * t->w);
        y = e;
    }
    return t;
}

/* ----------------------------------------------------------------- draw */
static GLenum blend_factor(int mode)
{
    switch (mode) {
    case 1: case 8: return GL_ZERO;
    case 3: return GL_SRC_COLOR;
    case 4: return GL_ONE_MINUS_SRC_COLOR;
    case 5: case 11: return GL_SRC_ALPHA;
    case 6: return GL_ONE_MINUS_SRC_ALPHA;
    case 9: return GL_DST_COLOR;
    case 10: return GL_ONE_MINUS_DST_COLOR;
    default: return GL_ONE;
    }
}

static void set_state(const RasterState *st)
{
    if (st->tex) bind_texture(st);
    p_glUniform2i(U.ts, st->tex ? st->tex_w : 0, st->tex_h);
    p_glUniform3i(U.mode, st->tex_blend, st->address, st->linear);
    p_glUniform3i(U.keys, st->colorkey, st->tex_has_alpha, raster_is_fast(st));
    p_glUniform3i(U.atest, st->alpha_test, st->alpha_func, st->alpha_ref);
    p_glUniform3i(U.fx, st->specular, st->fog, st->alpha_blend);
    p_glUniform3i(U.fogc, (st->fog_color >> 16) & 255, (st->fog_color >> 8) & 255, st->fog_color & 255);
    if (st->alpha_blend) {
        gl_Enable(GL_BLEND);
        p_glBlendFuncSeparate(blend_factor(st->src_blend), blend_factor(st->dst_blend), GL_ZERO, GL_ONE);
    } else gl_Disable(GL_BLEND);
    gl_Scissor(st->clip_x0, st->clip_y0, st->clip_x1 - st->clip_x0, st->clip_y1 - st->clip_y0);
}

static bool draw_batch(const RasterState *states, int nstates, const TLVertex *verts, const int *tri_state,
                       const uint8_t *tri_mat, int ntris)
{
    if (g_ntexs > NTEX / 2) { rlog("GPU rasterizer: too many textures, back to the CPU"); return false; }
    int y0 = states[0].dst_h, y1 = 0;
    for (int i = 0; i < nstates; i++) {
        if (states[i].clip_x0 >= states[i].clip_x1 || states[i].clip_y0 >= states[i].clip_y1) continue;
        if (states[i].clip_y0 < y0) y0 = states[i].clip_y0;
        if (states[i].clip_y1 > y1) y1 = states[i].clip_y1;
    }
    if (y0 >= y1) return true;
    if (ntris * 3 > g_cap_v) {
        g_cap_v = ntris * 6;
        g_v = realloc(g_v, sizeof *g_v * (size_t)g_cap_v);
    }
    if (nstates + 1 > g_cap_first) {
        g_cap_first = (nstates + 1) * 2;
        g_first = realloc(g_first, sizeof *g_first * (size_t)g_cap_first);
    }
    int n = 0, s = 0;
    for (int i = 0; i < ntris; i++) {
        while (s <= tri_state[i]) g_first[s++] = n;
        if (!tri_mat[i]) continue;                      /* culled */
        const TLVertex *v = verts + 3 * i;
        const bool gouraud = states[tri_state[i]].gouraud;
        for (int k = 0; k < 3; k++) {
            const TLVertex *cv = gouraud ? &v[k] : v;
            g_v[n++] = (Vtx){v[k].x, v[k].y, v[k].rhw > 0 ? v[k].rhw : 1e-6f, v[k].u, v[k].v, cv->color, cv->specular, tri_mat[i]};
        }
    }
    while (s <= nstates) g_first[s++] = n;

    p_glActiveTexture(GL_TEXTURE0);
    Target *t = target(&states[0]);
    if (!t) { rlog("GPU rasterizer: no render target, back to the CPU"); return false; }
    p_glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
    gl_Viewport(0, 0, t->w, t->h);
    p_glUniform2f(U.size, (float)t->w, (float)t->h);
    p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(sizeof *g_v * (size_t)n), g_v, GL_STREAM_DRAW);
    for (int i = 0; i < nstates; i++) {
        if (g_first[i] == g_first[i + 1] || states[i].clip_x0 >= states[i].clip_x1 || states[i].clip_y0 >= states[i].clip_y1) continue;
        set_state(&states[i]);
        gl_DrawArrays(GL_TRIANGLES, g_first[i], g_first[i + 1] - g_first[i]);
    }
    gl_ReadPixels(0, y0, t->w, y1 - y0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, states[0].dst + (size_t)y0 * t->w);
    GLenum e = gl_GetError();
    if (e) {
        rlog("GPU rasterizer: OpenGL error 0x%x, back to the CPU", e);
        return false;
    }
    return true;
}

/* -------------------------------------------------------------- startup */
static GLuint shader(GLenum kind, const char *src)
{
    GLuint s = p_glCreateShader(kind);
    p_glShaderSource(s, 1, &src, NULL);
    p_glCompileShader(s);
    GLint ok;
    p_glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char msg[600];
        p_glGetShaderInfoLog(s, sizeof msg, NULL, msg);
        rlog("GPU rasterizer: shader: %s", msg);
        return 0;
    }
    return s;
}

/* NVIDIA cards are used by default. Others only with IRC_GPU=1, until they have been tested. */
static bool open_context(bool any)
{
    SDL_SharedObject *so = SDL_LoadObject("libEGL.so.1");
    if (!so) return false;
    __typeof__(&eglGetProcAddress) gpa = (__typeof__(&eglGetProcAddress))SDL_LoadFunction(so, "eglGetProcAddress");
    if (!gpa) return false;
#define E(n) __typeof__(&n) e_##n = (__typeof__(&n))SDL_LoadFunction(so, #n); if (!e_##n) return false
    E(eglInitialize); E(eglChooseConfig); E(eglBindAPI); E(eglCreateContext); E(eglQueryString);
    E(eglMakeCurrent);
#undef E
    p_make_current = e_eglMakeCurrent;
    PFNEGLQUERYDEVICESEXTPROC devices = (PFNEGLQUERYDEVICESEXTPROC)gpa("eglQueryDevicesEXT");
    PFNEGLGETPLATFORMDISPLAYEXTPROC display = (PFNEGLGETPLATFORMDISPLAYEXTPROC)gpa("eglGetPlatformDisplayEXT");
    EGLDeviceEXT dev[8];
    EGLint n = 0;
    if (!devices || !display || !devices(8, dev, &n)) return false;
    for (int k = 0; k < (any ? 2 * n : n); k++) {     /* second round: the other makers */
        const bool nvidia = k < n;
        EGLDisplay d = display(EGL_PLATFORM_DEVICE_EXT, dev[k % n], NULL);
        if (d == EGL_NO_DISPLAY || !e_eglInitialize(d, NULL, NULL)) continue;
        const char *vendor = e_eglQueryString(d, EGL_VENDOR);
        if (!vendor || !strstr(vendor, "NVIDIA") == nvidia) continue;
        static const EGLint ca[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_NONE};
        static const EGLint xa[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 3, EGL_NONE};
        EGLConfig cfg;
        EGLint nc = 0;
        if (!e_eglChooseConfig(d, ca, &cfg, 1, &nc) || !nc || !e_eglBindAPI(EGL_OPENGL_API)) continue;
        EGLContext ctx = e_eglCreateContext(d, cfg, EGL_NO_CONTEXT, xa);
        if (ctx == EGL_NO_CONTEXT || !p_make_current(d, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) continue;
#define L(T, f) if (!(p_##f = (T)gpa(#f))) return false;
        GLF(L)
#undef L
#define L(R, f, A) if (!(gl_##f = (R (APIENTRY *) A)gpa("gl" #f))) return false;
        GL1(L)
#undef L
        const char *name = (const char *)gl_GetString(GL_RENDERER);
        if (name && (strstr(name, "llvmpipe") || strstr(name, "softpipe"))) continue;
        return true;
    }
    return false;
}

static bool setup(bool any)
{
    if (!open_context(any)) { rlog("GPU rasterizer: no suitable card, using the CPU"); return false; }
    GLuint vs = shader(GL_VERTEX_SHADER, VS), fs = shader(GL_FRAGMENT_SHADER, FS), prog = p_glCreateProgram();
    if (!vs || !fs) return false;
    p_glAttachShader(prog, vs);
    p_glAttachShader(prog, fs);
    p_glLinkProgram(prog);
    GLint ok;
    p_glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) { rlog("GPU rasterizer: program did not link, using the CPU"); return false; }
    p_glUseProgram(prog);
#define L(n) U.n = p_glGetUniformLocation(prog, #n)
    L(size); L(tex); L(sand); L(ts); L(mode); L(keys); L(atest); L(fx); L(fogc);
#undef L
    p_glUniform1i(U.tex, 0);
    p_glUniform1i(U.sand, 1);
    gl_PixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gl_PixelStorei(GL_PACK_ALIGNMENT, 1);
    static uint8_t grain[256 * 256];
    for (int i = 0; i < 256 * 256; i++) grain[i] = (uint8_t)(raster_grain(i & 255, i >> 8) + 16);
    p_glActiveTexture(GL_TEXTURE1);
    g_sand_tex = new_texture();
    gl_TexImage2D(GL_TEXTURE_2D, 0, GL_R8, 256, 256, 0, GL_RED, GL_UNSIGNED_BYTE, grain);
    GLuint vao;
    p_glGenVertexArrays(1, &vao);
    p_glBindVertexArray(vao);
    p_glGenBuffers(1, &g_vbo);
    p_glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    for (GLuint i = 0; i < 5; i++) p_glEnableVertexAttribArray(i);
    p_glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void *)0);
    p_glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void *)offsetof(Vtx, u));
    p_glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vtx), (void *)offsetof(Vtx, color));
    p_glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vtx), (void *)offsetof(Vtx, spec));
    p_glVertexAttribIPointer(4, 1, GL_UNSIGNED_INT, sizeof(Vtx), (void *)offsetof(Vtx, mat));
    gl_Enable(GL_SCISSOR_TEST);
    if (gl_GetError()) { rlog("GPU rasterizer: setup error, using the CPU"); return false; }
    rlog("GPU rasterizer: %s", (const char *)gl_GetString(GL_RENDERER));
    return true;
}

/* A thread of its own holds the context: the caller's thread may already hold the window's,
 * and only one can be current per thread. The caller always waits for the answer. */
static SDL_Semaphore *g_ask, *g_answer;
static struct {
    const RasterState *states; int nstates; const TLVertex *verts; const int *tri_state; const uint8_t *tri_mat; int ntris;
    bool ok;
} g_job;

static int SDLCALL gpu_thread(void *arg)
{
    g_job.ok = setup(arg != NULL);
    SDL_SignalSemaphore(g_answer);
    while (g_job.ok) {
        SDL_WaitSemaphore(g_ask);
        g_job.ok = draw_batch(g_job.states, g_job.nstates, g_job.verts, g_job.tri_state, g_job.tri_mat, g_job.ntris);
        SDL_SignalSemaphore(g_answer);
    }
    return 0;
}

bool gpu_draw(const RasterState *states, int nstates, const TLVertex *verts, const int *tri_state,
              const uint8_t *tri_mat, int ntris)
{
    if (!g_on) return false;
    g_job.states = states; g_job.nstates = nstates; g_job.verts = verts;
    g_job.tri_state = tri_state; g_job.tri_mat = tri_mat; g_job.ntris = ntris;
    SDL_SignalSemaphore(g_ask);
    SDL_WaitSemaphore(g_answer);
    return g_on = g_job.ok;
}

bool gpu_init(void)
{
    const char *want = SDL_getenv("IRC_GPU");
    if (want && !SDL_atoi(want)) return false;
    g_ask = SDL_CreateSemaphore(0);
    g_answer = SDL_CreateSemaphore(0);
    SDL_Thread *th = SDL_CreateThread(gpu_thread, "gpu", want ? &g_job : NULL);
    if (!th) return false;
    SDL_DetachThread(th);
    SDL_WaitSemaphore(g_answer);
    return g_on = g_job.ok;
}
