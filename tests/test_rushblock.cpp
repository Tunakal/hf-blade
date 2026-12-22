// Runs the hooks for GEKKO's charge (src/rushblock.inl) outside the game, inside a copy of the game's own steps. Exit code 0 = pass.
// Build and run (x86): cl /nologo /O2 /EHsc /Fobuild\ /Febuild\test_rushblock.exe tests\test_rushblock.cpp && build\test_rushblock.exe
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <initializer_list>
extern "C" { float g_camScale = 1.0f; int32_t g_ticksDecay = 1, g_ticksSlow = 1; }
static uintptr_t g_delta = 0;
static bool Matches(const char*, uintptr_t, const uint8_t*, size_t) { return false; }
static void Log(const char*, ...) {}
static void WriteCall(uintptr_t, const void*, size_t) {}
static void WriteBytes(uintptr_t, const void*, size_t) {}
template <class T> static T* At(uintptr_t va) { return reinterpret_cast<T*>(va); }
#include "../src/rushblock.inl"

static uint8_t obj[0x1000];
static int& I(int o) { return *reinterpret_cast<int*>(obj + o); }
static int bad = 0;

static void Hooked(int press)   // 0x00B65137..0x00B65184
{
    __asm {
        pushad
        lea   esi, obj
        mov   eax, dword ptr [esi + 0x944]
        call  RushDrainEax
        mov   ecx, dword ptr [esi + 0x940]
        add   ecx, press
        mov   dword ptr [esi + 0x940], ecx
        mov   ecx, dword ptr [esi + 0x948]
        call  RushTimerEcx
        test  ecx, ecx
        jne   done
        inc   eax
        mov   dword ptr [esi + 0x948], 0x5A
        mov   dword ptr [esi + 0x944], eax
    done:
        popad
    }
}
static void HookedCopy(int press)   // 0x00742F07..0x00742F6B
{
    __asm {
        pushad
        lea   esi, obj
        mov   ecx, dword ptr [esi + 0x944]
        call  RushDrainEcx
        cmp   ecx, dword ptr [esi + 0x944]
        jne   broken
        mov   eax, press
        add   dword ptr [esi + 0x940], eax
        mov   eax, dword ptr [esi + 0x948]
        call  RushTimerEax
        test  eax, eax
        jne   done
        inc   dword ptr [esi + 0x944]
        mov   dword ptr [esi + 0x948], 0x5A
        jmp   done
    broken:
        inc   bad
    done:
        popad
    }
}
static void Vanilla(int press)
{
    I(0x940) -= I(0x944);
    I(0x940) += press;
    if (I(0x948)-- == 0) { I(0x948) = 0x5A; ++I(0x944); }
}
struct Result { float frames; int gauge, loss; };
// Until the gauge is lost, won or 20 s are over; pressEvery in 60 Hz frames (0 = never)
static Result Run(void (*step)(int), float m, float pressEvery)
{
    I(0x940) = 100; I(0x944) = 2; I(0x948) = 0x168;
    double acc = 0, t = 0, next = pressEvery;
    while (t < 1200) {
        acc += m;
        const int ticks = int(acc);
        acc -= ticks;
        g_ticksDecay = g_ticksSlow = ticks;
        t += m;
        int press = 0;
        if (pressEvery > 0 && t >= next) { press = 30; next += pressEvery; }
        step(press);
        if (I(0x940) < 0 || I(0x940) > 400) break;
    }
    return { float(t), I(0x940), I(0x944) };
}
int main()
{
    for (float every : { 0.0f, 6.0f, 9.0f, 11.0f, 13.0f, 14.5f, 20.0f }) {
        const Result v = Run(&Vanilla, 1.0f, every);
        for (auto step : { &Hooked, &HookedCopy }) for (float m : { 1.0f, 0.5f, 0.4f, 0.25f, 0.1667f }) {
            const Result h = Run(step, m, every);
            const bool same = m == 1.0f ? h.frames == v.frames && h.gauge == v.gauge && h.loss == v.loss
                                        : fabsf(h.frames - v.frames) <= 2.0f && (h.gauge < 0) == (v.gauge < 0) && h.loss == v.loss;
            if (!same) { ++bad; printf("FAIL press every %.1f, mult %.3f: %.1f frames gauge %d loss %d, game %.1f %d %d\n", every, m, h.frames, h.gauge, h.loss, v.frames, v.gauge, v.loss); }
        }
        const Result old = Run(&Vanilla, 0.25f, every);
        printf("press every %4.1f frames: 60 fps %6.1f frames %s | 240 fps before %6.1f %s, now %6.1f\n", every, v.frames, v.gauge < 0 ? "lost" : "won ",
               old.frames, old.gauge < 0 ? "lost" : "won ", Run(&Hooked, 0.25f, every).frames);
    }
    for (float m : { 1.0f, 0.5f, 0.25f }) {   // shown gauge after 12 original frames
        g_camScale = m; UpdateRushBlock();
        float x = 0; for (int i = 0; i < int(12 / m); ++i) x += (1 - x) * 1.3f * g_rushEase;
        const float want = 1 - powf(0.87f, 12);
        if (fabsf(x - want) > 1e-4f) { ++bad; printf("FAIL ease %.5f, expected %.5f\n", x, want); }
    }
    printf(bad ? "%d failures\n" : "rush block: PASS\n", bad);
    return bad != 0;
}
