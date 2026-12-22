// Fade-out of flagged effects (blood and sparks thrown up by a hit): alpha and colour are multiplied by a constant once per update, not per
// unit of time. At 120 fps they are gone after half as long. The normal branch of the same functions uses the effect's time step; this
// one is for effects that ignore slow motion (flag 0x01000000 at +0x3C or 0x2000 at +0x30), so the exponent is the frame multiplier.
// constant -> constant ^ g_camScale; exactly the constant at 60 fps and with F9. See docs/RESEARCH.md section 39.
// The hooks run on the game's effect worker threads: they only read, and keep every general register.
static const uintptr_t VA_FADE_A = 0x00EFA037;   // particle fade 0x00EF9D70, ESI = effect: FLD [ESI+0x270], FLD [EDI+0xEC / 0xF0 / 0xF4]
static const uintptr_t VA_FADE_B = 0x00EE27AE;   // 0x00EE2540, EDI = effect: FLD [EAX+0x10] / FMUL [ECX+0xC]
static const uintptr_t VA_FADE_B_RGB = 0x00EE27D2;   // ... its colours, to the end of the function (EDI is popped inside: one hook)
static const uintptr_t VA_FADE_C = 0x009DA625;   // 0x009DA500, ESI = effect: FMUL [ESI+0x504]
static const uint8_t kFadeAAlphaOrig[] = { 0xD9, 0x86, 0x70, 0x02, 0x00, 0x00 };
static const uint8_t kFadeAROrig[]     = { 0xD9, 0x87, 0xEC, 0x00, 0x00, 0x00 };
static const uint8_t kFadeAGOrig[]     = { 0xD9, 0x87, 0xF0, 0x00, 0x00, 0x00 };
static const uint8_t kFadeABOrig[]     = { 0xD9, 0x87, 0xF4, 0x00, 0x00, 0x00 };
static const uint8_t kFadeBOrig[]      = { 0xD9, 0x40, 0x10, 0xD8, 0x49, 0x0C };
static const uint8_t kFadeBRgbOrig[]   = { 0xD9, 0x01, 0x5F, 0xD8, 0x8E, 0xEC, 0x00, 0x00, 0x00, 0xD9, 0x19, 0xD9, 0x86, 0xF0, 0x00, 0x00, 0x00, 0xD8, 0x49, 0x04,
                                           0xD9, 0x59, 0x04, 0xD9, 0x86, 0xF4, 0x00, 0x00, 0x00, 0x5E, 0xD8, 0x49, 0x08, 0xD9, 0x59, 0x08, 0x59, 0xC2, 0x10, 0x00 };
static const uint8_t kFadeCOrig[]      = { 0xD8, 0x8E, 0x04, 0x05, 0x00, 0x00 };

// ST0 = ST0 ^ g_camScale. Zero, negative and NaN stay as they are. Needs two free x87 slots.
extern "C" __declspec(naked) void FadePow()
{
    __asm {
        cmp   dword ptr [g_camScale], 0x3F800000   // 60 fps: the game's own value, bit for bit
        je    out1
        push  eax
        ftst
        fnstsw ax
        test  ah, 0x41
        jnz   out2
        fld   dword ptr [g_camScale]
        fxch  st(1)
        fyl2x                    // scale * log2(constant)
        fld   st(0)
        frndint
        fsub  st(1), st(0)       // ST1 = fraction, ST0 = whole part
        fxch  st(1)
        f2xm1
        fld1
        faddp st(1), st(0)
        fscale
        fstp  st(1)
    out2:
        pop   eax
    out1:
        ret
    }
}

// Effects with flag 0x10 at +0x6C are driven by a timeline and take a step of 1 per update in the game (0x009D59C0): left alone.
extern "C" __declspec(naked) void FadeAAlphaHook()
{
    __asm {
        fld   dword ptr [esi + 0x270]
        test  byte ptr [esi + 0x6C], 0x10
        jnz   done
        call  FadePow
    done:
        ret
    }
}
extern "C" __declspec(naked) void FadeARHook()
{
    __asm {
        fld   dword ptr [edi + 0xEC]
        test  byte ptr [esi + 0x6C], 0x10
        jnz   done
        call  FadePow
    done:
        ret
    }
}
extern "C" __declspec(naked) void FadeAGHook()
{
    __asm {
        fld   dword ptr [edi + 0xF0]
        test  byte ptr [esi + 0x6C], 0x10
        jnz   done
        call  FadePow
    done:
        ret
    }
}
extern "C" __declspec(naked) void FadeABHook()
{
    __asm {
        fld   dword ptr [edi + 0xF4]
        test  byte ptr [esi + 0x6C], 0x10
        jnz   done
        call  FadePow
    done:
        ret
    }
}
extern "C" __declspec(naked) void FadeBHook()
{
    __asm {
        fld   dword ptr [eax + 0x10]
        test  byte ptr [edi + 0x6C], 0x10
        jnz   done
        call  FadePow
    done:
        fmul  dword ptr [ecx + 0x0C]
        ret
    }
}
extern "C" __declspec(naked) void FadeBRgbHook()   // JMP: ECX = colour, ESI = data; ends the function itself (EAX = 1 is its result)
{
    __asm {
        fld   dword ptr [esi + 0xEC]
        test  byte ptr [edi + 0x6C], 0x10
        jnz   r
        call  FadePow
    r:
        fmul  dword ptr [ecx]
        fstp  dword ptr [ecx]
        fld   dword ptr [esi + 0xF0]
        test  byte ptr [edi + 0x6C], 0x10
        jnz   g
        call  FadePow
    g:
        fmul  dword ptr [ecx + 4]
        fstp  dword ptr [ecx + 4]
        fld   dword ptr [esi + 0xF4]
        test  byte ptr [edi + 0x6C], 0x10
        jnz   b
        call  FadePow
    b:
        fmul  dword ptr [ecx + 8]
        fstp  dword ptr [ecx + 8]
        pop   edi
        pop   esi
        pop   ecx
        ret   0x10
    }
}
extern "C" __declspec(naked) void FadeCHook()
{
    __asm {
        fld   dword ptr [esi + 0x504]
        test  byte ptr [esi + 0x6C], 0x10
        jnz   done
        call  FadePow
    done:
        fmulp st(1), st(0)
        ret
    }
}

static void InstallEffectFade(const char* ini)
{
    // EffectTimingFix already updates effects at 60 Hz: one multiplication per update is right there.
    if (GetPrivateProfileIntA("Fixes", "EffectTimingFix", 0, ini)) { Log("Effect fade-out: left to EffectTimingFix."); return; }
    bool ok = Matches("FadeAAlpha", VA_FADE_A, kFadeAAlphaOrig, sizeof kFadeAAlphaOrig);
    ok &= Matches("FadeAR", VA_FADE_A + 0x2E, kFadeAROrig, sizeof kFadeAROrig);
    ok &= Matches("FadeAG", VA_FADE_A + 0x40, kFadeAGOrig, sizeof kFadeAGOrig);
    ok &= Matches("FadeAB", VA_FADE_A + 0x52, kFadeABOrig, sizeof kFadeABOrig);
    ok &= Matches("FadeB", VA_FADE_B, kFadeBOrig, sizeof kFadeBOrig);
    ok &= Matches("FadeBRgb", VA_FADE_B_RGB, kFadeBRgbOrig, sizeof kFadeBRgbOrig);
    ok &= Matches("FadeC", VA_FADE_C, kFadeCOrig, sizeof kFadeCOrig);
    if (!ok) { Log("Effect fade-out: signatures do not match. Not applied."); return; }
    WriteCall(VA_FADE_A, &FadeAAlphaHook, sizeof kFadeAAlphaOrig);
    WriteCall(VA_FADE_A + 0x2E, &FadeARHook, sizeof kFadeAROrig);
    WriteCall(VA_FADE_A + 0x40, &FadeAGHook, sizeof kFadeAGOrig);
    WriteCall(VA_FADE_A + 0x52, &FadeABHook, sizeof kFadeABOrig);
    WriteCall(VA_FADE_B, &FadeBHook, sizeof kFadeBOrig);
    WriteJmp(VA_FADE_B_RGB, &FadeBRgbHook, 9);
    WriteCall(VA_FADE_C, &FadeCHook, sizeof kFadeCOrig);
    Log("Effect fade-out: blood and sparks of a hit fade in real time.");
}
