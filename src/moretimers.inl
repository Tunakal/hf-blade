// More counters that run per rendered frame and need their own hook. See docs/RESEARCH.md section 41.
// Counters that fit a table are in timesteps.inl, intcounters.inl and uicounters.inl.

// Menu model viewers: 5 degrees per original UI frame (g_uiScale knows whether the multiplier is in 60 or 30 Hz units).
extern "C" { extern float g_panelEase; }
static void UpdateMoreTimers()   // once per frame, after g_uiScale
{
    g_viewerStep = 0.0872665f * g_uiScale;
    g_panelEase = 1.0f - powf(0.9f, g_uiScale);
}

// Blade Mode state (Raiden, Sam, Blade Wolf): time left at +0x8C, 10 frames at first, minus 1 per frame.
// "FLD1; FSUB ST(1), ST; FXCH": leaves the new time in ST0 and 1.0 below it, which the game uses afterwards.
static const uintptr_t VA_BLADE_LEFT[] = { 0x00BE4F2C, 0x0089B32F, 0x008CCC73 };
static const uint8_t kBladeLeftOrig[] = { 0xD9, 0xE8, 0xDC, 0xE9, 0xD9, 0xC9 };
extern "C" __declspec(naked) void BladeLeftHook()
{
    __asm {
        fsub  dword ptr [g_camScale]
        fld1
        fxch  st(1)
        ret
    }
}

// HUD bars (0x00CECFB0, 0x00CED560): wait before the trailing part follows. "DEC [ESI+0xF0]; JNE": the zero flag is the result.
// A frame without a whole tick must not look like the end; a value that is already 0 or less counts on like in the game.
static const uintptr_t VA_BAR_HOLD[] = { 0x00CED225, 0x00CED9A4 };
static const uint8_t kBarHoldOrig[] = { 0xFF, 0x8E, 0xF0, 0x00, 0x00, 0x00 };
extern "C" __declspec(naked) void BarHoldHook()
{
    __asm {
        push  eax
        cmp   dword ptr [g_counterStep], 0
        je    wait0
        mov   eax, dword ptr [esi + 0xF0]
        test  eax, eax
        jle   plain
        sub   eax, dword ptr [g_counterStep]
        jns   store
        xor   eax, eax
    store:
        mov   dword ptr [esi + 0xF0], eax
        pop   eax
        ret
    plain:
        dec   dword ptr [esi + 0xF0]
        pop   eax
        ret
    wait0:
        test  esp, esp           // not zero
        pop   eax
        ret
    }
}

// BP gained or spent, shown on the HUD (0x00CECB20): every frame a step of 1, 11, 111 or 1111 goes from [0x01DC08A8] until it is 0.
// "ADD EDI, [ESP+0x10]; MOV [0x01DC08A8], EDI": the flags of the ADD are used after the MOV.
// The function returns the step, and 0x00D13C8A adds it to the total beside it, so the step itself has to be the one of this frame.
static const uintptr_t VA_BP_ROLL[] = { 0x00CECC18, 0x00CECC75 };
static const uintptr_t VA_BP_SHOWN = 0x01DC08A8;
extern "C" { uintptr_t g_bpShown = 0; }
extern "C" __declspec(naked) void BpRollHook()
{
    __asm {
        push  eax
        mov   eax, dword ptr [esp + 0x18]
        imul  eax, dword ptr [g_counterStep]
        mov   dword ptr [esp + 0x18], eax
        add   edi, eax
        mov   eax, dword ptr [g_bpShown]
        mov   dword ptr [eax], edi
        pop   eax
        ret
    }
}

// Section 42.
// Cut pieces (0x005dda00): two waits in frames. "FSUB ST(1); FST [ESI+off]" with 1.0 in ST1, which stays there.
#define HFB_PIECE_WAIT(name, off) \
    extern "C" __declspec(naked) void name() { __asm { \
        __asm fsub dword ptr [g_camScale] \
        __asm fst  dword ptr [esi + off] \
        __asm ret } }
HFB_PIECE_WAIT(PieceWait958, 0x958)
HFB_PIECE_WAIT(PieceWait94C, 0x94C)
static const struct { uintptr_t va; uint8_t orig[8]; void (*stub)(); } PIECE_WAITS[] = {
    { 0x005DDA23, { 0xD8, 0xE1, 0xD9, 0x96, 0x58, 0x09, 0x00, 0x00 }, &PieceWait958 },
    { 0x005DDA55, { 0xD8, 0xE1, 0xD9, 0x96, 0x4C, 0x09, 0x00, 0x00 }, &PieceWait94C },
};

// HUD part 0x00D2B040: "DEC [ESI+0x14]; JNE +0x23". Falls through only in the frame that reaches 0, so the hook does the jump.
extern "C" __declspec(naked) void PartWaitHook()
{
    __asm {
        push  eax
        mov   eax, dword ptr [g_counterStep]
        test  eax, eax
        je    skip
        cmp   dword ptr [esi + 0x14], 0
        jle   plain
        sub   dword ptr [esi + 0x14], eax
        jg    skip
        mov   dword ptr [esi + 0x14], 0
        pop   eax
        ret
    plain:
        dec   dword ptr [esi + 0x14]
    skip:
        pop   eax
        add   dword ptr [esp], 0x23
        ret
    }
}
// Trail of a HUD element (0x00CFBA90): "ADD [EBX+0x18], EAX; MOV EAX, [EBX+0x18]" with EAX = 1
extern "C" __declspec(naked) void TrailStepHook()
{
    __asm {
        mov   eax, dword ptr [g_counterStep]
        add   dword ptr [ebx + 0x18], eax
        mov   eax, dword ptr [ebx + 0x18]
        ret
    }
}
// Distance marker (0x00D01780): "INC [ESI+0x6C]; CMP [ESI+0x6C], EAX"
extern "C" __declspec(naked) void MarkerWaitHook()
{
    __asm {
        push  ecx
        mov   ecx, dword ptr [g_counterStep]
        add   dword ptr [esi + 0x6C], ecx
        cmp   dword ptr [esi + 0x6C], eax
        pop   ecx
        ret
    }
}
// Button prompts (0x00D3E080), frames they stay hidden: "SUB [0x01DC127C], EBX" with EBX = 1; a JNS follows after two MOVs.
static const uintptr_t VA_PROMPT_HIDE = 0x01DC127C;
extern "C" { uintptr_t g_promptHide = 0; }
extern "C" __declspec(naked) void PromptHideHook()
{
    __asm {
        push  eax
        push  ecx
        mov   ecx, dword ptr [g_promptHide]
        mov   eax, dword ptr [g_counterStep]
        sub   dword ptr [ecx], eax
        pop   ecx
        pop   eax
        ret
    }
}
// Customise menu (0x009BFDB0), 10-frame fade: "FLD1; FADD ST(1), ST; FXCH"
extern "C" __declspec(naked) void MenuFadeHook()
{
    __asm {
        fadd  dword ptr [g_uiScale]
        fld1
        fxch  st(1)
        ret
    }
}
// Result panel (0x00D3941F..0x00D39453) moving to its place: step = max(|distance| * 0.1, 1) for x and y.
// In: ST0 = |dx|, then the targets y and x. Out: 1.0, step y, step x, targets. The 1.0 is used afterwards, so it stays 1.0.
// EAX is free there (the game's code has FNSTSW AX in it).
extern "C" { float g_panelEase = 0.1f; }
extern "C" __declspec(naked) void PanelStepHook()
{
    __asm {
        fmul  dword ptr [g_panelEase]
        fcom  dword ptr [g_uiScale]
        fnstsw ax
        test  ah, 1
        je    x_ok
        fstp  st(0)
        fld   dword ptr [g_uiScale]
    x_ok:
        fld   st(1)
        fsub  dword ptr [esi + 0x104]
        fabs
        fmul  dword ptr [g_panelEase]
        fcom  dword ptr [g_uiScale]
        fnstsw ax
        test  ah, 1
        je    y_ok
        fstp  st(0)
        fld   dword ptr [g_uiScale]
    y_ok:
        fld1
        ret
    }
}
static const uintptr_t VA_PANEL_STEP = 0x00D3941F;
static const uint8_t kPanelStepTail[] = {   // after "FLD [0.1]"
    0xDC, 0xC9, 0xD9, 0xE8, 0xD8, 0xD2, 0xDF, 0xE0, 0xF6, 0xC4, 0x41, 0x75, 0x06, 0xDD, 0xDA, 0xD9, 0xC1, 0xD9, 0xCA, 0xD9, 0xC3, 0xD8, 0xA6,
    0x04, 0x01, 0x00, 0x00, 0xD9, 0xE1, 0xDE, 0xCA, 0xD8, 0xD1, 0xDF, 0xE0, 0xF6, 0xC4, 0x41, 0x75, 0x06, 0xDD, 0xD9, 0xD9, 0xC0, 0xD9, 0xC9 };
static const struct { const char* name; uintptr_t va; uint8_t len, orig[6]; void (*stub)(); } HUD_WAITS[] = {
    { "PartWait", 0x00D2B0E9, 5, { 0xFF, 0x4E, 0x14, 0x75, 0x23 }, &PartWaitHook },
    { "TrailStep", 0x00CFBB0E, 6, { 0x01, 0x43, 0x18, 0x8B, 0x43, 0x18 }, &TrailStepHook },
    { "MarkerWait", 0x00D01806, 6, { 0xFF, 0x46, 0x6C, 0x39, 0x46, 0x6C }, &MarkerWaitHook },
    { "MenuFade", 0x009C0284, 6, { 0xD9, 0xE8, 0xDC, 0xC1, 0xD9, 0xC9 }, &MenuFadeHook },
};

static void InstallPieceWaits()
{
    bool ok = true;
    for (const auto& w : PIECE_WAITS) ok &= Matches("PieceWait", w.va, w.orig, sizeof w.orig);
    if (ok) for (const auto& w : PIECE_WAITS) WriteCall(w.va, reinterpret_cast<const void*>(w.stub), sizeof w.orig);
    Log(ok ? "Cut pieces: waits in real time." : "Cut pieces: waits do not match, skipped.");
}
static void InstallHudWaits()
{
    unsigned n = 0;
    for (const auto& w : HUD_WAITS) if (Matches(w.name, w.va, w.orig, w.len)) { WriteCall(w.va, reinterpret_cast<const void*>(w.stub), w.len); ++n; }
    uint8_t hide[6] = { 0x29, 0x1D };
    g_promptHide = VA_PROMPT_HIDE + g_delta;
    const uint32_t at = uint32_t(g_promptHide);
    memcpy(hide + 2, &at, sizeof at);
    if (Matches("PromptHide", 0x00D3E09C, hide, sizeof hide)) { WriteCall(0x00D3E09C, &PromptHideHook, sizeof hide); ++n; }
    if (Matches("PanelStep", VA_PANEL_STEP + 6, kPanelStepTail, sizeof kPanelStepTail)) {
        static const uint8_t kSkip[] = { 0xEB, 6 + sizeof kPanelStepTail - 7 };   // JMP to 0x00D39453
        WriteBytes(VA_PANEL_STEP + 5, kSkip, sizeof kSkip);
        WriteCall(VA_PANEL_STEP, &PanelStepHook, 5);
        ++n;
    }
    Log("HUD: %u of 6 more waits and moves in real time.", n);
}

static void InstallMoreTimers(const char* ini)
{
    if (GetPrivateProfileIntA("Fixes", "EnemyTimingFix", 1, ini)) {
        bool ok = true;
        for (uintptr_t va : VA_BLADE_LEFT) ok &= Matches("BladeLeft", va, kBladeLeftOrig, sizeof kBladeLeftOrig);
        if (ok) for (uintptr_t va : VA_BLADE_LEFT) WriteCall(va, &BladeLeftHook, sizeof kBladeLeftOrig);
        Log(ok ? "Blade Mode: 10-frame countdown in real time." : "Blade Mode: 10-frame countdown does not match, skipped.");
        InstallPieceWaits();
    }
    if (GetPrivateProfileIntA("General", "CounterFix", 1, ini)) {
        g_bpShown = VA_BP_SHOWN + g_delta;
        uint8_t roll[10] = { 0x03, 0x7C, 0x24, 0x10, 0x89, 0x3D };
        const uint32_t shown = uint32_t(g_bpShown);
        memcpy(roll + 6, &shown, sizeof shown);
        bool ok = true;
        for (uintptr_t va : VA_BAR_HOLD) ok &= Matches("BarHold", va, kBarHoldOrig, sizeof kBarHoldOrig);
        for (uintptr_t va : VA_BP_ROLL) ok &= Matches("BpRoll", va, roll, sizeof roll);
        if (ok) {
            for (uintptr_t va : VA_BAR_HOLD) WriteCall(va, &BarHoldHook, sizeof kBarHoldOrig);
            for (uintptr_t va : VA_BP_ROLL) WriteCall(va, &BpRollHook, sizeof roll);
        }
        Log(ok ? "HUD: BP count and bars in real time." : "HUD: BP count and bars do not match, skipped.");
        InstallHudWaits();
    }
}
