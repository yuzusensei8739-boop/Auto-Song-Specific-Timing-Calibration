#include <stdint.h>
#include <stddef.h>

void *GetModuleHandleW(const uint16_t *);
void *VirtualAlloc(void *, size_t, unsigned, unsigned);
int VirtualFree(void *, size_t, unsigned);
int VirtualProtect(void *, size_t, unsigned, unsigned *);
int FlushInstructionCache(void *, const void *, size_t);
int MessageBoxA(void *, const char *, const char *, unsigned);

enum { MinSamples = 30, SampleLimitMs = 65, MinSpanSeconds = 12,
       MaxAdjustmentMs = 50, AdjustmentDeadbandMs = 2, SongCapacity = 256 };
typedef struct {
    int id;
    int baseline;
    int recommended;
    unsigned ready;
} Song;
static Song songs[SongCapacity];
static unsigned song_count;
static Song *active;
static void *active_clock;
static float previous_time, first_sample_time, last_sample_time;
static unsigned histogram[2 * SampleLimitMs + 1], sample_count;
static const unsigned char *playback;
static unsigned char *(*game_options)(void);
static unsigned char (*calibrating)(void);
static void *(*song_table)(void);
static void *(*find_song)(void *, int);
static void *(*get_or_create_song)(void *, int);
static void (*set_offset)(void *, int);
static int (*judge)(void *, unsigned char *, unsigned, unsigned);

static Song *SongFor(int id)
{
    for (unsigned i = 0; i < song_count; ++i)
        if (songs[i].id == id) return &songs[i];
    if (song_count == SongCapacity) return 0;
    Song *song = &songs[song_count++];
    song->id = id;
    return song;
}

static int OffsetFor(int id)
{
    const unsigned char *entry = find_song(song_table(), id);
    return entry ? *(const int16_t *)(entry + 0x118e) : 0;
}

static int Clamp(int value, int bound)
{
    if (value < -bound) return -bound;
    return value > bound ? bound : value;
}

static int Median(void)
{
    unsigned seen = 0;
    int first = 0;
    for (unsigned i = 0; i < sizeof(histogram) / sizeof(*histogram); ++i) {
        unsigned previous = seen;
        seen += histogram[i];
        if (previous <= (sample_count - 1) / 2 && seen > (sample_count - 1) / 2)
            first = (int)i - SampleLimitMs;
        if (seen > sample_count / 2) return (first + (int)i - SampleLimitMs) / 2;
    }
    return 0;
}

static void FinishRun(void)
{
    if (!active || active->ready || sample_count < MinSamples
        || last_sample_time - first_sample_time < MinSpanSeconds
        || OffsetFor(active->id) != active->baseline) return;
    // Judgment time is seconds remaining. The scheduler subtracts the
    // positive native offset from the target time, advancing an early hit.
    int correction = Median();
    if (correction >= -AdjustmentDeadbandMs && correction <= AdjustmentDeadbandMs) return;
    active->recommended = Clamp(active->baseline + Clamp(correction, MaxAdjustmentMs), 150);
    active->ready = active->recommended != active->baseline;
}

static void StartRun(int id, void *clock, float now)
{
    FinishRun();
    active = SongFor(id);
    active_clock = clock;
    previous_time = now;
    sample_count = 0;
    for (unsigned i = 0; i < sizeof(histogram) / sizeof(*histogram); ++i)
        histogram[i] = 0;
    if (!active) return;
    int current = OffsetFor(id);
    if (active->ready && current == active->baseline) {
        void *entry = get_or_create_song(song_table(), id);
        if (entry) set_offset(entry, active->recommended);
        current = OffsetFor(id);
    }
    active->ready = 0;
    active->baseline = current;
}

void ObserveFrame(int id, const unsigned char *play)
{
    float now = *(const float *)(play + 0x2d33c);
    if (id > 0 && id < 100000 && now >= -20 && now < 3600) {
        if (!active || active->id != id || active_clock != play || now < previous_time - 2.0f)
            StartRun(id, (void *)play, now);
        previous_time = now;
    }

}

void OnFrame(void)
{
    // Wait for a verified rhythm hit before observing transitions.
    if (!active || !playback || !playback[0x2d240] || calibrating()) return;
    int id = *(const int *)(game_options() + 0x0c);
    if (id == active->id) ObserveFrame(id, playback);
}

static int MeasureHit(void *state, unsigned char *target, unsigned taps, unsigned held)
{
    int result = judge(state, target, taps, held);
    if (!target || !taps || calibrating()) return result;
    ObserveFrame(*(const int *)(game_options() + 0x0c), playback);
    if (!active || active->ready || (result != 0 && result != 1)
        || previous_time < 2.0f || sample_count >= 16000) return result;
    unsigned type = *(const unsigned *)(target + 0x14);
    unsigned pressed = taps & 0x3fcu;
    unsigned expected = *(const uint16_t *)(target + 0x4b8) & 0x3c0u;
    // The game accepts paired face-button and directional inputs. Use its
    // successful judgment, and enforce one logical button when known.
    unsigned high = pressed & 0x3c0u;
    if (type > 3 || !pressed || (high && (high != expected || (high & (high - 1)))))
        return result;
    float ms = *(const float *)(target + 0x18) * 1000.0f;
    if (ms >= -SampleLimitMs && ms <= SampleLimitMs) {
        int bucket = (int)(ms + (ms >= 0 ? 0.5f : -0.5f)) + SampleLimitMs;
        if (sample_count++ == 0) first_sample_time = previous_time;
        last_sample_time = previous_time;
        ++histogram[bucket];
    }
    return result;
}

typedef struct {
    unsigned rva;
    unsigned target;
    uintptr_t hook;
    unsigned protection;
} CallSite;

static void MakeRelay(unsigned char *relay, uintptr_t hook)
{
    relay[0] = 0xff;
    relay[1] = 0x25;
    for (unsigned i = 2; i < 6; ++i) relay[i] = 0;
    for (unsigned i = 0; i < 8; ++i) relay[6 + i] = (unsigned char)(hook >> (8 * i));
}

static int Install(unsigned char *base)
{
    if (!base) return 0;
    unsigned pe = *(unsigned *)(base + 0x3c);
    if (*(unsigned *)(base + pe + 0x50) <= 0x12ef66c) return 0;
    CallSite sites[] = {
        {0x26c5ee, 0x26d2e0, (uintptr_t)MeasureHit, 0}
    };
    for (unsigned i = 0; i < 1; ++i) {
        unsigned char *call = base + sites[i].rva;
        if (*call != 0xe8 || *(int32_t *)(call + 1) != (int32_t)(sites[i].target - sites[i].rva - 5))
            return 0;
    }
    judge = (void *)(base + 0x26d2e0);
    game_options = (void *)(base + 0x27dd90);
    calibrating = (void *)(base + 0x2b8080);
    playback = base + 0x12c2330;
    song_table = (void *)(base + 0x1d6510);
    find_song = (void *)(base + 0x1d5d50);
    get_or_create_song = (void *)(base + 0x1d5ba0);
    set_offset = (void *)(base + 0x1d9e40);

    unsigned char *relay = 0;
    uintptr_t start = ((uintptr_t)base & ~(uintptr_t)0xffff) + 0x24000000;
    for (uintptr_t address = start; !relay && address < start + 0x10000000; address += 0x10000)
        relay = VirtualAlloc((void *)address, 4096, 0x3000, 4);
    if (!relay) return 0;
    for (unsigned i = 0; i < 1; ++i) MakeRelay(relay + 16 * i, sites[i].hook);
    unsigned ignored;
    if (!VirtualProtect(relay, 4096, 0x20, &ignored)
        || !FlushInstructionCache((void *)(uintptr_t)-1, relay, 32)) {
        VirtualFree(relay, 0, 0x8000);
        return 0;
    }
    unsigned prepared = 0;
    for (; prepared < 1; ++prepared)
        if (!VirtualProtect(base + sites[prepared].rva + 1, 4, 0x40, &sites[prepared].protection))
            break;
    if (prepared == 1) {
        for (unsigned i = 0; i < 1; ++i) {
            unsigned char *operand = base + sites[i].rva + 1;
            *(int32_t *)operand = (int32_t)((uintptr_t)(relay + i * 16) - (uintptr_t)(operand + 4));
            FlushInstructionCache((void *)(uintptr_t)-1, operand, 4);
        }
    } else {
        VirtualFree(relay, 0, 0x8000);
    }
    for (unsigned i = 0; i < prepared; ++i)
        VirtualProtect(base + sites[i].rva + 1, 4, sites[i].protection, &ignored);
    return prepared == 1;
}

void Init(void)
{
    if (!Install(GetModuleHandleW(0)))
        MessageBoxA(0, "Auto Timing could not initialize for this game build or another mod is using the same hook.", "DIVA Auto Timing", 0x30);
}
