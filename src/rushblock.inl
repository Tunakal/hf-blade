// GEKKO's charge (Em0030 "RushBlock"): Raiden holds it off while the player mashes. Gauge [ESI+0x940] starts at 100; a press adds 30,
// 400 wins, below 0 loses. Per rendered frame the game takes [ESI+0x944] (2 at first) off it and counts [ESI+0x948] down; when that
// runs out the loss grows by 1. At 240 fps an untouched gauge lasted 0.2 s instead of 0.8. Two copies of the code: 0x00B64DF0 and
// one at 0x00742C..0x00742F. Part of [Fixes] QteFix; the loss follows QteEase like the other gauges. See docs/RESEARCH.md section 40.
static const struct { uintptr_t ease, drain, timer; bool copy; } VA_RUSH[] = {
    { 0x00B650D0, 0x00B65143, 0x00B6516C, false }, { 0x00742EA0, 0x00742F13, 0x00742F58, true },
};
static const uintptr_t VA_RUSH_EASE_CONST = 0x0163B728;   // 0.1, after a factor of 1.3
static const uint8_t kRushDrainOrig[2][6] = { { 0x29, 0x86, 0x40, 0x09, 0x00, 0x00 }, { 0x29, 0x8E, 0x40, 0x09, 0x00, 0x00 } };   // SUB [ESI+0x940], EAX / ECX
static const uint8_t kRushTimerOrig[2][11] = {
    { 0x8D, 0x51, 0xFF, 0x89, 0x96, 0x48, 0x09, 0x00, 0x00, 0x85, 0xC9 },    // LEA EDX, [ECX-1]; MOV [ESI+0x948], EDX; TEST ECX, ECX
    { 0x8D, 0x48, 0xFF, 0x89, 0x8E, 0x48, 0x09, 0x00, 0x00, 0x85, 0xC0 } };  // the same with EAX and ECX
extern "C" float g_rushEase = 0.1f;   // the shown gauge: (1 - (1 - 0.13) ^ scale) / 1.3

static void UpdateRushBlock()   // once per frame, after g_camScale
{
    g_rushEase = g_camScale == 1.0f ? 0.1f : (1.0f - powf(0.87f, g_camScale)) / 1.3f;
}

// The register with the loss is used again afterwards.
extern "C" __declspec(naked) void RushDrainEax()
{
    __asm {
        push  eax
        imul  eax, dword ptr [g_ticksDecay]
        sub   dword ptr [esi + 0x940], eax
        pop   eax
        ret
    }
}
extern "C" __declspec(naked) void RushDrainEcx()
{
    __asm {
        push  ecx
        imul  ecx, dword ptr [g_ticksDecay]
        sub   dword ptr [esi + 0x940], ecx
        pop   ecx
        ret
    }
}
// The game lets the loss grow in the frame where the old value is 0, that is when the new one is below 0. The TEST that follows wants
// 0 in ECX (EAX in the copy) for that and anything else otherwise; a frame without a whole tick must not trigger it.
extern "C" __declspec(naked) void RushTimerEcx()
{
    __asm {
        sub   ecx, dword ptr [g_ticksSlow]
        mov   dword ptr [esi + 0x948], ecx
        mov   edx, ecx
        sar   ecx, 31        // -1 below 0, else 0
        inc   ecx            // 0 below 0, else 1
        ret
    }
}
extern "C" __declspec(naked) void RushTimerEax()
{
    __asm {
        sub   eax, dword ptr [g_ticksSlow]
        mov   dword ptr [esi + 0x948], eax
        mov   ecx, eax
        sar   eax, 31
        inc   eax
        ret
    }
}

static void InstallRushBlock(const char* ini)
{
    if (!GetPrivateProfileIntA("Fixes", "QteFix", 1, ini)) return;   // InstallQte logs it
    const uint32_t constAddr = uint32_t(VA_RUSH_EASE_CONST + g_delta);
    bool ok = true;
    for (const auto& r : VA_RUSH) {
        ok &= Matches("RushDrain", r.drain, kRushDrainOrig[r.copy], sizeof kRushDrainOrig[0]);
        ok &= Matches("RushTimer", r.timer, kRushTimerOrig[r.copy], sizeof kRushTimerOrig[0]);
        const uint8_t* p = At<uint8_t>(r.ease);
        if (p[0] != 0xD8 || p[1] != 0x0D || *reinterpret_cast<const uint32_t*>(p + 2) != constAddr) {
            Log("Signature mismatch at RushEase (0x%08X): %02X %02X", (unsigned)(r.ease + g_delta), p[0], p[1]);
            ok = false;
        }
    }
    if (!ok) { Log("QTE fix: GEKKO's charge does not match, skipped."); return; }
    const uint32_t easeAddr = uint32_t(reinterpret_cast<uintptr_t>(&g_rushEase));
    for (const auto& r : VA_RUSH) {
        WriteCall(r.drain, r.copy ? &RushDrainEcx : &RushDrainEax, sizeof kRushDrainOrig[0]);
        WriteCall(r.timer, r.copy ? &RushTimerEax : &RushTimerEcx, 9);   // the TEST stays
        WriteBytes(r.ease + 2, &easeAddr, sizeof easeAddr);
    }
    Log("QTE fix: GEKKO's charge in real time (gauge loss x ease).");
}
