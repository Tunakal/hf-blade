// Interface animations whose angle jumps from one original frame to the next ([General] CounterFix, GitHub issue 4). See docs/RESEARCH.md section 69.
// 0x00CABEC0 draws a straight line between two keys. Some keys are one 60 Hz frame apart and jump: a line of the loading symbol turns from 180 to
// -179.5 degrees. At 60 fps nothing in between is ever drawn. Above it the line swept through all angles. Such an angle now keeps the old value
// until the next key, as at 60 fps. Jumps of a place are left alone: no fault was seen from them. Key: float time in seconds, uint16 value. Track: +0x08 channel (0-2 place, 3-5 turn), +0x0C base, +0x10 factor.
static const uintptr_t VA_UI_CURVE = 0x00CABFAD;                                 // FMUL [EAX+0x10]; FADD [EAX+0x0C]: value of the second key
static const uint8_t kUiCurveOrig[] = { 0xD8, 0x48, 0x10, 0xD8, 0x40, 0x0C };
extern "C" {
    float g_uiCurveGap = 0.02f;                                                  // one frame is 0.0167
    float g_uiCurveNear = 0.001f;                                                // this close to the next key counts as there: sums of steps are not exact
    float g_uiCurveJump = 2.0f;                                                  // radians
}
// In: EDX + ECX * 8 = second key, ST0 = its raw value, ST1 = value of the first key, ST2 = time. EAX is not used behind this.
extern "C" __declspec(naked) void UiCurveHook()
{
    __asm {
        fmul  dword ptr [eax + 0x10]
        fadd  dword ptr [eax + 0x0C]
        push  ebx
        mov   ebx, dword ptr [eax + 0x08]
        sub   ebx, 3
        cmp   ebx, 2
        ja    done
        fld   dword ptr [edx + ecx * 8]
        fsub  dword ptr [edx + ecx * 8 - 8]
        fcomp dword ptr [g_uiCurveGap]
        fnstsw ax
        test  ah, 1
        jz    done
        fld   st(0)
        fsub  st(0), st(2)
        fabs
        fcomp dword ptr [g_uiCurveJump]
        fnstsw ax
        test  ah, 0x41
        jnz   done
        fld   dword ptr [edx + ecx * 8]
        fsub  st(0), st(3)
        fcomp dword ptr [g_uiCurveNear]
        fnstsw ax
        test  ah, 1
        jnz   there
        fstp  st(0)
        fld   st(0)
        jmp   done
    there:
        fst   st(1)
    done:
        pop   ebx
        ret
    }
}
static void InstallUiCurves(const char* ini)
{
    if (!GetPrivateProfileIntA("General", "CounterFix", 1, ini)) return;
    if (!Matches("UiCurve", VA_UI_CURVE, kUiCurveOrig, sizeof kUiCurveOrig)) return;
    WriteCall(VA_UI_CURVE, reinterpret_cast<const void*>(&UiCurveHook), sizeof kUiCurveOrig);
    Log("Interface animations: jumps of an angle are not drawn in between.");
}
