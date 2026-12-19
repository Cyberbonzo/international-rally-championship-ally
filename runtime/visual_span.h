/* English 4.81. Stable multiscale grain, in the original texture's UVs.
   It travels with the ground. No time-dependent dither or camera overlay. */
extern int rally_visual;
static int8_t sand[256][256];
static void visual_prepare(void){
    uint32_t x=0x1b4a2d83;
    for(int j=0;j<256;j++)for(int i=0;i<256;i++){
        x^=x<<13; x^=x>>17; x^=x<<5;
        sand[j][i]=(int8_t)((int)(x>>27)-16);
    }
}
static inline uint32_t surface_grain(uint32_t t,int u,int v,int amount){
    int fine=sand[(v>>4)&255][(u>>4)&255];
    int mid=sand[(v>>6)&255][(u>>6)&255];
    int b=t&255,g=(t>>8)&255,r=(t>>16)&255;
    int gain=(g<40?g:40);
    int n=((fine*3+mid*2)*amount*gain)>>16;
    r+=n;g+=n;b+=n;
    return ((r<0?0:r>255?255:r)<<16)|((g<0?0:g>255?255:g)<<8)|(b<0?0:b>255?255:b);
}
