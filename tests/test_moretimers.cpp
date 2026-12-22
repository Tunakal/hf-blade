// Runs the hooks of src/moretimers.inl outside the game, inside copies of the game's own steps. Exit code 0 = pass.
// Build and run (x86): cl /nologo /O2 /EHsc /Fobuild\ /Febuild\test_moretimers.exe tests\test_moretimers.cpp && build\test_moretimers.exe
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <initializer_list>
extern "C" { float g_camScale = 1.0f, g_viewerStep = 0.0f; int32_t g_counterStep = 1, g_ticksSlow = 1; }
static float g_uiScale = 1.0f;
static uintptr_t g_delta = 0;
static bool Matches(const char*, uintptr_t, const uint8_t*, size_t) { return false; }
static void Log(const char*, ...) {}
static void WriteCall(uintptr_t, const void*, size_t) {}
static void WriteBytes(uintptr_t, const void*, size_t) {}
template <class T> static T* At(uintptr_t va) { return reinterpret_cast<T*>(va); }
extern "C" { uintptr_t g_multPtr = 0, g_lerpWorldResume = 0, g_lerpPlayerResume = 0; }
#include "../src/slowramp.inl"
#include "../src/moretimers.inl"
#include "../src/intcounters.inl"
#include "../src/uicounters.inl"

static uint8_t obj[0x4000];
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
// Section 42. Each function is one frame of the game's code around the hook; true = the wait is over.
static float& F(int o) { return *reinterpret_cast<float*>(obj + o); }
static bool PartWait()
{
    int over = 0;
    __asm {
        push  esi
        lea   esi, obj
        call  PartWaitHook
        jmp   fell              // the hook returns here only at the end of the wait
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        jmp   out1
    fell:
        mov   over, 1
    out1:
        pop   esi
    }
    return over != 0;
}
static bool Marker(int limit)
{
    int over = 0;
    __asm {
        push  esi
        lea   esi, obj
        mov   eax, limit
        call  MarkerWaitHook
        jle   o
        mov   over, 1
    o:
        pop   esi
    }
    return over != 0;
}
static bool Trail(int limit)
{
    int now = 0;
    __asm {
        push  ebx
        lea   ebx, obj
        mov   eax, 1
        call  TrailStepHook
        mov   now, eax
        pop   ebx
    }
    if (now != I(0x18)) { ++bad; printf("FAIL trail: EAX\n"); }
    if (limit > now) return false;
    I(0x18) = 0;
    return true;
}
static bool PromptHide()
{
    int minus = 0;
    __asm {
        call  PromptHideHook
        jns   o
        mov   minus, 1
    o:
    }
    if (minus) I(0x20) = 0;
    return I(0x20) == 0;
}
static bool HideDown()   // DEC EAX; MOV; JNS
{
    int now = I(0x200), minus = 0;
    if (!now) return true;
    __asm {
        lea   ecx, obj
        mov   eax, now
        dec   eax
        call  UiDown200
        jns   o
        mov   minus, 1
    o:
    }
    if (minus) I(0x200) = 0;
    return false;
}
static float MenuFade(float v)
{
    float now = 0, one = 0; uint16_t sw = 0;
    __asm {
        fninit
        fld   v
        call  MenuFadeHook
        fstp  now
        fstp  one
        fnstsw sw
    }
    if (one != 1.0f || (sw & 0x3841)) { ++bad; printf("FAIL menu fade: stack\n"); }
    return now;
}
static bool PieceWait()   // 1.0 stays below the result
{
    float now = 0, one = 0; uint16_t sw = 0;
    __asm {
        push  esi
        lea   esi, obj
        fninit
        fld1
        fld   dword ptr [esi + 0x94C]
        call  PieceWait94C
        fstp  now
        fstp  one
        fnstsw sw
        pop   esi
    }
    if (one != 1.0f || now != F(0x94C) || (sw & 0x3841)) { ++bad; printf("FAIL piece wait: stack\n"); }
    return now <= 0;
}
static bool ActWait()   // em0010 0x00b3af80: 1 when the limit is met
{
    int over = 0;
    __asm {
        push  esi
        lea   esi, obj
        call  fn
        mov   over, eax
        pop   esi
        jmp   done
    fn:
        push  esi
        call  CounterUp1ACC
        mov   eax, dword ptr [esi + 0x1ACC]
        cmp   eax, dword ptr [esi + 0x1AC8]
        je    hit
        xor   eax, eax
        pop   esi
        ret
    hit:
        mov   eax, 1
        pop   esi
        ret
    done:
    }
    return over != 0;
}
extern "C" __declspec(naked) void JustRet() { __asm { ret } }
static float Ramp(float v, float target, bool player)   // v + (target - v) * k, k = 0.1
{
    float d = target - v, r = 0; uint16_t sw = 0; int regs = 0;
    F(0x3430) = 0.1f;
    __asm {
        push  esi
        lea   esi, obj
        fninit
        fld   d
        mov   eax, 1
        mov   ecx, 2
        mov   edx, 4
        cmp   player, 0
        jne   p
        call  LerpWorldHook
        jmp   got
    p:
        call  LerpPlayerHook
    got:
        add   eax, ecx
        add   eax, edx
        mov   regs, eax
        fstp  r
        fnstsw sw
        pop   esi
    }
    if (regs != 7 || (sw & 0x3841)) { ++bad; printf("FAIL ramp: registers or stack\n"); }
    return v + r;
}
// Called through this pointer: the hook uses xmm registers, which the compiler does not see in the inline assembly of Ramp.
static float (*volatile ramp)(float, float, bool) = Ramp;
static bool StickHold()   // MOV EAX; TEST; JS; DEC; MOV
{
    __asm {
        push  ebx
        lea   ebx, obj
        mov   eax, dword ptr [ebx + 0x37E8]
        dec   eax
        call  CounterDown37E8
        pop   ebx
    }
    return I(0x37E8) <= 0;
}
static float px, py;
static void Panel(float tx, float ty)
{
    float dist = fabsf(tx - px), sx = 0, sy = 0, one = 0, a = 0, b = 0; uint16_t sw = 0;
    F(0x104) = py;
    __asm {
        push  esi
        lea   esi, obj
        fninit
        fld   tx
        fld   ty
        fld   dist
        call  PanelStepHook
        fstp  one
        fstp  sy
        fstp  sx
        fstp  a
        fstp  b
        fnstsw sw
        pop   esi
    }
    if (one != 1.0f || a != ty || b != tx || (sw & 0x3841)) { ++bad; printf("FAIL panel: stack\n"); }
    px = px < tx ? min(px + sx, tx) : max(px - sx, tx);
    py = py < ty ? min(py + sy, ty) : max(py - sy, ty);
}
static void Section42(float m)
{
    const auto check = [m](const char* what, float t, float want, float tol = 1.01f) {
        printf(" %s %.1f", what, t);
        if (fabsf(t - want) > tol) { ++bad; printf(" FAIL (%.1f)", want); }
    };
    printf("mult %.3f:", m);
    g_camScale = g_uiScale = m; UpdateMoreTimers();
    g_promptHide = uintptr_t(obj + 0x20);
    I(0x14) = 240;   check("part", Frames(m, PartWait), 240);
    I(0x6C) = 0;     check("marker", Frames(m, [] { return Marker(30); }), 31);
    I(0x18) = 0;     check("trail", Frames(m, [] { return Trail(3); }), 3);
    I(0x20) = 10;    check("prompt", Frames(m, PromptHide), 10);
    I(0x200) = 5;    check("hide", Frames(m, HideDown), 5 + m);
    F(0x94C) = 30;   check("piece", Frames(m, PieceWait), 30);
    I(0x1ACC) = 0; I(0x1AC8) = 45;
    check("act", Frames(m, [] { g_ticksSlow = g_counterStep; return ActWait(); }), 45);
    static float f; f = 0; check("fade", Frames(m, [] { f = MenuFade(f); return f > 9.999f; }), 10);
    px = 0; py = 300;
    check("panel", Frames(m, [] { Panel(200, 40); return px == 200 && py == 40; }), 42, 2.5f);
    I(0x37E8) = 20;  check("stick", Frames(m, [] { g_ticksSlow = g_counterStep; return StickHold(); }), 20);
    static float mult; mult = m; g_multPtr = uintptr_t(&mult);
    g_lerpWorldResume = g_lerpPlayerResume = uintptr_t(&JustRet);
    for (bool player : { false, true }) {   // 1.0 to 0.1 for 12 frames of 60 fps: the same value at every rate
        float v = 1.0f, t = 0;
        while (t < 11.999f) { v = ramp(v, 0.1f, player); t += m; }
        const float want = 0.1f + 0.9f * powf(0.9f, t);
        printf(" ramp %.4f", v);
        if (fabsf(v - want) > 1e-4f) { ++bad; printf(" FAIL (%.4f)", want); }
    }
    printf(" frames\n");
}
int main()
{
    for (float m : { 1.0f, 0.5f, 0.4f, 0.25f, 0.1667f }) Section42(m);
    for (int start : { 0, -3 }) for (int step : { 0, 1, 2 }) {
        I(0x14) = start; g_counterStep = step;
        if (PartWait()) { ++bad; printf("FAIL part start %d step %d\n", start, step); }
    }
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
    // Camera transition (0x00DD01B1): counter += 0.85 * rate * rate + 0.15 per frame, rate = getRate() = mult * slow-motion
    for (float slow : { 1.0f, 0.5f, 0.1f }) for (float m : { 1.0f, 0.5f, 0.25f, 0.1667f }) {
        const float rate = m * slow; float c = 0, t = 0;
        while (c < 30 && t < 1000) { c += (0.85f / m) * rate * rate + 0.15f * m; t += m; }
        const float want = 30 / (0.85f * slow * slow + 0.15f);
        if (fabsf(t - want) > 1.01f) { ++bad; printf("FAIL camera transition: slow %.1f mult %.3f: %.1f, not %.1f frames\n", slow, m, t, want); }
    }
    printf(bad ? "%d failures\n" : "more timers: PASS\n", bad);
    return bad != 0;
}
