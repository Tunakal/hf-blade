// More counters that run per rendered frame and need their own hook. See docs/RESEARCH.md section 41.
// Counters that fit a table are in timesteps.inl, intcounters.inl and uicounters.inl.

// Menu model viewers: 5 degrees per original UI frame (g_uiScale knows whether the multiplier is in 60 or 30 Hz units).
static void UpdateMoreTimers()   // once per frame, after g_uiScale
{
    g_viewerStep = 0.0872665f * g_uiScale;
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
static const uintptr_t VA_BP_ROLL[] = { 0x00CECC18, 0x00CECC75 };
static const uintptr_t VA_BP_SHOWN = 0x01DC08A8;
extern "C" { uintptr_t g_bpShown = 0; }
extern "C" __declspec(naked) void BpRollHook()
{
    __asm {
        push  eax
        mov   eax, dword ptr [esp + 0x18]
        imul  eax, dword ptr [g_counterStep]
        add   edi, eax
        mov   eax, dword ptr [g_bpShown]
        mov   dword ptr [eax], edi
        pop   eax
        ret
    }
}

static void InstallMoreTimers(const char* ini)
{
    if (GetPrivateProfileIntA("Fixes", "EnemyTimingFix", 1, ini)) {
        bool ok = true;
        for (uintptr_t va : VA_BLADE_LEFT) ok &= Matches("BladeLeft", va, kBladeLeftOrig, sizeof kBladeLeftOrig);
        if (ok) for (uintptr_t va : VA_BLADE_LEFT) WriteCall(va, &BladeLeftHook, sizeof kBladeLeftOrig);
        Log(ok ? "Blade Mode: 10-frame countdown in real time." : "Blade Mode: 10-frame countdown does not match, skipped.");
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
    }
}
