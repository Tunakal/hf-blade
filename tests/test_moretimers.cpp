// Runs the hooks of src/moretimers.inl outside the game, inside copies of the game's own steps. Exit code 0 = pass.
// Build and run (x86): cl /nologo /O2 /EHsc /Fobuild\ /Febuild\test_moretimers.exe tests\test_moretimers.cpp && build\test_moretimers.exe
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <initializer_list>
extern "C" { float g_camScale = 1.0f, g_viewerStep = 0.0f; int32_t g_counterStep = 1; }
static float g_uiScale = 1.0f;
static uintptr_t g_delta = 0;
static bool Matches(const char*, uintptr_t, const uint8_t*, size_t) { return false; }
static void Log(const char*, ...) {}
static void WriteCall(uintptr_t, const void*, size_t) {}
#include "../src/moretimers.inl"

static uint8_t obj[0x400];
static int32_t shown = 0;
static int bad = 0;
static int& I(int o) { return *reinterpret_cast<int*>(obj + o); }

static float BladeLeft(float v)
{
    float now = 0, one = 0; uint16_t sw = 0;
    __asm {
        fninit
        fld   v
        call  BladeLeftHook
        fstp  now
        fstp  one
        fnstsw sw
    }
    if (one != 1.0f || (sw & 0x3841)) { ++bad; printf("FAIL Blade Mode hook: %f below, x87 status %04X\n", one, sw); }
    return now;
}
static bool BarHold(bool hooked)   // true = the wait is over
{
    int over = 0, eaxOk = 0;
    __asm {
        push  esi
        lea   esi, obj
        mov   eax, 0x1234
        cmp   hooked, 0
        je    game
        call  BarHoldHook
        jne   out1
        jmp   end1
    game:
        dec   dword ptr [esi + 0xF0]
        jne   out1
    end1:
        mov   over, 1
    out1:
        cmp   eax, 0x1234
        jne   out2
        mov   eaxOk, 1
    out2:
        pop   esi
    }
    if (!eaxOk) { ++bad; printf("FAIL bar hook: EAX\n"); }
    return over != 0;
}
// One frame of the BP count: the game's step by size, then the hook at [ESP+0x10], the sign flag used like the game does
static void BpFrame()
{
    int edi0 = shown, a = abs(shown);
    int step = a > 10000 ? 1111 : a > 1000 ? 111 : a > 100 ? 11 : 1, sign = 0, eaxOk = 0;
    if (shown > 0) step = -step;
    __asm {
        push  edi
        push  ebx
        mov   edi, edi0
        mov   eax, step
        sub   esp, 0x14
        mov   dword ptr [esp + 0x10], eax
        mov   eax, 0x1234
        call  BpRollHook
        sets  bl
        add   esp, 0x14
        movzx ebx, bl
        mov   sign, ebx
        cmp   eax, 0x1234
        jne   o
        mov   eaxOk, 1
    o:
        mov   edi0, edi
        pop   ebx
        pop   edi
    }
    if (!eaxOk || shown != edi0 || (sign != 0) != (shown < 0)) { ++bad; printf("FAIL BP hook: value or flags\n"); }
    if ((step < 0 && shown < 0) || (step > 0 && shown > 0)) shown = 0;
}
template <class F> static float Frames(float m, F frame)
{
    double acc = 0, t = 0;
    while (t < 2000) {
        acc += m; g_counterStep = int(acc); acc -= g_counterStep; t += m;
        if (frame()) break;
    }
    return float(t);
}
int main()
{
    g_bpShown = uintptr_t(&shown);
    for (float m : { 1.0f, 0.5f, 0.4f, 0.25f, 0.1667f }) {
        g_camScale = m;
        float v = 10.0f, t = 0;
        while (v > 0.001f) { v = BladeLeft(v); t += m; }
        I(0xF0) = 45; const float hold = Frames(m, [] { return BarHold(true); });
        printf("mult %.3f: Blade Mode %.1f, bar wait %.1f, BP", m, t, hold);
        if (fabsf(t - 10) > 1 || fabsf(hold - 45) > 1) { ++bad; printf(" FAIL"); }
        for (int bp : { 90, -90, 4321, -4321, 25000 }) {
            shown = bp; const float g = Frames(1.0f, [] { BpFrame(); return shown == 0; });
            shown = bp; const float h = Frames(m, [] { BpFrame(); return shown == 0; });
            printf(" %.0f/%.0f", h, g);
            if (fabsf(h - g) > 1) { ++bad; printf(" FAIL"); }
        }
        printf(" frames\n");
    }
    for (int start : { 0, -3, 1, 2 }) for (int step : { 0, 1, 2 }) {   // odd starts: only a frame that reaches 0 ends the wait
        I(0xF0) = start; g_counterStep = step;
        const bool over = BarHold(true), want = start > 0 && step >= start;
        if (over != want) { ++bad; printf("FAIL bar start %d step %d\n", start, step); }
    }
    for (float ui : { 1.0f, 0.5f, 0.25f }) {
        g_uiScale = ui; UpdateMoreTimers();
        if (fabsf(g_viewerStep / ui - 0.0872665f) > 1e-6f) { ++bad; printf("FAIL viewer\n"); }
        // HUD bar from 100 to 40 (0x00CED021..): max(|d| * k, step), as timesteps.inl feeds it
        const float k = 1.0f - powf(0.9f, ui); float x = 100, t = 0;
        while (x > 40 && t < 500) { float s = fabsf(x - 40) * k; if (s < 0.5f * ui) s = 0.5f * ui; x -= s; if (x < 40) x = 40; t += ui; }
        printf("bar 100 -> 40 at ui scale %.2f: %.1f frames\n", ui, t);
        static float first = 0; if (ui == 1.0f) first = t; else if (fabsf(t - first) > 1.5f) { ++bad; printf("FAIL bar ease\n"); }
    }
    printf(bad ? "%d failures\n" : "more timers: PASS\n", bad);
    return bad != 0;
}
