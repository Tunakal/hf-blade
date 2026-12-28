// Blood stains stay on the floor. A stain is an ordinary particle effect: after 2.5 s (150 frames) the class-0 update multiplies its alpha by
// 0.9 per frame, and below 0.01 it is deleted. Nothing else ends it: no parent, no timer, and the effect pool holds 10,000. The last
// g_keepStains stains skip that fade; when a new one needs the place, the oldest fades out as in the game. See docs/RESEARCH.md section 60.
// Runs on the game's effect worker threads, so the list is a ring of aligned 32-bit words without a lock. A half-written slot can only
// cost its old owner, which has just lost the place anyway.
static const uintptr_t VA_STAIN_FADE = 0x00F0B0A8;   // CALL 0x00EF9D70: thiscall (ECX = effect, one argument), EAX = 0: delete it
static const uintptr_t VA_STAIN_FADE_FN = 0x00EF9D70;
static const uint8_t kStainFadeOrig[] = { 0xE8, 0xC3, 0xEC, 0xFE, 0xFF };
static const int kStainLayers = 3;                   // one splash is up to three effects on top of each other
static const int kStainMax = 300;                    // splashes

typedef int (__fastcall* StainFadeFn)(uint8_t* eff, void*, void* arg);
struct StainSlot { volatile LONG eff, serial; };
static StainSlot g_stains[kStainMax * kStainLayers];
static volatile LONG g_stainNext = 0;
static int g_stainSlots = 0;                         // 0 = off
static StainFadeFn g_stainFadeOrig = nullptr;

static bool IsFloorStain(const uint8_t* eff)
{
    if (*reinterpret_cast<const uint32_t*>(eff + 0x60) != 0) return false;   // package 0: effects shared by the whole game
    if (*reinterpret_cast<const uint32_t*>(eff + 0x3C) & 0x800000) return false;   // the game clears these in groups (layer 2 of effect 94): kept, they would pop away
    switch (*reinterpret_cast<const uint32_t*>(eff + 0x68))                  // effect number in the package
    {
    case 94: case 97: case 98: case 99: case 325: case 327: return true;   // flat on the ground, neither move nor grow
    }
    return false;
}

static bool KeepStain(const uint8_t* eff)
{
    const LONG self = static_cast<LONG>(reinterpret_cast<uintptr_t>(eff));
    const LONG serial = *reinterpret_cast<const LONG*>(eff + 0x398);         // spawn number: an effect's memory is used again
    for (int i = 0; i < g_stainSlots; ++i)
        if (g_stains[i].eff == self && g_stains[i].serial == serial) return true;
    if (!(*reinterpret_cast<const float*>(eff + 0x118) < 5.0f)) return false;   // age in 60 Hz frames: an old one that lost its place
    StainSlot& s = g_stains[static_cast<ULONG>(InterlockedIncrement(&g_stainNext) - 1) % static_cast<ULONG>(g_stainSlots)];
    s.eff = 0;
    s.serial = serial;
    s.eff = self;
    return true;
}

static int __fastcall StainFadeHook(uint8_t* eff, void* edx, void* arg)
{
    if (IsFloorStain(eff) && KeepStain(eff)) return 1;
    return g_stainFadeOrig(eff, edx, arg);
}

static void InstallBloodStains(const char* ini)
{
    int n = GetPrivateProfileIntA("Debris", "KeepBloodStains", cfg::kKeepBloodStains, ini);
    n = n < 0 ? 0 : n > kStainMax ? kStainMax : n;
    if (!n) { Log("Blood stains: unchanged (KeepBloodStains=0)."); return; }
    if (!Matches("StainFade", VA_STAIN_FADE, kStainFadeOrig, sizeof kStainFadeOrig)) { Log("Blood stains: signature does not match. Not applied."); return; }
    g_stainFadeOrig = reinterpret_cast<StainFadeFn>(At<uint8_t>(VA_STAIN_FADE_FN));
    g_stainSlots = n * kStainLayers;
    WriteCall(VA_STAIN_FADE, &StainFadeHook, sizeof kStainFadeOrig);
    Log("Blood stains: the last %d stay on the floor.", n);
}
