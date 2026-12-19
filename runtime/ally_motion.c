/* English 4.81. A new 3D world sample on each render pass. No image history.
   Original force integration, race clock and collisions still run at 50 Hz.
   Keep two consecutive accepted simulation states. Read them only when the
   renderer constructs the scene, never when physics reads its own state. */
#include "runtime.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { BASE=0x4e3ce4, SIZE=0x400, CARS=8, STEP=20000000, CLOCK=0x48851c };
struct sample {
    uint32_t tick, car[CARS][SIZE/4];
};
static struct sample states[2];
static int current,ready,enabled=-1;
static int64_t target,phase;
static unsigned use_pose;
static uint32_t last_camera;
static int past_steps;
void irc_motion_tick(void)
{
    if(enabled<0) {
        const char *s=getenv("IRC_FIXED50");
        enabled=!(s && *s=='1');
        if(enabled)rlog("IRC: native 3D motion at display rate; 20 ms dynamics");
    }
    if(!enabled)return;
    uint32_t tick=rd32(0x4eb810);
    if(!rd32(0x502e08) || rd32(0x502dfc) || rd32(0x4eb898) || rd32(0x4eb880)){
        ready=0;target=0;return;
    }
    if(ready && states[current].tick==tick)return;
    if(!ready || tick!=states[current].tick+1){ready=0;target=0;}
    current^=1;
    states[current].tick=tick;
    memcpy(states[current].car,g_mem+BASE,sizeof states[0].car);
    if(ready<2)ready++;
}
static unsigned distance32(uint32_t a,uint32_t b)
{
    uint32_t d=a-b;return (d>>31)?0u-d:d;
}
void irc_motion_scene(void)
{
    use_pose=0;
    if(ready!=2 || !rd32(0x502e08) || rd32(0x502dfc) || rd32(0x4eb898) ||
       rd32(0x4eb880) || states[current].tick!=rd32(0x4eb810)){
        target=0;return;
    }
    const int64_t now=SDL_GetTicksNS();
    const int32_t ms=(int32_t)((uint32_t)(now/1000000)-rd32(CLOCK));
    if(ms<0 || ms>32){target=0;return;}
    const int64_t start=now-now%1000000-(int64_t)ms*1000000;
    /* Lock to the 60Hz render clock rather than OS wake-up jitter. A stall
       or camera cut re-establishes the phase in a single frame. */
    uint32_t camera=rd32(0x4f9a4c);
    if(!target || camera!=last_camera || g_cfg.fps_limit!=60 ||
       now-target<8000000 || now-target>26000000) {
        target=now;
    }else{
        target+=16666666+(++past_steps%3!=0);
        target+=(now-target)/16;
    }
    last_camera=camera;
    phase=target-start;
    if(phase<0)phase=0;
    if(phase>STEP)phase=STEP;
    for(unsigned i=0;i<CARS;i++){
        uint32_t *a=states[current^1].car[i],*b=states[current].car[i];
        if(!a[0x14c/4] || !b[0x14c/4])continue;
        if(distance32(a[0x164/4],b[0x164/4])>0x400000 ||
           distance32(a[0x168/4],b[0x168/4])>0x400000 ||
           distance32(a[0x16c/4],b[0x16c/4])>0x400000 ||
           distance32(a[0x174/4],b[0x174/4])>0x20000000)continue;
        use_pose|=1u<<i;
    }
}
uint32_t irc_motion_read(uint32_t car, unsigned offset)
{
    unsigned i=(car-BASE)/SIZE;
    if(i>=CARS || !(use_pose&(1u<<i)) || (car-BASE)%SIZE)
        return rd32(car+offset);
    uint32_t a=states[current^1].car[i][offset/4];
    uint32_t b=states[current].car[i][offset/4];
    /* Shortest arc for wrapping turns. Keep fixed-point precision until
       camera placement and perspective projection in the game. */
    if(offset<=0x120 && distance32(a,b)>0x10000000)return b;
    return a+(uint32_t)(((int64_t)(int32_t)(b-a)*phase)/STEP);
}
