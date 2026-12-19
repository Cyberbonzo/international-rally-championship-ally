/* 4.81 paints a 640x480 UI at (150,110) then keys BORDER.GFX over it
   (4056c6/405924). Extend the frame between marks and recompose its aperture.
   The center, including all text, stays at 1:1 until final uniform scaling. */
#include "runtime.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int ally_menu_enabled;
enum { WIDE=1067, OFFSET=133 };
static unsigned char key[600][800];
static int state;
static uint32_t canvas[600][WIDE];
static short mapping[WIDE];
static int prep(void){
    char path[1024];
    snprintf(path,sizeof path,"%s/FILES/GFX/BORDER.GFX",g_cfg.data_dir);
    FILE *f=fopen(path,"rb");
    if(!f)return -1;
    for(int y=0;y<600;y++){
        unsigned char rgb[2400];
        if(fread(rgb,1,sizeof rgb,f)!=sizeof rgb){fclose(f);return -1;}
        for(int x=0;x<800;x++)
            key[y][x]=(rgb[3*x]<8 && rgb[3*x+1]>=248 && rgb[3*x+2]<8);
    }
    fclose(f);
    /* Keep every sponsor at its original size. Extra grid space is
       introduced only in the gaps between the marks. */
    static const int anchors[][2]={{0,0},{273,273},{282,365},{334,417},
      {344,515},{610,781},{626,893},{799,1066}};
    for(unsigned i=1;i<sizeof anchors/sizeof *anchors;i++){
        int start=anchors[i-1][1],end=anchors[i][1],a=anchors[i-1][0],b=anchors[i][0];
        for(int x=start;x<=end;x++)mapping[x]=a+((b-a)*(x-start)+(end-start)/2)/(end-start);
    }
    return key[300][400]?1:-1;
}
static uint32_t accent(int x,int y,int luma){
    int edge=x<603?x-150:1056-x;
    int strip=(x+y*2/3+320)%96;
    int grid=((x+11)%64==0 || (y+18)%64==0);
    int intensity=15+edge/8+grid*8+(strip<22?10:0)+(strip<2?12:0);
    if(edge<7)intensity+=20;
    int v=(intensity*luma)>>8;
    return ((v/9)<<16)|((v/10)<<8)|v;
}
int ally_compose_menu(const uint32_t *pixels,int w,int h,const uint32_t **out){
    *out=pixels;
    if(!ally_menu_enabled || w!=800 || h!=600)return w;
    if(!state)state=prep();
    if(state<0) {
        memset(canvas,0,sizeof canvas);
        for(int y=0;y<600;y++)memcpy(canvas[y]+OFFSET,pixels+y*800,800*4);
        *out=&canvas[0][0];return WIDE;
    }
    unsigned k=0;
    for(int j=0;j<60;j+=6)k+=(pixels[800*j+8]>>16)&255;
    if(k<40) {
        memset(canvas,0,sizeof canvas);
        for(int y=0;y<600;y++)memcpy(canvas[y]+OFFSET,pixels+y*800,800*4);
        *out=&canvas[0][0];return WIDE;
    }
    int luma=SDL_min(255u,k/9);
    for(int y=0;y<600;y++){
        const uint32_t *src=pixels+y*800;
        uint32_t *dst=canvas[y];
        for(int x=0;x<WIDE;x++){
            int u=mapping[x];
            if(!key[y][u]){
                dst[x]=src[u]; continue;
            }
            int xx=x-OFFSET;
            if(xx>=150 && xx<790 && key[y][xx]){
                uint32_t v=src[xx];
                /* Fade only the dark blue photographic backdrop, never UI ink. */
                int d=SDL_min(xx-150,789-xx);
                if(d<44 && (v&0xff00)==0 && (v&255)<145 && ((v>>16)&255)<36){
                    uint32_t b=accent(x,y,luma);
                    int a=d*256/44;
                    v=((((v&0xff00ff)*a+(b&0xff00ff)*(256-a))>>8)&0xff00ff)|
                      ((((b&0xff00)*(256-a))>>8)&0xff00);
                }
                dst[x]=v;
            } else dst[x]=accent(x,y,luma);
        }
    }
    *out=&canvas[0][0];
    return WIDE;
}
