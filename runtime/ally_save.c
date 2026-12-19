/* IRC 4.81 (English), Ally host. All callbacks run on the guest menu thread.
   R4SG supports Simulation alone. Store the race tables needed by CH/AR too.
   No process pointers, return addresses, or device state are serialized. */
#include "cpu.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

extern void rlog(const char *, ...);
extern bool vfs_resolve(const char *, char *, size_t, bool);

enum { BEFORE_RACE = 1, AFTER_STAGE = 2, FINISHED = 3 };
typedef struct {
    uint32_t signature, version, sequence, phase;
    uint32_t stage, first, last, count, seed, length;
    uint8_t mode, level, players, music, flags[3], laps;
    uint8_t cars[8][0x90], standings[190][40], stage_table[190][40];
    uint8_t points[32], grid[96], weather[90];
    uint8_t settings[0x12], options[2], reserved[4];
    uint32_t crc;
} RallySave;

static RallySave latest;
static bool initialized, restoring, race_started;
static int newest = -1;

static bool enabled(const char *key)
{
    const char *s = getenv(key);
    return s && s[0] && strcmp(s,"0") != 0;
}

static uint32_t checksum(const RallySave *s)
{
    const uint8_t *p = (const uint8_t *)s;
    uint32_t v = ~0u;
    for (size_t i=0; i<offsetof(RallySave,crc); ++i) {
        v ^= p[i];
        for (int j=0; j<8; ++j) v = (v>>1) ^ ((v&1u) ? 0xedb88320u : 0u);
    }
    return ~v;
}

/* Stock CHxx and ARxx have 4,6,8,12 stages. SI00 has 30. Custom packs
   can change between sessions and must never resume against a stock course. */
static bool valid(const RallySave *s)
{
    static const unsigned stages[] = {4,6,8,12};
    if (s->signature != 0x31435249u || s->version != 0x04810001u ||
        s->crc != checksum(s) || s->phase < BEFORE_RACE || s->phase > FINISHED)
        return false;
    if (s->phase == FINISHED) return true;
    if (s->mode > 2 || (s->mode != 2 && s->level >= 4) ||
        s->players < 1 || s->players > 2 || s->first ||
        s->last != (s->mode == 2 ? 30u : stages[s->level])-1 ||
        s->stage > s->last || (s->phase == AFTER_STAGE && s->stage == s->last) ||
        s->count != (s->mode == 0 ? 8u : s->mode == 2 ? 190u : s->players) ||
        s->laps < 1 || s->laps > 99 || s->flags[2])
        return false;
    for (int i=0; i<s->players; ++i)
        if (s->cars[i][0x22] >= 9) return false;
    for (unsigned i=0; i<s->count; ++i) {
        const uint8_t *r = s->standings[i];
        if (r[0x21] >= 9 || r[0x23] < 1 || r[0x23] > 4) return false;
    }
    return true;
}

static bool filename(int slot, char *path)
{
    return vfs_resolve(slot ? "SAVEDATA\\IRC481-B.aut" : "SAVEDATA\\IRC481-A.aut",
                       path, 1200, true);
}


/* Quick Rally is explicitly skipped by the stock time-trial table (40B242).
   Its results screen supplies elapsed hundredths at 40A881. Keep these
   personal bests separate from the game's ranked modes. */
static struct {unsigned time,car;} quick[15];
static int quick_seen;
static void read_quick(void) {
    char path[1200];unsigned i,t,c,n=0;
    if(!vfs_resolve("SAVEDATA\\QuickRally.csv",path,sizeof path,true))return;
    FILE *f=fopen(path,"r");
    if(!f)return;
    char row[96];
    while(fgets(row,sizeof row,f)){
        if(sscanf(row,"%u,%u,%u",&i,&t,&c)==3 && i<15 && t>0 && t<360000 && c<9){
            quick[i].time=t;quick[i].car=c;n++;
        }
    }
    fclose(f);
    rlog("autoload: %u Quick Rally personal bests",n);
}
void ally_quick_result(void) {
    if(quick_seen || enabled("IRC_NO_AUTOSAVE") || rd8(0x457b78)!=5 ||
        rd8(0x4576b2) || rd8(0x494221) || rd8(0x463fbc))return;
    unsigned level=rd8(0x463fbd), course=rd8(0x463fbe);
    unsigned car=rd8(0x4576fa),t=rd32(0x45771c);
    if(level>=5 || course>=3 || car>=9 || !t || t>=360000)return;
    unsigned idx=level*3+course;
    quick_seen=1;
    if(quick[idx].time && t>=quick[idx].time)return;
    char path[1200],tmp[1220];
    if(!vfs_resolve("SAVEDATA\\QuickRally.csv",path,sizeof path,true))return;
    snprintf(tmp,sizeof tmp,"%s.tmp",path);
    FILE *f=fopen(tmp,"w");
    if(!f)return;
    fprintf(f,"course,time_centiseconds,car\n");
    for(unsigned i=0;i<15;i++)
        if(i==idx || quick[i].time)fprintf(f,"%u,%u,%u\n",i,i==idx?t:quick[i].time,i==idx?car:quick[i].car);
    bool ok=!ferror(f)&&!fflush(f)&&!fsync(fileno(f));
    if(fclose(f)||!ok||rename(tmp,path)){remove(tmp);rlog("autosave: Quick Rally write failed");return;}
    quick[idx].time=t;quick[idx].car=car;
    rlog("autosave: Quick Rally course %u car %u best %u",idx,car,t);
}


static void initialize(void)
{
    if (initialized) return;
    initialized=true;
    read_quick();
    for (int slot=0;slot<2;slot++) {
        char path[1200];
        if (!filename(slot,path)) continue;
        FILE *f=fopen(path,"rb");
        if (!f) continue;
        RallySave s;
        bool ok=fread(&s,1,sizeof s,f)==sizeof s && fgetc(f)==EOF && !ferror(f);
        fclose(f);
        if (!ok || !valid(&s)) {
            rlog("autosave: ignored malformed checkpoint %s",path);
            continue;
        }
        if (newest<0 || (int32_t)(s.sequence-latest.sequence)>0) {
            newest=slot;
            latest=s;
        }
    }
}

static void store_save(RallySave *s)
{
    initialize();
    s->signature=0x31435249u;
    s->version=0x04810001u;
    s->sequence=latest.sequence+1;
    s->crc=checksum(s);
    if (!valid(s)) {
        rlog("autosave: unstable stage, keeping prior checkpoint (mode=%u level=%u stage=%u end=%u count=%u)",
             s->mode,s->level,s->stage,s->last,s->count);
        return;
    }
    int slot=newest==0 ? 1 : 0;
    char path[1200],tmp[1210];
    if (!filename(slot,path)) return;
    snprintf(tmp,sizeof tmp,"%s.tmp",path);
    FILE *f=fopen(tmp,"wb");
    if (!f) { rlog("autosave: cannot write %s",tmp); return; }
    bool ok=fwrite(s,1,sizeof *s,f)==sizeof *s && fflush(f)==0;
#ifdef _WIN32
    if (ok) ok=_commit(_fileno(f))==0;
#else
    if (ok) ok=fsync(fileno(f))==0;
#endif
    if (fclose(f)) ok=false;
#ifdef _WIN32
    if (ok) ok=MoveFileExA(tmp,path,MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)!=0;
#else
    if (ok) ok=rename(tmp,path)==0;
#endif
    if (!ok) { remove(tmp); rlog("autosave: write failed %s",path); return; }
    latest=*s;
    newest=slot;
    rlog("autosave: mode=%u level=%u stage=%u phase=%u car=%u sequence=%u",
         s->mode,s->level,s->stage,s->phase,s->cars[0][0x22],s->sequence);
}

/* The regular race path is 401E24. Replays, demos and editor previews do
   not enter it. Write IRC.CFG through the game's normal writer at this point. */
int ally_save_race(int results)
{
    if (enabled("IRC_NO_AUTOSAVE") || rd8(0x494221) || rd32(0x4ea5f8) ||
        rd32(0x4ea5fc) || rd8(0x475109)==0xff) return 0;
    if (results && !race_started) return 0;
    if(!results){initialize();quick_seen=0;}
    race_started=!results;
    return 1;
}

void ally_save_checkpoint(int results, int eliminated)
{
    unsigned mode=rd8(0x457b78);
    rlog("autosave: native preferences %s mode=%u course=%u/%u car=%u",
         results?"results":"race",mode,rd8(0x463fbd),rd8(0x463fbe),rd8(0x4576fa));
    if (mode>2 || (mode<2 && rd8(0x457b79)>=4) || rd8(0x4576b2)) return;
    RallySave s={0};
    s.phase=results ? AFTER_STAGE : BEFORE_RACE;
    s.mode=mode;
    s.level=rd8(0x457b79);
    s.players=rd8(0x4576a8);
    s.music=rd8(0x45dd65);
    s.laps=rd8(0x463fc0);
    s.stage=rd32(0x463fd4);
    s.first=rd32(0x463fd8);
    s.last=rd32(0x463fdc);
    s.count=rd32(0x46bbd8);
    s.seed=rd32(0x5067b4);
    s.length=rd32(0x4640bb);
    if (results && (eliminated || rd8(0x4576b1) || s.stage>=s.last)) s.phase=FINISHED;
#define FETCH(field,addr) memcpy(s.field,gptr(addr),sizeof s.field)
    FETCH(flags,0x4576b0);
    FETCH(cars,0x4576d8);
    FETCH(standings,0x46f174);
    FETCH(stage_table,0x46d3c4);
    FETCH(points,0x50698e);
    FETCH(grid,0x50718a);
    FETCH(weather,0x5067f4);
    FETCH(settings,0x457b76);
    FETCH(options,0x457b60);
#undef FETCH
    store_save(&s);
}

/* Consume a pending resume only once, so retiring to Main Menu works. */
int ally_save_resume(void)
{
    static bool tried;
    if (tried || enabled("IRC_NO_AUTOLOAD") || rd8(0x494221)) return 0;
    tried=true;
    initialize();
    if (newest<0 || latest.phase==FINISHED) return 0;
    const RallySave *s=&latest;
    if (s->settings[2]!=s->mode || s->settings[3]!=s->level) return 0;
    restoring=true;
    wr8(0x4576a8,s->players);
    wr32(0x4576ac,s->players);
    wr8(0x45dd65,s->music);
    wr8(0x463fc0,s->laps);
    wr32(0x463fd4,s->stage);
    wr32(0x463fd8,s->first);
    wr32(0x463fdc,s->last);
    wr32(0x46bbd8,s->count);
    wr32(0x5067b4,s->seed);
    wr32(0x4640bb,s->length);
#define RESTORE(field,addr) memcpy(gptr(addr),s->field,sizeof s->field)
    RESTORE(flags,0x4576b0);
    RESTORE(cars,0x4576d8);
    RESTORE(standings,0x46f174);
    RESTORE(stage_table,0x46d3c4);
    RESTORE(points,0x50698e);
    RESTORE(grid,0x50718a);
    RESTORE(weather,0x5067f4);
    RESTORE(settings,0x457b76);
    RESTORE(options,0x457b60);
#undef RESTORE
    rlog("autoload: mode=%u level=%u stage=%u phase=%u car=%u sequence=%u",
         s->mode,s->level,s->stage+(s->phase==AFTER_STAGE),s->phase,s->cars[0][0x22],s->sequence);
    return (int)s->phase;
}

void ally_save_level(uint32_t *path, uint32_t *index)
{
    if (!restoring || latest.mode==2) return;
    *path=latest.mode ? 0x4638b3u : 0x4638c9u;
    *index=latest.level;
}

void ally_save_resumed(void)
{
    restoring=false;
}
