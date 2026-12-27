/* Rally 4.81 / Linux SDL3 GL compatibility renderer.
 * The extra byte is local to the HD surface, never written to the game's
 * RGB565 buffer. 0 is reserved for text, instruments, menus and other blits.
 * The last pass only uses the current frame. */
#include "ally_gpu.h"
#include "runtime.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define GL_GLEXT_PROTOTYPES 1
#include <SDL3/SDL_opengl.h>
#include "finish.inc"
int rally_visual=1;
static GLuint prog;
static GLint heading;
static int tried;

static GLuint shader(GLenum type,const char *code){
    GLuint h=glCreateShader(type);
    if(!h)return 0;
    glShaderSource(h,1,&code,NULL);glCompileShader(h);
    GLint ok=0;glGetShaderiv(h,GL_COMPILE_STATUS,&ok);
    if(!ok){
        char log[1024]={0};glGetShaderInfoLog(h,sizeof log,NULL,log);
        rlog("Rally light: compile failure %s",log);glDeleteShader(h);return 0;
    }
    return h;
}
static void init_light(SDL_Renderer *ren){
    tried=1;
    if(!SDL_GL_GetCurrentContext() || strcmp(SDL_GetRendererName(ren),"opengl")!=0)return;
    GLuint vs=shader(GL_VERTEX_SHADER,"#version 120\nvoid main(){gl_Position=gl_Vertex;}");
    GLuint fs=shader(GL_FRAGMENT_SHADER,finish_fragment);
    if(!vs||!fs){if(vs)glDeleteShader(vs);if(fs)glDeleteShader(fs);return;}
    GLuint p=glCreateProgram();
    glAttachShader(p,vs);glAttachShader(p,fs);glLinkProgram(p);
    glDeleteShader(vs);glDeleteShader(fs);
    GLint ok;glGetProgramiv(p,GL_LINK_STATUS,&ok);
    if(!ok){char log[1024]={0};glGetProgramInfoLog(p,sizeof log,NULL,log);
        rlog("Rally light: link failure %s",log);glDeleteProgram(p);return;}
    prog=p;
    heading=glGetUniformLocation(p,"camera");
    rlog("Rally light: GL active on %s; 1920x1080, depth shading and material pass",glGetString(GL_RENDERER));
}
void ally_finish(SDL_Renderer *ren,SDL_Texture *src,int width,int height,const uint32_t *buffer){
    if(!rally_visual || (tried && !prog))return;
    SDL_FlushRenderer(ren);
    if(!tried)init_light(ren);
    if(!prog)return;
    GLuint t=SDL_GetNumberProperty(SDL_GetTextureProperties(src),SDL_PROP_TEXTURE_OPENGL_TEXTURE_NUMBER,0);
    if(!t)return;
    GLint saved,active,old;
    glGetIntegerv(GL_CURRENT_PROGRAM,&saved);glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
    glActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_TEXTURE_BINDING_2D,&old);
    glPushAttrib(GL_ENABLE_BIT|GL_VIEWPORT_BIT|GL_COLOR_BUFFER_BIT);
    glDisable(GL_BLEND);glDisable(GL_SCISSOR_TEST);glDisable(GL_CULL_FACE);glDisable(GL_DEPTH_TEST);
    glViewport(0,0,width,height);
    glBindTexture(GL_TEXTURE_2D,t);
    glUseProgram(prog);
    float yaw=rd16(0x4f9c98)*0.0000958737992f;
    float pitch=(int16_t)rd16(0x4f9c9a)*0.0000958737992f;
    glUniform4f(heading,sinf(yaw),cosf(yaw),sinf(pitch),cosf(pitch));
    // Recover the original needle from the 640x360 dial blit. If the game
    // hides it or the panel layout changes, keep the stock UI.
    int vx=0,vy=0,white=0;
    const int cy=868;
    const int cx=((buffer[cy*1920+301]&0xffffff)==0xffffff &&
                  (buffer[684*1920+301]&0xffffff)==0xa5a6a5)?301:241;
    if((buffer[cy*1920+cx]&0xffffff)==0xffffff && (buffer[684*1920+cx]&0xffffff)==0xa5a6a5){
        for(int dy=-99;dy<=99;dy+=3)for(int dx=-99;dx<=99;dx+=3){
            if(dx*dx+dy*dy<1089 || dx*dx+dy*dy>9801)continue;
            uint32_t pix=buffer[(cy+dy)*1920+cx+dx];
            if((pix&0xf0f0f0)==0xf0f0f0){white++;vx+=dx;vy+=dy;}
        }
    }
    int dial=white>=6 && white<160 && (int64_t)vx*vx+(int64_t)vy*vy>900*white*white;
    int map=((buffer[676*1920+1522]&0xffffff)==0x080808 &&
             (buffer[1051*1920+1711]&0xffffff)==0x080808 &&
             (buffer[694*1920+1870]&0xffffff)==0x080808);
    glUniform4f(glGetUniformLocation(prog,"instruments"),atan2f((float)vy,(float)vx),dial,map,(float)cx+.5f);
    if(getenv("IRC_GFX_DIAG")) {
        static unsigned long long last;
        if(SDL_GetTicks()>last+1800){
            last=SDL_GetTicks();rlog("Rally meter %u %d %d %d %d",white,vx,vy,dial,map);
        }
    }

    glBegin(GL_TRIANGLES);glVertex2f(-1,-1);glVertex2f(3,-1);glVertex2f(-1,3);glEnd();
    glUseProgram(saved);glPopAttrib();glBindTexture(GL_TEXTURE_2D,old);glActiveTexture(active);
}

// Cache only vehicle liveries. Upscale once per upload instead of doing
// four extra texture lookups for every frame. Cache replacements take place
// after the draw batch has completed so no worker holds a stale atlas.
enum { SLOTS=12, EDGE=1024 };
static struct { const uint32_t *key;uint32_t *image; } garage[SLOTS];
static unsigned replace;
static inline int delta_rgb(uint32_t a,uint32_t b){
    return abs((int)(a&255)-(int)(b&255))+abs((int)((a>>8)&255)-(int)((b>>8)&255))+abs((int)((a>>16)&255)-(int)((b>>16)&255));
}
static void paint_atlas(const uint32_t *in,uint32_t *out){
    for(int y=0;y<256;y++)for(int x=0;x<256;x++){
        uint32_t a=in[y*256+x],b=in[y*256+((x+1)&255)];
        uint32_t c=in[((y+1)&255)*256+x],d=in[((y+1)&255)*256+((x+1)&255)];
        int ad=delta_rgb(a,d),bc=delta_rgb(b,c);
        int mask=(a&b&c&d)>>24;
        float strength=mask==255 ? fminf(.83f,fabsf((float)ad-bc)*.007f) : 0;
        if((x&31)==31 || (y&31)==31)strength=0;
        for(int j=0;j<4;j++)for(int i=0;i<4;i++){
            float u=(i+.5f)*.25f,v=(j+.5f)*.25f;
            float s=u*u*(3-2*u),t=v*v*(3-2*v);
            if(mask==255){u+=.60f*(s-u);v+=.60f*(t-v);}
            float w=u*v;
            float diag=ad<bc ? fminf(u,v):fmaxf(0,u+v-1);
            w+=strength*(diag-w);
            float wa=1-u-v+w,wb=u-w,wc=v-w;
            uint32_t rgb=0;
            for(int k=0;k<32;k+=8){
                float chan=(float)((a>>k)&255)*wa+(float)((b>>k)&255)*wb+
                           (float)((c>>k)&255)*wc+(float)((d>>k)&255)*w;
                rgb|=(uint32_t)(chan+.5f)<<k;
            }
            out[((y*4+j+2)&1023)*EDGE+((x*4+i+2)&1023)]=rgb;
        }
    }
}
static void cache_paint(const uint32_t *p){
    for(int i=0;i<SLOTS;i++)if(garage[i].key==p)garage[i].key=NULL;
    if((p[0]&0xffffff)!=0xfcfcfc || (p[255]&0xffffff)!=0 || (p[65280]&0xffffff)!=0)return;
    unsigned slot=replace++%SLOTS;
    if(!garage[slot].image)garage[slot].image=malloc(EDGE*EDGE*4);
    if(!garage[slot].image)return;
    paint_atlas(p,garage[slot].image);
    gpu_texture_changed(garage[slot].image);
    garage[slot].key=p;
}
const uint32_t *rally_paint(const uint32_t *p){
    for(unsigned i=0;i<SLOTS;i++)if(garage[i].key==p)return garage[i].image;
    return NULL;
}

/* A restrained edge enhancement on texture upload. Skip neighbours of
 * colour keys and 32-texel atlas seams to avoid outlines. */
void rally_texture(uint32_t *p,int w,int h){
    if(getenv("IRC_CLASSIC_LOOK") && rally_visual)rally_visual=0;
    if(w!=256||h!=256||!rally_visual)return;
    uint32_t *src=malloc(256*256*4);
    if(!src)return;
    memcpy(src,p,256*256*4);
    for(int y=1;y<255;y++)for(int x=1;x<255;x++){
        if(!(x&31)||!(y&31)||(x&31)==31||(y&31)==31)continue;
        int i=y*256+x;
        uint32_t a=src[i],b=src[i-1],c=src[i+1],d=src[i-256],e=src[i+256];
        if((a&b&c&d&e)>>24!=255)continue;
        uint32_t px=0xff000000;
        for(int k=0;k<24;k+=8){
            int v=(a>>k)&255;
            int avg=(((b>>k)&255)+((c>>k)&255)+((d>>k)&255)+((e>>k)&255)+2)/4;
            int s=(v-avg)*3/5;
            v+=s<-16?-16:s>16?16:s;
            px|=(uint32_t)(v<0?0:v>255?255:v)<<k;
        }
        p[i]=px;
    }
    free(src);
    cache_paint(p);
}
