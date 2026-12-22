// The game's frame counter 0x00CA8620(int* count, int limit): ++*count; past the limit it resets to 0 and returns 1. About 53 callers,
// all in HUD and menu code (combat results, credits, menu holds). It counts calls, so it runs at the frame rate: too fast above 60 fps,
// half speed at 30. See docs/RESEARCH.md section 32.
// [General] CounterFix=1 makes the callers in kCounterSites advance by the original ticks of the frame. Each was seen running in game
// (LogCounters=1, 30 fps, 2026-12-15) and only tests the return value; some callers test the count itself for an exact value
// (0x00CEF7DD checks == 0x23), which a step of 0 or 2 would repeat or skip, so they stay as in the game. CounterSites=<hex call
// addresses> adds more for tests. The start-up logos have their own per-frame step: see InstallLogoTiming.
// The replacement keeps EDX and ECX (0x00CEF7DD reads [EDX] after the call) and does no floating point (0x00D24125 keeps ST0 live).
static const uintptr_t VA_FRAME_COUNTER = 0x00CA8620;
static const uint8_t kFrameCounterOrig[] = { 0x8B, 0x44, 0x24, 0x04, 0xFF, 0x00, 0x8B, 0x08, 0x3B, 0x4C, 0x24, 0x08, 0x7E, 0x0C };
static int g_logCounters = 0;
static uint32_t g_counterAllow[64];   // game VAs of CALL instructions that use real time
static const uint32_t kCounterSites[] = {
    0xD38D02, 0xD38E9C, 0xD38ED8, 0xD38F98, 0xD3900E,   // combat results: about 5 s of waits, 10 s at 30 fps
    0xD3F29E, 0xD3F498, 0xD3241E, 0xD3250F, 0xD3259C, 0xD2B68E, 0xD2B71A, 0xD2B82E, 0xD2631D, 0xD263D8, 0xD26426, 0xD264EB,
    0x99355B, 0x993646, 0x99495C, 0x9BCA18, 0x9BCAB2, 0xCFF8E0, 0xD147B4, 0xD14806, 0xD14965, 0xD14A66, 0xD14AC4, 0xD22CED,
    0xD24125, 0xD24AE2, 0xD24B9D, 0xD24D39, 0xD32669, 0xD3C9A5, 0xD3CA3E, 0xD3CB1E, 0xD3CBC2, 0xD3CC52, 0xD3CDAA, 0xD40EC8,   // read 2026-12-20: return value only
    0xD06D8D, 0xD06E01, 0xD06EFA, 0xD4289A, 0xD429CD, 0xD42A27, 0xD42AE3, 0xCFE38F, 0xCFE44A, 0xCFE49C,   // other HUD waits
};
static int g_counterFix = 0;
static float g_uiScale = 1.0f;            // original UI frames in this frame, for fades and slides (timesteps.inl)
static float g_logoStep = 1.0f / 60.0f;   // seconds of this frame, for the logos
static int g_counterAllowN = 0;
extern "C" { volatile int32_t g_counterStep = 1; volatile int32_t g_fixedPathUsed = 0; }

struct CounterSite { uint32_t call; int calls, fires, minLimit, maxLimit, perFrameMax, frameCalls; uint32_t frame; };
static CounterSite g_counterSites[64];
static volatile LONG g_counterLock = 0;

// Main thread, once per frame (UpdateFrameScalars): whole original ticks this frame, from the multiplier. The game's 60 fps mode counts
// 60 Hz; its 30 fps mode counts 30 Hz: the variable path's multiplier is in 60 Hz units there, the fixed path's (FixedStep) in 30 Hz units.
static void UpdateCounterStep(float mult)
{
    static double acc = 0.0;
    const bool fixed = g_fixedPathUsed != 0;
    g_fixedPathUsed = 0;
    if (!g_hfrOn || !(mult > 0.0f)) { g_counterStep = 1; acc = 0.0; g_uiScale = 1.0f; g_logoStep = 1.0f / 60.0f; return; }
    acc += (*At<int>(VA_RATE_MODE) == 1 && !fixed) ? double(mult) * 0.5 : double(mult);
    const bool half = *At<int>(VA_RATE_MODE) == 1 && !fixed;
    const float ui = half ? mult * 0.5f : mult, uiCap = half || fixed ? 1.0f : g_multCap;
    g_uiScale = ui < uiCap ? ui : (uiCap > 1.5f ? 2.0f : 1.0f);
    int step = int(acc);
    acc -= step;
    g_counterStep = step < 0 ? 0 : step > 2 ? 2 : step;
    const float sec = fixed ? mult / 30.0f : mult / 60.0f;   // the fixed path's multiplier is in 30 Hz units
    g_logoStep = sec > 0.1f ? 0.1f : sec;
}

// Scrambled text (titles, menu entries, chapter names): each letter settles after a number of frames counted at [ESI+0xECC].
// ADD [ESI+0xECC], EBX (EBX = 1) -> the original UI frames of this frame. The game sets the flags again right after.
static const uintptr_t VA_TEXT_SCRAMBLE = 0x00CB195C;
static const uint8_t kTextScrambleOrig[] = { 0x01, 0x9E, 0xCC, 0x0E, 0x00, 0x00 };
extern "C" __declspec(naked) void TextScrambleHook()
{
    __asm {
        push  eax
        mov   eax, dword ptr [g_counterStep]
        add   dword ptr [esi + 0xECC], eax
        pop   eax
        ret
    }
}

// The same effect for multi-line texts (the main-menu items TITEL_SEL_xx are this kind, "type 3"): 0x00CCD4B0 steps one
// counter per line with CMP [ESI+0xC],EBP / JL +2 / INC [EDI] at 0x00CCD524 (7 bytes; the line loop jumps back to 0x00CCD524).
// The hook does the same test and adds the original UI frames of this frame. The next instruction (MOV) sets no flags we need.
static const uintptr_t VA_TEXT_SCRAMBLE_LINES = 0x00CCD524;
static const uint8_t kTextScrambleLinesOrig[] = { 0x39, 0x6E, 0x0C, 0x7C, 0x02, 0xFF, 0x07 };
extern "C" __declspec(naked) void TextScrambleLinesHook()
{
    __asm {
        cmp   dword ptr [esi + 0x0C], ebp
        jl    skip
        push  eax
        mov   eax, dword ptr [g_counterStep]
        add   dword ptr [edi], eax
        pop   eax
    skip:
        ret
    }
}

extern "C" int __cdecl FrameCounterImpl(int* count, int limit, uintptr_t ret)
{
    const uint32_t call = uint32_t(ret - g_delta - 5);
    bool allowed = false;
    for (int i = 0; i < g_counterAllowN; ++i) if (g_counterAllow[i] == call) { allowed = true; break; }
    const int step = (allowed && g_hfrOn) ? g_counterStep : 1;
    int fired = 0;
    if (step > 0) {
        const int64_t next = int64_t(*count) + step;
        if (next > limit) {
            int rem = 0;   // keep what went past the limit, so a step of 2 fires as often per second as 1 at 60 fps
            if (limit > 0 && step > 1) { const int64_t over = next - (int64_t(limit) + 1); if (over > 0 && over <= limit) rem = int(over); }
            *count = rem;
            fired = 1;
        } else *count = int(next);
    }
    if (g_logCounters) {
        while (InterlockedExchange(&g_counterLock, 1)) YieldProcessor();
        for (auto& s : g_counterSites) {
            if (s.call == call || s.call == 0) {
                if (s.call == 0) { s.call = call; s.minLimit = s.maxLimit = limit; }
                ++s.calls; s.fires += fired;
                if (limit < s.minLimit) s.minLimit = limit;
                if (limit > s.maxLimit) s.maxLimit = limit;
                if (s.frame != g_frameNo) { s.frame = g_frameNo; s.frameCalls = 0; }
                if (++s.frameCalls > s.perFrameMax) s.perFrameMax = s.frameCalls;
                break;
            }
        }
        InterlockedExchange(&g_counterLock, 0);
    }
    return fired;
}

extern "C" __declspec(naked) void FrameCounterHook()   // in place of 0x00CA8620, cdecl (count, limit)
{
    __asm {
        push  ecx
        push  edx
        push  dword ptr [esp + 8]     // return address
        push  dword ptr [esp + 20]    // limit
        push  dword ptr [esp + 20]    // count
        call  FrameCounterImpl
        add   esp, 12
        pop   edx
        pop   ecx
        ret
    }
}

static void LogCounterSites()   // once a second from the limiter, only sites that ran
{
    if (!g_logCounters) return;
    static int64_t last = 0;
    const int64_t now = Now();
    if (last && now - last < g_freq.QuadPart) return;
    last = now;
    char line[900]; int n = 0;
    while (InterlockedExchange(&g_counterLock, 1)) YieldProcessor();
    for (auto& s : g_counterSites) {
        if (s.call && s.calls && n < 820)
            n += _snprintf_s(line + n, sizeof line - n, _TRUNCATE, " %06X:%d/%d/L%d%s/x%d", s.call, s.calls, s.fires, s.maxLimit,
                             s.minLimit != s.maxLimit ? "~" : "", s.perFrameMax);
        s.calls = s.fires = s.perFrameMax = 0;
        s.minLimit = INT_MAX; s.maxLimit = INT_MIN;
    }
    InterlockedExchange(&g_counterLock, 0);
    if (n) Log("counters (call:calls/fires/limit/max per frame, per s; mode %d, step %d):%s", *At<int>(VA_RATE_MODE), int(g_counterStep), line);
}

// The start-up logos (update 0x00A49B60) fade in (1 s), hold (2 s) and fade out (1 s) by adding/subtracting the constant 1/60
// (0x0163BB98) each frame: half speed at 30 fps, four times too fast at 240. The three instructions read our frame time instead.
static void InstallLogoTiming()
{
    static const uintptr_t sites[] = { 0x00A49BBE, 0x00A49BF3, 0x00A49C27 };
    static const uint8_t ops[] = { 0x05, 0x25, 0x25 };   // FADD / FSUB m32
    const uint32_t constVa = uint32_t(0x0163BB98 + g_delta);   // the operand is relocated with the exe
    for (int i = 0; i < 3; ++i) {
        uint8_t orig[6] = { 0xD8, ops[i] };
        memcpy(orig + 2, &constVa, 4);
        if (!Matches("LogoTiming", sites[i], orig, sizeof orig)) return;
    }
    const uint32_t addr = uint32_t(reinterpret_cast<uintptr_t>(&g_logoStep));
    for (uintptr_t va : sites) WriteBytes(va + 2, &addr, 4);
    Log("Start-up logos: timed by the real frame time.");
}

// [General] SkipLogos=1: patch logo load 0x00A49A70 (only caller 0x00A52C6E in 0x00A52C30) to mark the logo object done ([ECX+0x1A0]=1)
// and return 1 without queuing the 6 .wtb files. Ctor 0x00A4CD30 leaves index=-1, fade=0 and all handles 0, so update (0x00A49B60), draw
// (0x00A4ED40) and release (0x00A499A0) are no-ops, while 0x00A52C30 still runs 0x00A4A000 and waits through boot states 0->1->2 (the 6
// boot files in 0x00A4A130, loader thread 0x00A4A2E0 setting [0x1BE9180+0x94]=2, 0x00A50EB0 init, and one 0x00A528A0 tick) before exiting.
// Installed with the display patches, so it also works with HighFrameRate=0.
static bool g_logosSkipped = false;
static void InstallLogoSkip(const char* ini)
{
    if (!GetPrivateProfileIntA("General", "SkipLogos", 0, ini)) return;
    static const uintptr_t VA_LOGO_LOAD = 0x00A49A70;
    static const uint8_t kLogoLoadOrig[] = {
        0x53, 0x56, 0x57, 0x8B, 0xF1, 0xE8, 0x16, 0xF0, 0x54, 0x00, 0x3D, 0x56, 0x05, 0x00, 0x00, 0x7F, 0x47
    };
    static const uint8_t kLogoLoadSkip[] = {
        0xC7, 0x81, 0xA0, 0x01, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00,   // mov dword ptr [ecx+0x1A0], 1
        0xB8, 0x01, 0x00, 0x00, 0x00,                                 // mov eax, 1
        0xC3                                                          // ret
    };
    if (!Matches("LogoSkip", VA_LOGO_LOAD, kLogoLoadOrig, sizeof kLogoLoadOrig)) return;
    WriteBytes(VA_LOGO_LOAD, kLogoLoadSkip, sizeof kLogoLoadSkip);
    g_logosSkipped = true;
    Log("Start-up logos: skipped (SkipLogos=1).");
}

static void InstallFrameCounter(const char* ini)
{
    g_counterFix = GetPrivateProfileIntA("General", "CounterFix", 1, ini);
    if (g_counterFix) {
        for (uint32_t v : kCounterSites) g_counterAllow[g_counterAllowN++] = v;
        if (!g_logosSkipped) InstallLogoTiming();
        if (Matches("TextScramble", VA_TEXT_SCRAMBLE, kTextScrambleOrig, sizeof kTextScrambleOrig)) {
            WriteCall(VA_TEXT_SCRAMBLE, &TextScrambleHook, sizeof kTextScrambleOrig);
            Log("Menu text: letters settle in real time.");
        }
        if (Matches("TextScrambleLines", VA_TEXT_SCRAMBLE_LINES, kTextScrambleLinesOrig, sizeof kTextScrambleLinesOrig)) {
            WriteCall(VA_TEXT_SCRAMBLE_LINES, &TextScrambleLinesHook, sizeof kTextScrambleLinesOrig);
            Log("Menu text: multi-line texts (main menu items) settle in real time.");
        }
    }
    g_logCounters = GetPrivateProfileIntA("General", "LogCounters", 0, ini);
    char list[256] = "";
    GetPrivateProfileStringA("General", "CounterSites", "", list, sizeof list, ini);
    for (char* p = list; *p && g_counterAllowN < int(_countof(g_counterAllow));) {
        char* end = nullptr;
        const unsigned long v = strtoul(p, &end, 16);
        if (end == p) { ++p; continue; }
        if (v) g_counterAllow[g_counterAllowN++] = uint32_t(v);
        p = end;
    }
    if (!g_logCounters && !g_counterAllowN) return;
    if (!Matches("FrameCounter", VA_FRAME_COUNTER, kFrameCounterOrig, sizeof kFrameCounterOrig)) { g_logCounters = 0; g_counterAllowN = 0; return; }
    WriteJmp(VA_FRAME_COUNTER, &FrameCounterHook, 5);
    Log("Frame counter: %d call site(s) count real time%s.", g_counterAllowN, g_logCounters ? ", callers logged" : "");
}
