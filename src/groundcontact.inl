// Staying on the ground above 60 fps ([Fixes] GroundFix). See docs/RESEARCH.md section 45.
// Running over uneven ground, Raiden lifted off, fell and landed again and again at high frame rates. Three things of the
// normal run (actions 0, 2, 3) counted rendered frames; the ninja run uses none of them.

// 1. Character proxy (0x008E9360, once per physics step): steps without support (+0x124; a fall starts above 20) and steps on
//    something that is not ground (+0x120). "ADD [ESI+off], EDI" with EDI = 1; the flags are not used, EAX is.
// This may run in a physics job: it only reads g_ticksSlow.
#define HFB_PROXY_COUNT(name, off) \
    extern "C" __declspec(naked) void name() { __asm { \
        __asm push eax \
        __asm mov  eax, dword ptr [g_ticksSlow] \
        __asm add  dword ptr [esi + off], eax \
        __asm pop  eax \
        __asm ret } }
HFB_PROXY_COUNT(ProxyCount124, 0x124)
HFB_PROXY_COUNT(ProxyCount120, 0x120)

// 2. The push that holds him on a slope. On the ground vy is set to 0 and the move of the frame is written anew every frame, so the
//    gravity of the physics step, g * dt^2, never adds up: it is a speed of g * dt, a quarter at 240 fps. This adds what is missing
//    to g / 3600 per 60 Hz tick. Only while grounded (+0x8A0): jumps were measured with the game's own gravity (section 25).
// CALL 0x008E0C00 at 0x00B7B0D6: ECX = proxy (+0xF4 gravity, +0x104 gravity off), ESI = player, [ESP+4] = move, x87 stack empty, EAX free.
extern "C" {
    float g_tickSquared = 1.0f / 3600.0f;
    uintptr_t g_proxySetMove = 0;
}
extern "C" __declspec(naked) void SlopePushHook()
{
    __asm {
        cmp   dword ptr [g_camScale], 0x3F800000   // 60 fps: nothing to add
        je    go
        cmp   dword ptr [esi + 0x8A0], 0
        je    go
        cmp   dword ptr [ecx + 0x104], 0
        jne   go
        mov   eax, dword ptr [esp + 4]
        fld1
        fdiv  dword ptr [g_camScale]
        fld1
        fsubp st(1), st(0)
        fmul  dword ptr [esi + 0x910]              // step of the player, with slow motion
        fmul  dword ptr [esi + 0x910]
        fmul  dword ptr [ecx + 0xF4]
        fmul  dword ptr [g_tickSquared]
        fadd  dword ptr [eax + 4]
        fstp  dword ptr [eax + 4]
    go:
        jmp   dword ptr [g_proxySetMove]
    }
}

// 3. The look-ahead that clears the counter (0x00B86EA0) reaches as far as the last move: that of one 60 Hz tick, not of one frame.
// "FLD [EAX+4]; FADDP ST(2), ST"
extern "C" __declspec(naked) void GroundReachHook()
{
    __asm {
        fld   dword ptr [eax + 4]
        fdiv  dword ptr [g_camScale]
        faddp st(2), st(0)
        ret
    }
}

// 4. Free-run fall and dive roll over an edge: the speed carried along is multiplied by a parameter (0.8) per frame. "FLD [EAX+0x164]"
extern "C" __declspec(naked) void FreeRunKeepHook()
{
    __asm {
        fld   dword ptr [eax + 0x164]
        jmp   FadePow
    }
}

// 5. Running down. Twice per frame the character is put on the ground below him: by up to 0.2 m on surfaces with a flag (actions 2, 3 and the
//    ninja run 0x47), and in the ninja run (+0xBF0) by up to 0.5 m just before the physics step, which then goes down as far again. On a steep
//    rock a 60 fps step needs more than that, a gap stays open and the run turns into a fall (part 6).
//    The short steps of a high frame rate never needed so much: he stuck to the rock and shot down (measured 76 m/s).
//    Now the way down of both within the last 1/60 s counts against each limit, and after a miss the next try is 1/60 s later, as at 60 fps.
//    A step down is still taken in one frame.
static const uint32_t SNAP_RING = 64;                           // frames kept, more than one 60 Hz tick at any frame rate
static struct { float mult, way; } g_snapRing[SNAP_RING];       // per frame: its length in ticks, the way down of both snaps
static volatile uint32_t g_snapFrame = 0;
static uint32_t g_snapRunFrame = 0;                             // last frame with the second snap: the ninja run itself, not a turn or an attack out of it
static double g_snapTime = 0;                                   // in ticks
static struct { bool open; double at, until; } g_snapTry[2];    // per snap: asked, no ground found yet; when; no new try before
static void UpdateGroundSnap()                                  // once per frame
{
    const uint32_t n = g_snapFrame + 1;
    g_snapRing[n % SNAP_RING] = { g_camScale, 0.0f };
    g_snapTime += g_camScale;
    g_snapFrame = n;
}
static float __cdecl SnapReach(const uint8_t* obj, float full, int second)      // full < 0
{
    const float NEAR_GROUND = 0.02f;                            // always allowed: standing on it
    auto& t = g_snapTry[second];
    if (second) g_snapRunFrame = g_snapFrame;
    if (g_camScale >= 1.0f) { t = {}; return full; }
    if (t.open) {                                               // the last try found nothing; without a gap (the physics step has him on the ground) that means nothing
        t.open = false;
        const uint8_t* proxy = *reinterpret_cast<const uint8_t* const*>(obj + 0x764);
        if (proxy && *reinterpret_cast<const int32_t*>(proxy + 0x10) != 2) t.until = t.at + 1.0;
    }
    if (g_snapTime < t.until - 0.01) return -NEAR_GROUND;
    const uint32_t now = g_snapFrame;
    float used = g_snapRing[now % SNAP_RING].way, left = 1.0f - g_camScale;
    for (uint32_t k = 1; k < SNAP_RING && left > 0.0f; ++k) {
        const auto& f = g_snapRing[(now - k) % SNAP_RING];
        if (f.mult <= 0.0f) break;
        used += f.way * (f.mult > left ? left / f.mult : 1.0f);
        left -= f.mult;
    }
    float reach = -full - used;
    const bool rises = *reinterpret_cast<const float*>(obj + 0x54) > *reinterpret_cast<const float*>(obj + 0x904) + 1e-4f;   // y now, y last frame
    if (rises && reach > -full * g_camScale) reach = -full * g_camScale;        // the start of a jump: only the share of this frame
    t.open = true; t.at = g_snapTime;
    return reach > NEAR_GROUND ? -reach : -NEAR_GROUND;
}
static void __cdecl SnapDone(const uint8_t* obj, float y, int second)
{
    const float way = *reinterpret_cast<const float*>(obj + 0x54) - y;
    if (way > 0.0f) g_snapRing[g_snapFrame % SNAP_RING].way += way;
    g_snapTry[second].open = false;
}
// 6. The ninja run turns into a fall when more than 0.5 m are measured below him at the start of a frame, 0.35 of them his own radius. On steep
//    rock the gap that is left grows with the length of the step: 0.19 m at 60 fps, which is a fall, 0.05 m at 200 fps, which never was one.
//    The part of the limit above his radius now shrinks with the length of the step, if the run made that step: a turn on stairs leaves 0.10 m,
//    which the run closes in its first frame. "FLD [EDX+0x160]", the player is in ESI.
static float __cdecl FallLimit(const uint8_t* obj, float limit)
{
    const float step = g_snapRing[(g_snapFrame - 1) % SNAP_RING].mult;         // the frame that made the gap
    if (g_camScale >= 1.0f || step <= 0.0f || step >= 1.0f || g_snapRunFrame != g_snapFrame - 1) return limit;
    float up = *reinterpret_cast<const float*>(obj + 0x41D4);                  // height of the ground's normal
    up = up < 0.0f ? 0.0f : up > 1.0f ? 1.0f : up;
    const float standing = 0.35f + 0.02f * (1.0f - up);                        // what is measured without a gap
    return limit > standing ? standing + (limit - standing) * step : limit;
}
extern "C" __declspec(naked) void FallLimitHook()
{
    __asm {
        pushad
        push  dword ptr [edx + 0x160]
        push  esi
        call  FallLimit
        add   esp, 8
        popad
        ret
    }
}
// 7. Jumps while running down the tower (R-00, action 0x39). There "down" is towards the wall. Two look-aheads wait for it: one stops the fall when the
//    wall is within one 60 fps step (0x00b7ade0, 0.24 m at 0.2 m per tick), the other ends the jump, but it reaches only 0.14 m, because the
//    game forgets to turn its direction to the wall (0x00b86ea0). A 60 fps step of 0.2 m mostly jumps over the first one. At a high frame rate
//    the first one always came first: he then hung 45 mm off the wall, 4 mm too far for the second, for up to 6 s, and no jump was possible.
//    Now the jump also ends when he falls or hangs within those 0.14 m. "TEST EAX,EAX; JE end; PUSH 0" after the game's own answer.
static int __cdecl TowerLanded(const uint8_t* obj)
{
    const float WITHIN = 0.35f + 0.14f;                         // measured height (+0x41E4) with his radius
    return g_camScale < 1.0f && *reinterpret_cast<const int32_t*>(obj + 0x61C) == 3         // the falling part of the jump
        && *reinterpret_cast<const float*>(obj + 0x894) <= 0.0f && *reinterpret_cast<const int32_t*>(obj + 0x41E0)
        && *reinterpret_cast<const float*>(obj + 0x41E4) <= WITHIN;
}
static uintptr_t g_towerLand, g_towerFly;
extern "C" __declspec(naked) void TowerLandHook()
{
    __asm {
        test  eax, eax
        jnz   land
        push  esi
        call  TowerLanded
        add   esp, 4
        test  eax, eax
        jnz   land
        jmp   dword ptr [g_towerFly]
    land:
        push  0
        jmp   dword ptr [g_towerLand]
    }
}
static const uintptr_t VA_TOWER_LAND = 0x00B7FD47;
static const uint8_t TOWER_LAND_ORIG[6] = { 0x85, 0xC0, 0x74, 0x19, 0x6A, 0x00 };
static void InstallTowerLanding()
{
    if (!Matches("TowerLand", VA_TOWER_LAND, TOWER_LAND_ORIG, 6)) { Log("Tower jumps: signature does not match. Not applied."); return; }
    g_towerLand = VA_TOWER_LAND + 6 + g_delta; g_towerFly = VA_TOWER_LAND + 4 + 0x19 + g_delta;
    WriteJmp(VA_TOWER_LAND, reinterpret_cast<const void*>(&TowerLandHook), 6);
    Log("Tower jumps: end at the wall as at 60 fps.");
}
static const uintptr_t VA_FALL_LIMIT = 0x00BDDC68;
static const uint8_t FALL_LIMIT_ORIG[6] = { 0xD9, 0x82, 0x60, 0x01, 0x00, 0x00 };
// FLD [-0.2], [-0.4], [-0.5] or [-0.25]; the character is in ESI (once in EBX). Every register is kept.
#define HFB_SNAP_REACH(name, reg, bits, second) \
    extern "C" __declspec(naked) void name() { __asm { \
        __asm pushad \
        __asm push second \
        __asm push bits \
        __asm push reg \
        __asm call SnapReach \
        __asm add  esp, 12 \
        __asm popad \
        __asm ret } }
HFB_SNAP_REACH(SnapReach20, esi, 0xBE4CCCCD, 0)
HFB_SNAP_REACH(SnapReach40, esi, 0xBECCCCCD, 0)
HFB_SNAP_REACH(SnapReach50, esi, 0xBF000000, 1)
HFB_SNAP_REACH(SnapReach50Sam, ebx, 0xBF000000, 1)
HFB_SNAP_REACH(SnapReach25, esi, 0xBE800000, 1)
// The height of the ground found, in ST0, before the game stores it
#define HFB_SNAP_NOTE(reg, second) \
        __asm pushad \
        __asm push second \
        __asm push ecx \
        __asm fst  dword ptr [esp] \
        __asm push reg \
        __asm call SnapDone \
        __asm add  esp, 12 \
        __asm popad
extern "C" __declspec(naked) void SnapDoneHook()        // "FSTP [ESI+0x54]; MOV [ECX+0x124], EBX (0)": frames without support
{
    __asm {
        HFB_SNAP_NOTE(esi, 0)
        __asm fstp dword ptr [esi + 0x54]
        __asm mov  dword ptr [ecx + 0x124], ebx
        __asm ret
    }
}
extern "C" __declspec(naked) void SnapDoneSamHook()     // "FSTP [ESI+0x54]; MOV [EAX+0x124], 0"
{
    __asm {
        HFB_SNAP_NOTE(esi, 0)
        __asm fstp dword ptr [esi + 0x54]
        __asm mov  dword ptr [eax + 0x124], 0
        __asm ret
    }
}
// "FLD [ESP+at]; FSTP [reg+0x54]" (at + 4 for the return address)
#define HFB_SNAP_DONE2(name, reg, at) \
    extern "C" __declspec(naked) void name() { __asm { \
        __asm fld  dword ptr [esp + at + 4] \
        HFB_SNAP_NOTE(reg, 1) \
        __asm fstp dword ptr [reg + 0x54] \
        __asm ret } }
HFB_SNAP_DONE2(SnapDone50, esi, 0x44)
HFB_SNAP_DONE2(SnapDone50Sam, ebx, 0x54)
HFB_SNAP_DONE2(SnapDone25, esi, 0x14)
static const struct { uintptr_t va, constVa; void (*stub)(); } SNAP_REACH[] = {
    { 0x00C06BFE, 0x0163D300, &SnapReach20 }, { 0x00ABB852, 0x0163D300, &SnapReach20 }, { 0x0085C810, 0x0163DB10, &SnapReach40 },     // Raiden; Sam and Wolf; Sam in one place
    { 0x00BF3097, 0x0163D154, &SnapReach50 }, { 0x0089F06F, 0x0163D154, &SnapReach50Sam },                                             // Raiden, Sam
    { 0x008A190E, 0x01641BA8, &SnapReach25 }, { 0x008D375E, 0x01641BA8, &SnapReach25 },                                                // Wolf
};
static const struct { uintptr_t va; uint8_t len, orig[13]; void (*stub)(); } SNAP_DONE[] = {
    { 0x00C06C51, 9, { 0xD9, 0x5E, 0x54, 0x89, 0x99, 0x24, 0x01, 0x00, 0x00 }, &SnapDoneHook },
    { 0x00ABB8A5, 9, { 0xD9, 0x5E, 0x54, 0x89, 0x99, 0x24, 0x01, 0x00, 0x00 }, &SnapDoneHook },
    { 0x0085C864, 13, { 0xD9, 0x5E, 0x54, 0xC7, 0x80, 0x24, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 }, &SnapDoneSamHook },
    { 0x00BF30E0, 7, { 0xD9, 0x44, 0x24, 0x44, 0xD9, 0x5E, 0x54 }, &SnapDone50 },
    { 0x0089F0B8, 7, { 0xD9, 0x44, 0x24, 0x54, 0xD9, 0x5B, 0x54 }, &SnapDone50Sam },
    { 0x008A1953, 7, { 0xD9, 0x44, 0x24, 0x14, 0xD9, 0x5E, 0x54 }, &SnapDone25 },
    { 0x008D37A3, 7, { 0xD9, 0x44, 0x24, 0x14, 0xD9, 0x5E, 0x54 }, &SnapDone25 },
};
static void InstallGroundSnap()
{
    bool ok = true;
    uint8_t code[_countof(SNAP_REACH)][6];
    for (size_t i = 0; i < _countof(SNAP_REACH); ++i) {
        const uint32_t a = uint32_t(SNAP_REACH[i].constVa + g_delta);
        code[i][0] = 0xD9; code[i][1] = 0x05; memcpy(code[i] + 2, &a, 4);
        ok &= Matches("SnapReach", SNAP_REACH[i].va, code[i], 6);
    }
    for (const auto& s : SNAP_DONE) ok &= Matches("SnapDone", s.va, s.orig, s.len);
    ok &= Matches("FallLimit", VA_FALL_LIMIT, FALL_LIMIT_ORIG, 6);
    if (!ok) { Log("Ground snap: signatures do not match. Not applied."); return; }
    for (const auto& s : SNAP_REACH) WriteCall(s.va, reinterpret_cast<const void*>(s.stub), 6);
    for (const auto& s : SNAP_DONE) WriteCall(s.va, reinterpret_cast<const void*>(s.stub), s.len);
    WriteCall(VA_FALL_LIMIT, reinterpret_cast<const void*>(&FallLimitHook), 6);
    Log("Ground snap: running down steep ground as at 60 fps (%u places).", (unsigned)_countof(SNAP_REACH) + 1);
}

static const uintptr_t VA_PROXY_SET_MOVE = 0x008E0C00;
static const struct { const char* name; uintptr_t va; uint8_t len, orig[6]; void (*stub)(); } GROUND_SITES[] = {
    { "ProxyCount124", 0x008E9A90, 6, { 0x01, 0xBE, 0x24, 0x01, 0x00, 0x00 }, &ProxyCount124 },
    { "ProxyCount120", 0x008E98C7, 6, { 0x01, 0xBE, 0x20, 0x01, 0x00, 0x00 }, &ProxyCount120 },
    { "SlopePush", 0x00B7B0D6, 5, { 0xE8, 0x25, 0x5B, 0xD6, 0xFF }, &SlopePushHook },
    { "GroundReach", 0x00B86EEE, 5, { 0xD9, 0x40, 0x04, 0xDE, 0xC2 }, &GroundReachHook },
    { "FreeFallKeep", 0x00BDEAB1, 6, { 0xD9, 0x80, 0x64, 0x01, 0x00, 0x00 }, &FreeRunKeepHook },
    { "DiveRollKeep", 0x00BCA3C5, 6, { 0xD9, 0x80, 0x64, 0x01, 0x00, 0x00 }, &FreeRunKeepHook },
};

static void InstallGroundContact(const char* ini)
{
    if (!GetPrivateProfileIntA("Fixes", "GroundFix", 1, ini)) { Log("Ground contact: off (GroundFix=0)."); return; }
    InstallGroundSnap();
    InstallTowerLanding();
    bool ok = true;   // all or nothing: the counter alone is not enough
    for (const auto& s : GROUND_SITES) ok &= Matches(s.name, s.va, s.orig, s.len);
    if (!ok) { Log("Ground contact: signatures do not match. Not applied."); return; }
    g_proxySetMove = VA_PROXY_SET_MOVE + g_delta;
    for (const auto& s : GROUND_SITES) WriteCall(s.va, reinterpret_cast<const void*>(s.stub), s.len);
    Log("Ground contact: running over uneven ground as at 60 fps (%u sites).", (unsigned)_countof(GROUND_SITES));
}
