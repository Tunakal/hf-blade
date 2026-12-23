// Camera eases with a wrong formula, and those of the lock-on and battle camera ([Fixes] CameraFollowFix). See docs/RESEARCH.md section 46.
// Boss cameras (METAL GEAR RAY, the bell and tower scenes) and some others move by a share of the gap to the target per frame and do
// read the multiplier, but as k ^ mult instead of 1 - (1 - k) ^ mult. At 60 fps both are k. At 240 fps a share of 0.3 became 0.74
// per frame instead of 0.085: the camera jumped to a new target within one or two frames.

static const uintptr_t VA_POW = 0x00FDC1F0;   // ST0 = ST1 ^ ST0, pops one
extern "C" { uintptr_t g_powAddr = 0; int32_t g_easePow = 1; }

// In: ST1 = share k, ST0 = exponent. Out: ST0 = 1 - (1 - k) ^ exponent. With F9, or a share that is not between 0 and 1: the game's own.
// Uses one x87 slot more than its input. Changes flags only.
extern "C" __declspec(naked) void EasePow()
{
    __asm {
        cmp   dword ptr [g_easePow], 0
        je    game
        push  eax
        fxch  st(1)
        fld1
        fcomp st(1)
        fnstsw ax
        test  ah, 0x41          // 1 <= k
        jnz   other
        ftst
        fnstsw ax
        test  ah, 0x41          // k <= 0
        jnz   other
        fld1
        fsubrp st(1), st(0)     // 1 - k
        fyl2x                   // exponent * log2(1 - k)
        fld   st(0)
        frndint
        fsub  st(1), st(0)
        fxch  st(1)
        f2xm1
        fld1
        faddp st(1), st(0)
        fscale
        fstp  st(1)
        fld1
        fsubrp st(1), st(0)
        pop   eax
        ret
    other:
        fxch  st(1)
        pop   eax
    game:
        jmp   dword ptr [g_powAddr]
    }
}
// ST0 = share per 60 Hz frame -> share of this frame
extern "C" __declspec(naked) void EaseShare()
{
    __asm {
        cmp   dword ptr [g_camScale], 0x3F800000
        je    same
        fld   dword ptr [g_camScale]
        jmp   EasePow
    same:
        ret
    }
}

// Every "CALL pow" of the camera code (0x00DA0000..0x00DD4000) whose result is a share of a gap. Left out: six in easing curves
// (0x00DA5909, 0x00DA5956, 0x00DA6B95, 0x00DA6C00, 0x00DB5213, 0x00DB524C) and six with k = 1.
static const uintptr_t VA_EASE_POW[] = {
    0x00DA153F, 0x00DA1587, 0x00DA1786, 0x00DA1B37, 0x00DA1B7F, 0x00DA1D84, 0x00DA1FEC, 0x00DA2015, 0x00DA203E, 0x00DA2067, 0x00DA208F, 0x00DA20BD,
    0x00DA266E, 0x00DAB870, 0x00DAB8B2, 0x00DAB8E9, 0x00DAB914, 0x00DAB945, 0x00DAB972, 0x00DAC59C, 0x00DAC5C7, 0x00DAC5F2, 0x00DAC61D, 0x00DAC648,
    0x00DAC673, 0x00DADAA3, 0x00DADAD5, 0x00DADE43, 0x00DADE6C, 0x00DADE95, 0x00DAE018, 0x00DAE041, 0x00DAE06A, 0x00DAE87C, 0x00DAE8A7, 0x00DAE8D2,
    0x00DAE8FD, 0x00DAE928, 0x00DAE953, 0x00DC1CBD, 0x00DC1CE6, 0x00DC1D0F, 0x00DC1E86, 0x00DC1EB8, 0x00DC20FC, 0x00DC2119, 0x00DC2142, 0x00DC22C1,
    0x00DC22DE, 0x00DC2307, 0x00DC5B9B, 0x00DC5BDD, 0x00DC5C14, 0x00DC5C3F, 0x00DC5C70, 0x00DC5C9D, 0x00DC6646, 0x00DC666F, 0x00DC6698, 0x00DC6829,
    0x00DC6852, 0x00DC687B, 0x00DC8750, 0x00DC8872, 0x00DC91A0, 0x00DC91CB, 0x00DC91F6, 0x00DC9221, 0x00DC9244, 0x00DC926F, 0x00DC9BF0, 0x00DC9D12,
    0x00DCA640, 0x00DCA66B, 0x00DCA696, 0x00DCA6C1, 0x00DCA6E4, 0x00DCA70F,
};

// Lock-on camera, pitch (0x00DC4030): "FMUL [ESP+0x14]; FADDP ST(2), ST"
extern "C" __declspec(naked) void LockPitchHook()
{
    __asm {
        fld   dword ptr [esp + 0x18]
        call  EaseShare
        fmulp st(1), st(0)
        faddp st(2), st(0)
        ret
    }
}
// Battle and free camera, followed point: "FLD [reg+0x1C]; FLD [reg+0x20]", shares for the ground plane and the height
extern "C" __declspec(naked) void BattlePointHook()
{
    __asm {
        fld   dword ptr [edi + 0x1C]
        call  EaseShare
        fld   dword ptr [edi + 0x20]
        jmp   EaseShare
    }
}
extern "C" __declspec(naked) void FreePointHook()
{
    __asm {
        fld   dword ptr [ecx + 0x1C]
        call  EaseShare
        fld   dword ptr [ecx + 0x20]
        jmp   EaseShare
    }
}
// The same two cameras, 120-frame blend of the camera's height: "FSUBR [ESI+0x7C0]" with 1.0 in ST0
extern "C" __declspec(naked) void HeightBlendHook()
{
    __asm {
        fstp  st(0)
        fld   dword ptr [esi + 0x7C0]
        fsub  dword ptr [g_camScale]
        ret
    }
}
// Battle camera, automatic pitch: "FMUL [ESI+0x6E0]"
extern "C" __declspec(naked) void AutoPitchHook()
{
    __asm {
        fld   dword ptr [esi + 0x6E0]
        call  EaseShare
        fmulp st(1), st(0)
        ret
    }
}
// Camera that follows an animation: time + 1 per frame while the animation has no step of its own. "FLD1; FADD [ESI+0xF0]"
extern "C" __declspec(naked) void MotionCamHook()
{
    __asm {
        fld   dword ptr [g_camScale]
        fadd  dword ptr [esi + 0xF0]
        ret
    }
}
static const struct { const char* name; uintptr_t va; uint8_t len, orig[8]; void (*stub)(); } CAMERA_SITES[] = {
    { "LockPitch", 0x00DC4175, 6, { 0xD8, 0x4C, 0x24, 0x14, 0xDE, 0xC2 }, &LockPitchHook },
    { "BattlePoint", 0x00DC6E46, 6, { 0xD9, 0x47, 0x1C, 0xD9, 0x47, 0x20 }, &BattlePointHook },
    { "FreePoint", 0x00DB3613, 6, { 0xD9, 0x41, 0x1C, 0xD9, 0x41, 0x20 }, &FreePointHook },
    { "HeightBlend", 0x00DB2607, 6, { 0xD8, 0xAE, 0xC0, 0x07, 0x00, 0x00 }, &HeightBlendHook },
    { "HeightBlend2", 0x00DB37F7, 6, { 0xD8, 0xAE, 0xC0, 0x07, 0x00, 0x00 }, &HeightBlendHook },
    { "AutoPitch", 0x00DA4561, 6, { 0xD8, 0x8E, 0xE0, 0x06, 0x00, 0x00 }, &AutoPitchHook },
    { "MotionCam", 0x00DBD2A6, 8, { 0xD9, 0xE8, 0xD8, 0x86, 0xF0, 0x00, 0x00, 0x00 }, &MotionCamHook },
};
// The constant shares of these cameras are in timesteps.inl (section 46).

static void InstallCameraEase(const char* ini)
{
    if (!GetPrivateProfileIntA("Fixes", "CameraFollowFix", 1, ini)) return;   // InstallCamFollow logs it
    g_powAddr = VA_POW + g_delta;
    unsigned n = 0, m = 0;
    for (uintptr_t va : VA_EASE_POW) {
        uint8_t call[5] = { 0xE8 };
        const int32_t rel = int32_t(VA_POW - (va + 5));
        memcpy(call + 1, &rel, sizeof rel);
        if (Matches("EasePow", va, call, sizeof call)) { WriteCall(va, &EasePow, sizeof call); ++n; }
    }
    for (const auto& s : CAMERA_SITES)
        if (Matches(s.name, s.va, s.orig, s.len)) { WriteCall(s.va, reinterpret_cast<const void*>(s.stub), s.len); ++m; }
    Log("Boss and lock-on camera: %u of %u eases with the right formula, %u of %u steps in real time.", n, (unsigned)_countof(VA_EASE_POW), m, (unsigned)_countof(CAMERA_SITES));
}
