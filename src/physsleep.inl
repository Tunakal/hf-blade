// Physics sleep in game time. See docs/RESEARCH.md section 14b.
// Havok puts a body to sleep when it has barely moved for a number of physics steps, and the game does one step per
// frame. In Blade Mode the world runs at 1-2.5% speed, so pieces in the air barely move per step: they fall asleep and
// keep hanging there afterwards (the original game deletes them before that shows). A high frame rate makes the steps
// smaller too. Here the step counters of the bodies and of the world only advance once per 1/60 s of game time.

static const uintptr_t VA_PHYS_STEP      = 0x00931170;   // thiscall (float rate); steps the world by rate/60 s
static const uintptr_t VA_PHYS_STEP_CALL = 0x00A54767;

extern "C" {
    volatile int32_t g_sleepTick = 1;   // 0: this step does not count. Set on the main thread before the step.
    uintptr_t g_slpGoA = 0, g_slpSkipA = 0, g_slpGoB = 0, g_slpSkipB = 0, g_slpGoC = 0, g_slpSkipC = 0;
    uintptr_t g_slpGoD = 0, g_slpSkipD = 0, g_slpGoE = 0, g_slpSkipE = 0;
}

// Three copies of the body integration: MOVZX EAX,[ESI+9]; INC EAX; MOV [ESI+9],AL, then "every 4th step" tests.
extern "C" __declspec(naked) void SleepBodyA()
{
    __asm {
        cmp   dword ptr [g_sleepTick], 0
        je    skip
        movzx eax, byte ptr [esi + 9]
        inc   eax
        mov   byte ptr [esi + 9], al
        jmp   dword ptr [g_slpGoA]
    skip:
        jmp   dword ptr [g_slpSkipA]
    }
}
extern "C" __declspec(naked) void SleepBodyB()
{
    __asm {
        cmp   dword ptr [g_sleepTick], 0
        je    skip
        movzx eax, byte ptr [esi + 9]
        inc   eax
        mov   byte ptr [esi + 9], al
        jmp   dword ptr [g_slpGoB]
    skip:
        jmp   dword ptr [g_slpSkipB]
    }
}
extern "C" __declspec(naked) void SleepBodyC()   // this copy saves EDI in between; the skip target pops it
{
    __asm {
        push  edi
        cmp   dword ptr [g_sleepTick], 0
        je    skip
        movzx eax, byte ptr [esi + 9]
        inc   eax
        mov   byte ptr [esi + 9], al
        jmp   dword ptr [g_slpGoC]
    skip:
        jmp   dword ptr [g_slpSkipC]
    }
}
// Two copies of the end of the world step: the world's own counter and the flags derived from it.
extern "C" __declspec(naked) void SleepWorldD()
{
    __asm {
        cmp   dword ptr [g_sleepTick], 0
        je    skip
        inc   byte ptr [eax + 0x32F]
        jmp   dword ptr [g_slpGoD]
    skip:
        jmp   dword ptr [g_slpSkipD]
    }
}
extern "C" __declspec(naked) void SleepWorldE()   // CL = 1 when the step is complete
{
    __asm {
        cmp   dword ptr [g_sleepTick], 0
        je    skip
        add   byte ptr [eax + 0x32F], cl
        jmp   dword ptr [g_slpGoE]
    skip:
        jmp   dword ptr [g_slpSkipE]
    }
}

static void __fastcall PhysStepHook(void* world, void*, float rate)
{
    static float acc = 0.0f;
    acc += rate > 1.0f ? 1.0f : rate > 0.0f ? rate : 0.0f;
    g_sleepTick = acc >= 0.999f;
    if (g_sleepTick) acc = acc > 1.0f ? acc - 1.0f : 0.0f;
    g_worldSlow = rate < 0.5f * *At<float>(VA_FRAME_MULT);   // Blade Mode (cutmarks.inl)
    typedef void(__thiscall* Fn)(void*, float);
    reinterpret_cast<Fn>(VA_PHYS_STEP + g_delta)(world, rate);
}

static void InstallPhysSleep()
{
    static const uint8_t body[]  = { 0x0F, 0xB6, 0x46, 0x09, 0x40, 0x88, 0x46, 0x09, 0xA8, 0x03 };
    static const uint8_t bodyC[] = { 0x0F, 0xB6, 0x46, 0x09, 0x40, 0x57, 0x88, 0x46, 0x09, 0xA8, 0x03 };
    static const uint8_t worldD[] = { 0xFE, 0x80, 0x2F, 0x03, 0x00, 0x00, 0x8A, 0x88, 0x2F, 0x03, 0x00, 0x00 };
    static const uint8_t worldE[] = { 0x00, 0x88, 0x2F, 0x03, 0x00, 0x00, 0x8A, 0x88, 0x2F, 0x03, 0x00, 0x00 };
    const struct { const char* name; uintptr_t va; const uint8_t* sig; size_t sigLen, len; const void* hook; uintptr_t* go; uintptr_t* skip; uintptr_t skipVa; } k[] = {
        { "SleepBodyA",  0x011E8A1F, body,   sizeof body,   8, &SleepBodyA,  &g_slpGoA, &g_slpSkipA, 0x011E8A3E },
        { "SleepBodyB",  0x011E9389, body,   sizeof body,   8, &SleepBodyB,  &g_slpGoB, &g_slpSkipB, 0x011E95B0 },
        { "SleepBodyC",  0x011E99CD, bodyC,  sizeof bodyC,  9, &SleepBodyC,  &g_slpGoC, &g_slpSkipC, 0x011E9BF2 },
        { "SleepWorldD", 0x011B31AE, worldD, sizeof worldD, 6, &SleepWorldD, &g_slpGoD, &g_slpSkipD, 0x011B31F2 },
        { "SleepWorldE", 0x011BE08C, worldE, sizeof worldE, 6, &SleepWorldE, &g_slpGoE, &g_slpSkipE, 0x011BE0D0 },
    };
    const uint8_t* p = At<uint8_t>(VA_PHYS_STEP_CALL);
    bool ok = p[0] == 0xE8 && VA_PHYS_STEP_CALL + 5 + *reinterpret_cast<const int32_t*>(p + 1) == VA_PHYS_STEP;
    for (const auto& s : k) ok &= Matches(s.name, s.va, s.sig, s.sigLen);
    if (!ok) { Log("Physics sleep: not matched, not applied (cut pieces may hang in the air after Blade Mode)."); return; }
    for (const auto& s : k) {   // all or none: the bodies and the world must count the same steps
        *s.go = s.va + s.len + g_delta;
        *s.skip = s.skipVa + g_delta;
        WriteJmp(s.va, s.hook, s.len);
    }
    WriteCall(VA_PHYS_STEP_CALL, &PhysStepHook, 5);
    Log("Physics sleep: counted in game time (cut pieces no longer hang in the air after Blade Mode).");
}
