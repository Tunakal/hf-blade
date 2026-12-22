// Runs the effect fade hooks (src/effectfade.inl) outside the game: values, registers and x87 stack. Exit code 0 = pass.
// Build and run (x86): cl /nologo /O2 /EHsc /Fobuild\ /Febuild\test_effectfade.exe tests\test_effectfade.cpp && build\test_effectfade.exe
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <initializer_list>
extern "C" float g_camScale = 1.0f;
static bool Matches(const char*, uintptr_t, const uint8_t*, size_t) { return false; }
static void Log(const char*, ...) {}
static void WriteCall(uintptr_t, const void*, size_t) {}
static void WriteJmp(uintptr_t, const void*, size_t) {}
#include "../src/effectfade.inl"

static uint8_t eff[0x600], data[0x200];
static float color[4], extra[8];
static uint32_t regs[4];
static float& F(uint8_t* p, int o) { return *reinterpret_cast<float*>(p + o); }
static int bad = 0;
static void Check(const char* what, float got, float want, float eps)
{
    const bool ok = eps == 0.0f ? got == want : fabsf(got - want) <= eps * fabsf(want) + 1e-9f;
    if (!ok) { ++bad; printf("FAIL %s: %.9g, expected %.9g\n", what, got, want); }
}
// Calls a stub with ESI/EDI/EAX/ECX set and one value already on the x87 stack; pops the result into out.
static float Call(void (*fn)(), void* pSi, void* pDi, void* pAx, void* pCx, float below)
{
    float result = 0, keep = 7.0f, left = 0; uint16_t sw = 0;
    __asm {
        pushad
        fninit
        fld   keep
        fld   below
        mov   ebx, fn
        mov   esi, pSi
        mov   edi, pDi
        mov   eax, pAx
        mov   ecx, pCx
        call  ebx
        mov   regs[0], esi
        mov   regs[4], edi
        mov   regs[8], eax
        mov   regs[12], ecx
        fstp  result
        fstp  left
        fnstsw sw
        popad
    }
    if (regs[0] != uint32_t(pSi) || regs[1] != uint32_t(pDi) || regs[2] != uint32_t(pAx) || regs[3] != uint32_t(pCx)) { ++bad; printf("FAIL registers\n"); }
    if (sw & 0x41) { ++bad; printf("FAIL x87 invalid or stack fault, status %04X\n", sw); }
    (void)left; (void)keep;
    return result;
}
static void CallRgb()   // like the end of 0x00EE2540: saved EDI, ESI, ECX on the stack, four arguments, ret 0x10
{
    uint32_t ok = 0; uint16_t sw = 0;
    __asm {
        pushad
        fninit
        mov   ebx, esp
        push  4
        push  3
        push  2
        push  1
        push  offset back
        push  0x33333333       // popped into ECX
        push  0x22222222       // ESI
        push  0x11111111       // EDI
        lea   ecx, color
        lea   esi, data
        lea   edi, eff
        mov   eax, 1
        jmp   FadeBRgbHook
    back:
        cmp   esp, ebx
        jne   no
        cmp   edi, 0x11111111
        jne   no
        cmp   esi, 0x22222222
        jne   no
        cmp   ecx, 0x33333333
        jne   no
        cmp   eax, 1
        jne   no
        mov   ok, 1
    no:
        mov   esp, ebx
        fnstsw sw
        popad
    }
    if (!ok) { ++bad; printf("FAIL colour hook: registers or stack\n"); }
    if (sw & 0x3841) { ++bad; printf("FAIL colour hook: x87 status %04X\n", sw); }
}
int main()
{
    const float ks[] = { 0.8f, 0.83f, 0.7f, 0.9f, 0.01f, 1.0f, 1.2f, 0.0f, -0.5f }, ms[] = { 1.0f, 0.5f, 0.4f, 0.1667f, 2.0f };
    for (float m : ms) for (float k : ks) for (int timeline = 0; timeline < 2; ++timeline) {
        g_camScale = m;
        eff[0x6C] = timeline ? 0x10 : 0;
        const float want = (timeline || m == 1.0f || k <= 0.0f) ? k : float(pow(double(k), double(m)));
        const float eps = want == k ? 0.0f : 1e-6f;
        F(eff, 0x270) = k; F(eff, 0x504) = k; extra[4] = k; color[3] = 0.6f;
        F(data, 0xEC) = k; F(data, 0xF0) = k * 0.9f; F(data, 0xF4) = k * 0.8f;
        const auto p = [&](float x) { return (timeline || m == 1.0f || x <= 0.0f) ? x : float(pow(double(x), double(m))); };
        // The loading hooks push a value: the caller's ST0 stays below it (the check for a stack fault covers it).
        struct { const char* n; void (*fn)(); float want; } a[] = { { "A alpha", &FadeAAlphaHook, want }, { "A r", &FadeARHook, p(F(data, 0xEC)) },
            { "A g", &FadeAGHook, p(F(data, 0xF0)) }, { "A b", &FadeABHook, p(F(data, 0xF4)) } };
        for (auto& t : a) Check(t.n, Call(t.fn, eff, data, &extra, color, 3.0f), t.want, eps);
        Check("B alpha", Call(&FadeBHook, data, eff, extra, color, 3.0f), want * 0.6f, 2e-6f);
        Check("C alpha", Call(&FadeCHook, eff, data, extra, color, 0.6f), want * 0.6f, 2e-6f);
        color[0] = 1.0f; color[1] = 0.5f; color[2] = 0.25f;
        CallRgb();
        Check("B r", color[0], p(F(data, 0xEC)), 2e-6f); Check("B g", color[1], 0.5f * p(F(data, 0xF0)), 2e-6f); Check("B b", color[2], 0.25f * p(F(data, 0xF4)), 2e-6f);
    }
    // Life until alpha < 0.01, in 60 Hz frames: EST 15 entry 10 (factor 0.80) lasts 21 fading frames at any rate
    for (float m : { 1.0f, 0.5f, 0.4f, 0.25f }) {
        g_camScale = m; eff[0x6C] = 0; F(eff, 0x270) = 0.8f;
        float alpha = 1.0f, t = 0.0f;
        while (alpha >= 0.01f) { alpha *= Call(&FadeAAlphaHook, eff, data, extra, color, 0.0f); t += m; }
        printf("mult %.2f: fades for %.1f frames\n", m, t);
        if (fabsf(t - 20.8f) > 1.0f) { ++bad; printf("FAIL life\n"); }
    }
    printf(bad ? "%d failures\n" : "effect fade: PASS\n", bad);
    return bad != 0;
}
