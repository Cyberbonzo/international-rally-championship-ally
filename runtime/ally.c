/* English 4.81: switch projection and logical viewport as one operation.
   The first two entries are focal reference sizes, not the visible bounds. */
#include "runtime.h"
#include <stdlib.h>
#include <stdio.h>

static int select_display(SDL_Renderer *ren) {
    int mode=0;
    FILE *in=fopen("display.mode","r");
    if (in) { if (fscanf(in,"%d",&mode)!=1 || mode<0 || mode>3) mode=0; fclose(in); }
    const char *forced=getenv("IRC_TEST_MODE");
    if (forced && *forced>='0' && *forced<='3') return *forced-'0';
    SDL_Surface *picture=SDL_LoadBMP("display.bmp");

    SDL_Texture *tex=picture ? SDL_CreateTextureFromSurface(ren,picture) : NULL;
    if(picture) SDL_DestroySurface(picture);

    SDL_SetRenderLogicalPresentation(ren,1920,1080,SDL_LOGICAL_PRESENTATION_LETTERBOX);
    Uint64 deadline=SDL_GetTicks()+4000;
    bool done=false;
    while(!done) {
        SDL_Event e;
        while(SDL_PollEvent(&e)){
            if(e.type==SDL_EVENT_QUIT || e.type==SDL_EVENT_WINDOW_CLOSE_REQUESTED) exit(0);
            if(e.type==SDL_EVENT_KEY_DOWN && !e.key.repeat){
                switch(e.key.scancode){
                case SDL_SCANCODE_UP: case SDL_SCANCODE_LEFT: case SDL_SCANCODE_Z:
                    mode=(mode+3)%4;deadline=0;break;
                case SDL_SCANCODE_DOWN: case SDL_SCANCODE_RIGHT: case SDL_SCANCODE_X:
                    mode=(mode+1)%4;deadline=0;break;
                case SDL_SCANCODE_RETURN: case SDL_SCANCODE_SPACE:done=true;break;
                case SDL_SCANCODE_ESCAPE:exit(0);
                default:break;
                }
            }
            if(e.type==SDL_EVENT_MOUSE_BUTTON_UP && e.button.button==1){
                SDL_ConvertEventToRenderCoordinates(ren,&e);
                int y=(int)e.button.y-516;
                if(e.button.x>=110 && e.button.x<=1810 && y>=0 && y<400 && y%100<88){mode=y/100;done=true;}
            }
        }
        Uint64 now=SDL_GetTicks();
        if(deadline && now>=deadline) break;
        SDL_SetRenderDrawColor(ren,0,0,0,255);
        SDL_RenderClear(ren);
        if(tex) SDL_RenderTexture(ren,tex,NULL,NULL);
        else {
            const char *labels[]={"Widescreen   /   Proportional menus", "Widescreen   /   Stretch menus", "Classic      /   4:3", "Stretch      /   Full screen"};
            SDL_SetRenderScale(ren,4,4);
            SDL_SetRenderDrawColor(ren,15,24,35,255);
            SDL_RenderClear(ren);
            SDL_SetRenderDrawColor(ren,255,178,56,255);
            SDL_RenderDebugText(ren,34,49,"INTERNATIONAL RALLY CHAMPIONSHIP");
            SDL_SetRenderDrawColor(ren,197,215,225,255);
            SDL_RenderDebugText(ren,34,80,"SELECT DISPLAY");
            for(int i=0;i<4;++i) {
                SDL_SetRenderDrawColor(ren,32,47,61,255);
                SDL_FRect box={27.5f,129+25*i,425,22};
                SDL_RenderFillRect(ren,&box);
                SDL_SetRenderDrawColor(ren,245,246,249,255);
                SDL_RenderDebugText(ren,36,136+25*i,labels[i]);
            }
            SDL_RenderDebugText(ren,34,243,"Move   UP/DOWN    Start   ENTER");
            SDL_SetRenderScale(ren,1,1);
        }
        SDL_SetRenderDrawColor(ren,255,178,56,255);
        for(int i=0;i<4;i++){
            SDL_FRect r={110+i,516+mode*100+i,1700-2*i,88-2*i}; SDL_RenderRect(ren,&r);
        }
        SDL_FRect line={110,516+mode*100,13,88};
        SDL_RenderFillRect(ren,&line);
        if(deadline){
            SDL_FRect bar={1220,981,365.f*(deadline-now)/4000.f,6};SDL_RenderFillRect(ren,&bar);
        }else{
            SDL_SetRenderDrawColor(ren,13,19,28,255);
            SDL_FRect cover={1500,955,370,72};SDL_RenderFillRect(ren,&cover);
        }
        SDL_RenderPresent(ren);
        SDL_Delay(12);
    }
    SDL_SetRenderLogicalPresentation(ren,0,0,SDL_LOGICAL_PRESENTATION_DISABLED);
    if(tex) SDL_DestroyTexture(tex);
    FILE *out=fopen("display.mode.tmp","w");
    if(out){fprintf(out,"%d\n",mode);if(fclose(out)==0)rename("display.mode.tmp","display.mode");}
    return mode;
}
void irc_display(SDL_Renderer *ren) {
    if(rd32(0x488669)!=640 || rd32(0x48866d)!=480 || rd32(0x58a218)!=640 || rd32(0x58a21c)!=480 || rd32(0x58a228)!=320) return;
    int mode=select_display(ren);
    extern int ally_menu_enabled;
    ally_menu_enabled=(mode==0);
    g_cfg.stretch=mode==1 || mode==3;
    if(mode<2){
        wr32(0x48866d,360); // accelerated mode 6 only, leave videos alone
        wr32(0x58a218,480); wr32(0x58a21c,360);
        wr32(0x58a220,640); wr32(0x58a224,360);
        wr32(0x58a228,320); wr32(0x58a22c,180);
        g_cfg.render_scale=3;
    }
    rlog("IRC 1.0.1 Ally display=%d; 0=wide 1=wide+stretch menus 2=classic 3=stretch",mode);
}
