// Runs the functions of src/easepow.inl and the hooks of src/cameraease.inl outside the game: the gap left after some 60 Hz frames must not depend on the frame rate. Exit code 0 = pass.
// Build and run (x86): cl /nologo /O2 /EHsc /Fobuild\ /Febuild\test_cameraease.exe tests\test_cameraease.cpp && build\test_cameraease.exe
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <initializer_list>
extern "C" { float g_camScale = 1.0f; }
static uintptr_t g_delta = 0;
static bool Matches(const char*, uintptr_t, const uint8_t*, size_t) { return false; }
static void Log(const char*, ...) {}
static void WriteCall(uintptr_t, const void*, size_t) {}
#include "../src/easepow.inl"
#include "../src/cameraease.inl"

static int bad = 0;
static uint8_t obj[0x1000];
static float& F(int at) { return *reinterpret_cast<float*>(obj + at); }
static void Check(const char* what, double a, double b, double got, double want, double tol)
{
    if (!(fabs(got - want) <= tol)) { ++bad; printf("FAIL %s (%.4f, %.4f): %.8f, expected %.8f\n", what, a, b, got, want); }
}
extern "C" __declspec(naked) void GamePow()   // like 0x00FDC1F0 for positive bases
{
    __asm {
        fxch  st(1)
        fyl2x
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
static double Pow(float k, float e, void (*pow60)() = &EasePow)   // with five values below the input: at most 8 slots may be used
{
    double r = 0; int intact = 0; float five = 5.0f;
    __asm {
        pushad
        fldz
        fldz
        fldz
        fldz
        fld   five
        mov   eax, 0x1234
        fld   k
        fld   e
        call  pow60
        fstp  r
        fcomp five
        mov   ebx, eax
        fnstsw ax
        sahf
        jne   no
        cmp   ebx, 0x1234
        jne   no
        mov   intact, 1
    no:
        fstp  st(0)
        fstp  st(0)
        fstp  st(0)
        fstp  st(0)
        popad
    }
    if (!intact) { ++bad; printf("FAIL registers changed (%.3f, %.3f)\n", k, e); }
    return r;
}
static void Points(void (*hook)(), float out[2])
{
    float a = 0, b = 0;
    __asm {
        pushad
        lea   edi, obj
        lea   ecx, obj
        call  hook
        fstp  b
        fstp  a
        popad
    }
    out[0] = a; out[1] = b;
}
static float Pitch(float gap, float k, float base)   // ST0 = gap, ST1 = other, ST2 = base; the share is at [ESP+0x14] of the caller
{
    float r = 0, other = 7, x = 0;
    __asm {
        pushad
        fld   base
        fld   other
        fld   gap
        mov   eax, k
        sub   esp, 0x18
        mov   dword ptr [esp + 0x14], eax
        call  LockPitchHook
        add   esp, 0x18
        fstp  x
        fstp  r
        popad
    }
    Check("lock-on pitch, other value", gap, k, x, 7, 0);
    return r;
}
static float One(void (*hook)(), float st0)
{
    float r = 0;
    __asm {
        pushad
        lea   esi, obj
        fld   st0
        call  hook
        fstp  r
        popad
    }
    return r;
}
static float Motion()
{
    float r = 0;
    __asm {
        pushad
        lea   esi, obj
        call  MotionCamHook
        fstp  r
        popad
    }
    return r;
}

int main()
{
    g_powAddr = reinterpret_cast<uintptr_t>(&GamePow);
    for (float m : { 1.0f, 2.0f, 0.5f, 0.4f, 0.25f, 1.0f / 6, 0.025f }) {
        g_camScale = m;
        for (float k : { 0.04f, 0.05f, 0.1f, 0.2f, 0.3f, 0.5f, 0.6f, 0.94f, 0.96f }) {
            const double s = Pow(k, m);
            Check("share", k, m, pow(1 - s, 1 / m), 1.0 - k, 1e-6);
            if (m == 1.0f) Check("60 fps", k, m, s, k, 1e-7);
            F(0x1C) = k; F(0x20) = 0.7f;
            float p[2];
            for (auto h : { &BattlePointHook, &FreePointHook }) { Points(h, p); Check("point", k, m, pow(1 - p[0], 1 / m), 1 - k, 1e-4); Check("height", k, m, pow(1 - p[1], 1 / m), 0.3, 1e-4); }
            Check("lock-on pitch", k, m, Pitch(2, k, 3), 3 + 2 * s, 1e-5);
            F(0x6E0) = k; Check("auto pitch", k, m, One(&AutoPitchHook, 2), 2 * s, 1e-5);
        }
        Check("share 1", 1, m, Pow(1.0f, m), 1, 1e-7);              // the game's own
        Check("share 1.5", 1.5, m, Pow(1.5f, m), pow(1.5, m), 1e-6);
        F(0x7C0) = 120; Check("height blend", m, 0, One(&HeightBlendHook, 1), 120 - m, 1e-4);
        F(0xF0) = 10; Check("animation time", m, 0, Motion(), 10 + m, 1e-5);
    }
    // Slow motion s: the same as the game at 60 fps, where the step is s
    for (float m : { 0.5f, 0.4f, 0.25f, 1.0f / 6 }) for (float s : { 1.0f, 0.3f, 0.05f }) for (float k : { 0.02f, 0.08f, 0.3f, 0.6f }) {
        g_camScale = m;
        const double at60 = pow(double(k), double(s));
        Check("share, slow motion", k, m * s, pow(1 - Pow(k, m * s), 1 / m), 1 - at60, 1e-5);
        Check("force", k, m * s, Pow(k, m * s, &ForcePow), at60, 1e-5);
        Check("rate", k, m * s, pow(1 - Pow(k, m * s, &RatePow) * m * s, 1 / m), 1 - at60 * s, 1e-5);
    }
    for (auto f : { &EasePow, &ForcePow, &RatePow }) {
        g_camScale = 1; Check("60 fps", 0.3, 0.4, Pow(0.3f, 0.4f, f), pow(0.3, 0.4), 1e-6);   // also F9
        g_camScale = 0.25f; Check("k above 1", 1.5, 0.25, Pow(1.5f, 0.25f, f), pow(1.5, 0.25), 1e-6); Check("step 0", 0.3, 0, Pow(0.3f, 0, f), 1, 1e-6);
    }
    printf("force of 0.02 at 240 fps: before %.2f, now %.2f\n", pow(0.02, 0.25), Pow(0.02f, 0.25f, &ForcePow));
    for (float k : { 0.08f, 0.2f, 0.3f }) {
        double now = 1, old = 1, sixty = 1;
        for (int i = 0; i < 2; ++i) sixty *= 1 - k;
        for (int i = 0; i < 8; ++i) { now *= 1 - Pow(k, 0.25f); old *= 1 - pow(k, 0.25); }
        printf("k %.2f, way done after 33 ms: 60 fps %.1f%%, 240 fps before %.2f%%, now %.1f%%\n", k, 100 * (1 - sixty), 100 * (1 - old), 100 * (1 - now));
    }
    printf(bad ? "%d failures\n" : "camera ease: PASS\n", bad);
    return bad != 0;
}
