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
    bool ok = true;   // all or nothing: the counter alone is not enough
    for (const auto& s : GROUND_SITES) ok &= Matches(s.name, s.va, s.orig, s.len);
    if (!ok) { Log("Ground contact: signatures do not match. Not applied."); return; }
    g_proxySetMove = VA_PROXY_SET_MOVE + g_delta;
    for (const auto& s : GROUND_SITES) WriteCall(s.va, reinterpret_cast<const void*>(s.stub), s.len);
    Log("Ground contact: running over uneven ground as at 60 fps (%u sites).", (unsigned)_countof(GROUND_SITES));
}
