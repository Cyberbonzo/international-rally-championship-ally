/* RAL.EXE English 4.81. Output only: Steam Input still supplies the keys.
 * 40FFBB skips 410008 unless a DirectInput wheel was acquired. Sample the
 * same player and tables here, without changing guest controls or effects. */
#include "runtime.h"
#include <stdlib.h>

enum { CAR = 0x4e3ce4, PHYSICS_TICK = 0x4eb810, PULSE_MS = 85 };

#ifdef __linux__
#include <linux/input.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <glob.h>
#include <errno.h>
/* Bazzite's HHD controller is hidden from SDL by Steam's keyboard-only
   template. Open only its effect endpoint. Never grab it or read inputs. */
static int ff_fd=-1,ff_id=-1;
static bool ff_play(int value) {
    struct input_event ev={.type=EV_FF,.code=(unsigned short)ff_id,.value=value};
    return write(ff_fd,&ev,sizeof ev)==sizeof ev;
}
static void ff_close(void) {
    if(ff_fd>=0){
        if(ff_id>=0){ff_play(0); ioctl(ff_fd,EVIOCRMFF,ff_id);}
        close(ff_fd);
    }
    ff_fd=ff_id=-1;
}
static bool ff_hhd(unsigned low,unsigned high) {
    static Uint64 retry,send;
    static int init,playing;
    Uint64 now=SDL_GetTicks();
    if(!low && !high) {
        if(playing && !ff_play(0))ff_close();
        playing=0;
        return ff_fd>=0;
    }
    if(ff_fd<0 && now>=retry) {
        glob_t paths={0};
        retry=now+2500;
        if(!glob("/dev/input/event*",0,NULL,&paths)){
            for(size_t i=0;i<paths.gl_pathc;i++){
                char name[128]={0};
                int f=open(paths.gl_pathv[i],O_RDWR|O_CLOEXEC|O_NONBLOCK);
                if(f<0)continue;
                struct input_id id={0};
                unsigned long bits[4]={0};
                if(ioctl(f,EVIOCGID,&id)>=0 && id.vendor==0x045e && id.product==0x0b00 &&
                   ioctl(f,EVIOCGNAME(sizeof name),name)>=0 &&
                   strcmp(name,"Microsoft X-Box One Elite 2 pad")==0 &&
                   ioctl(f,EVIOCGBIT(EV_FF,sizeof bits),bits)>0 &&
                   (bits[FF_RUMBLE/(8*sizeof(long))] & (1UL<<(FF_RUMBLE%(8*sizeof(long)))))){
                    ff_fd=f;
                    if(!init){init=1;}
                    rlog("Ally rumble output: HHD %s (%s)",name,paths.gl_pathv[i]);
                    break;
                }
                close(f);
            }
        }
        globfree(&paths);
    }
    if(ff_fd<0)return false;
    if(playing && now<send)return true;
    struct ff_effect fx={.type=FF_RUMBLE,.id=ff_id,.replay={.length=PULSE_MS}};
    fx.u.rumble.strong_magnitude=low;
    fx.u.rumble.weak_magnitude=high;
    if(ioctl(ff_fd,EVIOCSFF,&fx)>=0){
        ff_id=fx.id;
        if(ff_play(1)){playing=1;send=now+32;return true;}
    }
    rlog("Ally rumble failed: %s",strerror(errno));
    ff_close();playing=0;retry=now+3000;
    return false;
}
#endif

#ifdef __linux__
/* EVIOCSFF may block behind the HHD polling cycle. Queue just the newest
   pair of amplitudes, and never keep an expired effect alive. */
#include <pthread.h>
#include <stdatomic.h>
#include <time.h>
static pthread_t motor_thread;
static _Atomic unsigned command, no_device;
static _Atomic unsigned long long stamp;
static _Atomic int quitting;
static unsigned long long ticks_ms(void) {
    struct timespec ts;clock_gettime(CLOCK_MONOTONIC,&ts);
    return ts.tv_sec*1000ULL+ts.tv_nsec/1000000;
}
static void *motor_work(void *unused) {
    (void)unused;
    while(!atomic_load(&quitting)){
        unsigned long long t=atomic_load(&stamp);
        unsigned cmd=(ticks_ms()-t<70) ? atomic_load(&command) : 0;
        if(!ff_hhd(cmd>>16,cmd&65535u) && cmd) atomic_store(&no_device,1);
        else if(ff_fd>=0)atomic_store(&no_device,0);
        usleep(cmd?5000:14000);
    }
    ff_close();
    return NULL;
}
static void motor_exit(void){
    atomic_store(&quitting,1);
    pthread_join(motor_thread,NULL);
}
static bool submit(unsigned low,unsigned high){
    static int started;
    if(!started && (low||high)){
        if(pthread_create(&motor_thread,NULL,motor_work,NULL)!=0)started=-1;
        else {started=1;atexit(motor_exit);}
    }
    atomic_store(&command,(low<<16)|high);
    atomic_store(&stamp,ticks_ms());
    return started>0 && !atomic_load(&no_device);
}

#endif
static unsigned magnitude(uint32_t v)
{
    return v >> 31 ? 0u - v : v;
}

static unsigned limit(unsigned v, unsigned max)
{
    return v < max ? v : max;
}

/* Called on the SDL thread. Poll for a rumble-capable device only on demand.
 * Short commands expire even when the renderer stops presenting race frames. */
static void motors(unsigned low, unsigned high)
{
#ifdef __linux__
    if(submit(low, high))return;
#endif
    static SDL_Joystick *pad;
    static Uint64 retry, last;
    static bool running;
    Uint64 now = SDL_GetTicks();
    bool on = low || high;
    if (!on && !running) return;
    if (pad && !SDL_JoystickConnected(pad)) {
        SDL_CloseJoystick(pad);
        pad = NULL;
        running = false;
    }
    if (!pad && on && now >= retry) {
        int count = 0;
        SDL_JoystickID *ids = SDL_GetJoysticks(&count);
        for (int i = 0; ids && i < count; ++i) {
            SDL_Joystick *candidate = SDL_OpenJoystick(ids[i]);
            if (!candidate) continue;
            if (SDL_GetBooleanProperty(SDL_GetJoystickProperties(candidate),
                                       SDL_PROP_JOYSTICK_CAP_RUMBLE_BOOLEAN, false)) {
                pad = candidate;
                rlog("Ally rumble output: %s", SDL_GetJoystickName(pad));
                break;
            }
            SDL_CloseJoystick(candidate);
        }
        SDL_free(ids);
        retry = now + 2000;
        if (!pad) rlog_once("irc-no-rumble", "Ally rumble: no capable SDL joystick");
    }
    if (!pad || (running && on && now - last < 25)) return;
    if (!SDL_RumbleJoystick(pad, low, high, on ? PULSE_MS : 0)) {
        rlog_once("irc-rumble-error", "Ally rumble: %s", SDL_GetError());
        SDL_CloseJoystick(pad);
        pad = NULL;
        retry = now + 2000;
        running = false;
        return;
    }
    running = on;
    last = now;
}

void ally_rumble(int racing)
{
    static int enabled = -1, trace;
    static bool active, was_airborne;
    static unsigned tick, previous_speed, previous_hit, peak;
    static Uint64 changed, hit_until, next_log;
    if (enabled < 0) {
        const char *opt = getenv("IRC_RUMBLE");
        enabled = !opt || strcmp(opt, "0") != 0;
        trace = getenv("IRC_RUMBLE_TRACE") != NULL;
    }
    if (!enabled) return;

    /* 41A613 player controls, 41D13D pause request, 41B10D pause/countdown,
     * 41B128 physics clock. Ignore replays and leave native FFB alone. */
    Uint64 now = SDL_GetTicks();
    unsigned frame = rd32(PHYSICS_TICK);
    if (!racing || SDL_GetKeyboardFocus() != platform_window() ||
        !rd32(0x502e08) || rd32(0x502dfc) || rd32(0x4eb898) ||
        rd32(0x4eb880) || rd32(0x4eb888) || rd32(0x4eb8e4) ||
        !rd32(CAR + 0x5c) || (rd32(CAR + 0x68) & 1) ||
        rd32(0x492c08) == UINT32_MAX) {
        if (active && trace) rlog("Ally rumble: race inactive");
        active = false;
        motors(0, 0);
        return;
    }

    unsigned speed = magnitude(rd32(CAR + 0x2e4));
    unsigned hit = limit(rd32(CAR + 0x330), 3);
    bool airborne = rd32(CAR + 0x2dc) != 0;
    if (!active || frame < tick || now - changed > 120) {
        active = true;
        changed = now;
        tick = frame;
        previous_speed = speed;
        was_airborne = airborne;
        previous_hit = hit;
        hit_until = 0;
        motors(0, 0);
        return;
    }
    if (frame == tick) {
        if (now - changed >= 60) motors(0, 0);
        return;
    }

    /* Effect 2 (410117, 4101CA): landing and collision severity.
     * 419742 consumes the hit on the next tick. A sharp speed loss or a
     * CRASH1..6 event (44B749) can survive a missed one-tick collision. */
    unsigned event = rd32(CAR + 0x6c);
    unsigned force = hit > previous_hit ? hit : 0;
    if (was_airborne && !airborne) force = 3;
    if (!force && ((event >= 0x22 && event <= 0x27) ||
                   (frame - tick <= 3 && previous_speed > speed &&
                    previous_speed - speed > 0x20000)))
        force = 1;
    if (force && (now >= hit_until || force > peak)) {
        peak = force;
        hit_until = now + 160;
    }
    previous_hit = hit;
    previous_speed = speed;
    was_airborne = airborne;
    changed = now;
    tick = frame;

    /* Effect 1: RAL's surface mapping and speed interpolation (410027,
     * 411A3A). Translate the wheel amplitude to the two handheld motors.
     * 44BD7C computes tyre slip in 0..64 independently of speaker volume. */
    unsigned terrain = rd32(CAR + 0xdc);
    unsigned slip = limit(rd32(CAR + 0x84), 64);
    unsigned low = 0, high = 0;
    if (!airborne && speed >= 0x8000 && terrain < 13) {
        unsigned type = rd32(0x49193c + terrain * 4);
        if (type < 10) {
            unsigned table = 0x492b44 + type * 16;
            unsigned a = limit(rd32(table), 256), b = limit(rd32(table + 8), 256);
            unsigned t = limit(speed >> 10, 256);
            unsigned road = (a * (256 - t) + b * t) >> 8;
            low = 2300 + 55 * road + limit(speed >> 9, 3500);
            high = 30 * road;
        }
        if (slip > 5) high += (slip - 5) * 520;
    }
    if (now < hit_until) {
        unsigned pulse = (unsigned)(hit_until - now) * peak;
        low += pulse * 106;
        high += pulse * 65;
    }
    low = limit(low, 65535);
    high = limit(high, 65535);
    if (trace && (force || now >= next_log)) {
        rlog("Ally rumble: tick=%u speed=%u terrain=%u slip=%u hit=%u low=%u high=%u",
             frame, speed, terrain, slip, force, low, high);
        next_log = now + 1000;
    }
    motors(low, high);
}
