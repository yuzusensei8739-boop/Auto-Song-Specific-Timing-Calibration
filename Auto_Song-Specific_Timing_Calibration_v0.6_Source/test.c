#include "auto_timing.c"
#include <assert.h>
#include <string.h>

static int id = 11171;
static int offsets[2];
static unsigned writes;
static unsigned char data[2][0x11a0], mock_playback[0x2d241 + 0x100];
static unsigned char options[32];
static unsigned char *Options(void) { memcpy(options+12,&id,4); return options; }
static unsigned char No(void) { return 0; }
static void *Table(void) { return data; }
static void *Entry(void *table,int song) {
    (void)table;
    int index = song - 11171;
    if (index < 0 || index > 1) return 0;
    int16_t offset=offsets[index];
    memcpy(data[index]+0x118e, &offset, 2);
    return data[index];
}
static void Set(void *entry,int value) {
    offsets[entry==data[1]]=value;
    ++writes;
}
static void TrackClock(void *clock,float time) {
    (void)clock;
    memcpy(mock_playback+0x2d33c,&time,4);
    ObserveFrame(id,mock_playback);
}
static int Judge(void *state,unsigned char *target,unsigned taps,unsigned held) {
    (void)state; (void)target; (void)taps; (void)held;
    return 0;
}

static void Sample(void *clock, float now, float seconds)
{
    _Alignas(8) unsigned char target[0x4ba]={0};
    unsigned short mask=0x40;
    memcpy(target+0x18,&seconds,4);
    memcpy(target+0x4b8,&mask,2);
    TrackClock(clock,now);
    MeasureHit(0,target,0x40,0);
}

int main(void)
{
    playback=mock_playback; game_options=Options; calibrating=No;
    judge=Judge; song_table=Table;
    find_song=Entry; get_or_create_song=Entry; set_offset=Set;
    for (int i=0; i<40; ++i) Sample((void *)1,3+i*.5f,i%4 ? .024f : -.052f);
    assert(writes==0);
    TrackClock((void *)1,0);
    assert(writes==1 && offsets[0]==24 && offsets[1]==0);
    for (int i=0; i<40; ++i) Sample((void *)1,3+i*.5f,-.012f);
    TrackClock((void *)1,0);
    assert(writes==2 && offsets[0]==12);
    for (int i=0; i<40; ++i) Sample((void *)1,3+i*.5f,.002f);
    TrackClock((void *)1,0);
    assert(writes==2 && offsets[0]==12);
    for (int i=0; i<10; ++i) Sample((void *)1,3+i*2.f,.040f);
    TrackClock((void *)1,0);
    assert(writes==2 && offsets[0]==12);
    id=11172;
    for (int i=0; i<40; ++i) Sample((void *)1,3+i*.5f,-.032f);
    id=11171;
    TrackClock((void *)1,0);
    assert(writes==2);
    id=11172;
    TrackClock((void *)1,0);
    assert(writes==3 && offsets[0]==12 && offsets[1]==-32);
}
