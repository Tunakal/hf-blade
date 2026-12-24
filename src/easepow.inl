// Shares and forces that the game raises to the power of the step (0x00FDC1F0). See docs/RESEARCH.md sections 46 and 47.
// k ^ step is right for a value that is kept: x *= k. The game also uses it for the share of a gap, x += (target - x) * k, and for the
// size of a force. At 60 fps the step is 1 and all is well. At 240 fps a share of 0.3 became 0.74 per frame instead of 0.085, and a
// force of 0.02 became 0.38. The functions here replace the CALL. They take the slow motion as the game does at 60 fps: the step
// divided by the multiplier. At 60 fps, with F9, and for k outside 0..1 they jump to the game's own function.

static const uintptr_t VA_POW = 0x00FDC1F0;   // ST0 = ST1 ^ ST0, pops one
extern "C" { uintptr_t g_powAddr = 0; }

// ST0 = ST1 ^ ST0 for ST1 > 0, pops one. Uses one x87 slot more than its input, keeps all registers.
extern "C" __declspec(naked) void X87Pow()
{
    __asm {
        fxch  st(1)
        fyl2x                   // exponent * log2(base)
        fld   st(0)
        frndint
        fsub  st(1), st(0)
        fxch  st(1)
        f2xm1
        fld1
        faddp st(1), st(0)
        fscale
        fstp  st(1)
        ret
    }
}
// ST1 = k, ST0 = step -> ST0 = k ^ slow motion, the value at 60 fps. Carry set: not handled, ST1 and ST0 as they were. Changes EAX.
extern "C" __declspec(naked) void PowAt60()
{
    __asm {
        cmp   dword ptr [g_camScale], 0x3F800000
        je    game
        ftst
        fnstsw ax
        test  ah, 0x41          // step <= 0
        jnz   game
        fxch  st(1)
        ftst
        fnstsw ax
        test  ah, 0x41          // k <= 0
        jnz   other
        fld1
        fcomp st(1)
        fnstsw ax
        test  ah, 0x41          // 1 <= k
        jnz   other
        fxch  st(1)
        fdiv  dword ptr [g_camScale]
        call  X87Pow
        clc
        ret
    other:
        fxch  st(1)
    game:
        stc
        ret
    }
}
// ST0 = share at 60 fps, between 0 and 1 -> 1 - (1 - share) ^ multiplier
extern "C" __declspec(naked) void ShareNow()
{
    __asm {
        fld1
        fsubrp st(1), st(0)
        fld   dword ptr [g_camScale]
        call  X87Pow
        fld1
        fsubrp st(1), st(0)
        ret
    }
}
// Share of a gap: x += (target - x) * result
extern "C" __declspec(naked) void EasePow()
{
    __asm {
        push  eax
        call  PowAt60
        pop   eax
        jc    game
        jmp   ShareNow
    game:
        jmp   dword ptr [g_powAddr]
    }
}
// Size of a force or acceleration that is multiplied by the step afterwards: the value at 60 fps
extern "C" __declspec(naked) void ForcePow()
{
    __asm {
        push  eax
        call  PowAt60
        pop   eax
        jc    game
        ret
    game:
        jmp   dword ptr [g_powAddr]
    }
}
// Speed toward a target, (target - x) * result, set anew every frame and multiplied by the step when it is used:
// share of this frame / step, where the share at 60 fps is k ^ slow * slow
extern "C" __declspec(naked) void RatePow()
{
    __asm {
        push  eax
        push  eax
        fst   dword ptr [esp]            // step
        call  PowAt60
        jc    game
        fmul  dword ptr [esp]
        fdiv  dword ptr [g_camScale]
        call  ShareNow
        fdiv  dword ptr [esp]
        pop   eax
        pop   eax
        ret
    game:
        pop   eax
        pop   eax
        jmp   dword ptr [g_powAddr]
    }
}
// ST0 = share per 60 Hz frame -> share of this frame, for shares that never see the multiplier. 0, 1 and anything outside stay as they are.
// Its hooks replace plain loads, so every register must be kept: it must not reach the game's function, which changes EAX, ECX and EDX
// (0.4.1 crashed there when a camera had a share of exactly 0 or 1, issue 16).
extern "C" __declspec(naked) void EaseShare()
{
    __asm {
        cmp   dword ptr [g_camScale], 0x3F800000
        je    same
        push  eax
        ftst
        fnstsw ax
        test  ah, 0x41          // share <= 0
        jnz   out1
        fld1
        fcomp st(1)
        fnstsw ax
        test  ah, 0x41          // 1 <= share
        jnz   out1
        pop   eax
        jmp   ShareNow
    out1:
        pop   eax
    same:
        ret
    }
}

static bool RedirectPow(const char* name, uintptr_t va, void (*stub)())
{
    uint8_t call[5] = { 0xE8 };
    const int32_t rel = int32_t(VA_POW - (va + 5));
    memcpy(call + 1, &rel, sizeof rel);
    if (!Matches(name, va, call, sizeof call)) return false;
    WriteCall(va, reinterpret_cast<const void*>(stub), sizeof call);
    return true;
}

// Characters and enemies ([Fixes] EnemyTimingFix). Found by following the result of all 546 calls below 0x00DA0000.
static const uintptr_t VA_SHARE_POW[] = {
    0x0046AE6C, 0x0046B160, 0x0046BBC3, 0x0047D3CC, 0x0047D475, 0x00481A1C, 0x00481A48, 0x00483506, 0x00483924, 0x00496E33, 0x00496E6D, 0x0051BCFC,
    0x0052FAE4, 0x00533129, 0x00537FBF, 0x0053B1C9, 0x0053C65B, 0x00549ADE, 0x00549BCF, 0x00551893, 0x00556354, 0x00556552, 0x00556AC8, 0x0060E115,
    0x0060E16A, 0x006A6C3C, 0x006A6F30, 0x006A79E3, 0x006B89DC, 0x006B8A85, 0x006BDE6C, 0x006BDE98, 0x006BF936, 0x006BFD44, 0x006D3E83, 0x006D3EBD,
    0x0079E5F8, 0x0079E8F0, 0x0079F334, 0x007AF9CC, 0x007AFA75, 0x007B3CAC, 0x007B3CD8, 0x007B576C, 0x007B5B7B, 0x007C7DD3, 0x007C7E0D, 0x0084B022,
    0x00857C5E, 0x008591EF, 0x008597AD, 0x008B1D84, 0x00AA4EB1, 0x00B8032E, 0x00B803A0, 0x00B9A628, 0x00BDB11A, 0x00BDB48B, 0x00BDB7D3, 0x00BEA683,
};
static const uintptr_t VA_RATE_POW[] = {    // Raiden's glide toward the target of an attack (+0x1020)
    0x00B8DA4F, 0x00BA12E5, 0x00BA14E1, 0x00BA33F2, 0x00BA3D4E,
};
static const uintptr_t VA_FORCE_POW[] = {   // pull of swinging and hovering bodies
    0x004998EB, 0x0049992D, 0x00499974, 0x006154B4, 0x006D574B, 0x006D578D, 0x006D57D4, 0x007C9564, 0x007C95A6, 0x007C95ED,
};

static void InstallEasePow(const char* ini)
{
    g_powAddr = VA_POW + g_delta;
    if (!GetPrivateProfileIntA("Fixes", "EnemyTimingFix", 1, ini)) return;   // InstallTimeSteps logs it
    unsigned n = 0;
    for (uintptr_t va : VA_SHARE_POW) n += RedirectPow("SharePow", va, &EasePow);
    for (uintptr_t va : VA_RATE_POW) n += RedirectPow("RatePow", va, &RatePow);
    for (uintptr_t va : VA_FORCE_POW) n += RedirectPow("ForcePow", va, &ForcePow);
    Log("Enemy and player eases: %u of %u with the right formula.", n, (unsigned)(_countof(VA_SHARE_POW) + _countof(VA_RATE_POW) + _countof(VA_FORCE_POW)));
}
