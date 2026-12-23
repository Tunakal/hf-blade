// Runs the code of src/stepspeed.inl like the game does: speed at the start, then speed * step per frame. Exit code 0 = pass.
// Build and run (x86): cl /nologo /O2 /EHsc /Fobuild\ /Febuild\test_stepspeed.exe tests\test_stepspeed.cpp && build\test_stepspeed.exe
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <initializer_list>
extern "C" { float g_camScale = 1.0f; int32_t g_ticksSlow = 1; }
static uintptr_t g_delta = 0;
static bool Matches(const char*, uintptr_t, const uint8_t*, size_t) { return true; }
static void Log(const char*, ...) {}
static void WriteCall(uintptr_t, const void*, size_t) {}
static void WriteBytes(uintptr_t, const void*, size_t) {}
#include "../src/stepspeed.inl"

static int bad = 0;
static void Check(const char* what, double got, double want, double tol)
{
    if (!(fabs(got - want) <= tol)) { ++bad; printf("FAIL %s: %.5f, expected %.5f\n", what, got, want); }
}
static uint8_t object[0x2000];
static float& F(int off) { return *reinterpret_cast<float*>(object + off); }
static float Call(void (*stub)(), float st0, bool push)   // push: the stub loads a new value on top of st0
{
    float r;
    uint32_t before, after;
    __asm {
        push esi
        fld  st0
        lea  esi, object
        cmp  esi, 0
        pushfd
        pop  before
        call stub
        pushfd
        pop  after
        pop  esi
        fstp r
    }
    if (push) __asm fstp st(0)
    if (before != after) { ++bad; printf("FAIL flags\n"); }
    return r;
}

// One frame of the wheel's roll as in 0x0053B9FC: acceleration, forward vector, half of the gap to it, position. Returns the way of `seconds`.
static double Roll(float m, double seconds, bool patched)
{
    double speed = 0, v = 0, x = 0;
    const double half = 1 - pow(0.5, m);           // section 44
    for (int i = 0, n = int(seconds * 60 / m + 0.5); i < n; ++i) {
        speed = (speed + 0.018 * m) * pow(0.98, m);
        const double forward = patched ? double(Call(&FmulStepNoMult, float(speed), false)) : speed * m;
        v += (forward - v) * half;
        x += v * m;
    }
    return x;
}
static void __declspec(naked) __fastcall Ground(void* wheel)   // ECX = object
{
    __asm {
        push esi
        push edi
        mov  esi, ecx
        mov  edi, 1
        call WheelGround
        pop  edi
        pop  esi
        ret
    }
}
static void __declspec(naked) RateStub() { __asm { __asm fld dword ptr [g_camScale] __asm ret } }

int main()
{
    for (float slow : { 1.0f, 0.5f }) for (float m : { 2.0f, 1.0f, 0.5f, 0.25f, 0.16667f }) {
        g_camScale = m;
        UpdateStepSpeed();
        const float step = F(0x910) = m * slow;
        Check("step on the stack", Call(&FldStepNoMult, 7.0f, true), slow, 1e-6);
        Check("Sam's lunge, 6 of 9 units", Call(&FmulStepNoMult, 6.0f / 9.0f, false), 6.0f / 9.0f * slow, 1e-6);
        Check("Sam pushed back", step * g_stepSpeed[0].now, 0.1 * slow, 1e-6);
        Check("fall", step * g_stepSpeed[1].now, -0.03 * slow, 1e-6);
        if (slow == 1.0f) {
            double v = 0.25;                       // 0.8 per 60 Hz frame, twelve of them
            for (int i = 0, n = int(12 / m + 0.5f); i < n; ++i) v *= double(step) * g_stepSpeed[2].now;
            Check("speed kept", v, 0.25 * pow(0.8, 12), 2e-4);
        }
        F(0x920) = 0.03f;
        Check("enemy jump", Call(&EnemyJump, step, false), 0.03 * slow * (2 + m) / 3, 1e-6);
    }
    // Monsoon's wheel: the same way as at 60 fps. Without the patch about a quarter of it at 240 fps
    g_camScale = 1.0f; F(0x910) = 1.0f; UpdateStepSpeed();
    const double way = Roll(1.0f, 1.5, true);
    for (float m : { 0.5f, 0.25f, 0.16667f }) {
        g_camScale = m; F(0x910) = m; UpdateStepSpeed();
        Check("wheel, way in 1.5 s", Roll(m, 1.5, true), way, way * 0.03);
        Check("wheel before the patch", Roll(m, 1.5, false), way * m, way * m * 0.05);
        double gap = 1;
        for (int i = 0, n = int(6 / m + 0.5f); i < n; ++i) gap *= 1 - g_stepSpeed[3].now;
        Check("wheel turning", gap, pow(0.7, 6), 2e-3);
    }
    for (int per : { 1, 4, 6 }) {              // frames per tick
        int& count = *reinterpret_cast<int*>(object + 0x18A4); int frames = 0, five = 0;
        for (count = 0; count <= 30; ++frames) { g_ticksSlow = frames % per == 0; Ground(object); five += count == 5; }
        Check("wheel on the ground, the sound", five, 1, 0);
        Check("wheel on the ground, frames", frames, 6 + 25 * per, per + 6);
    }
    g_unitRateAddr = reinterpret_cast<uintptr_t>(&RateStub);
    g_camScale = 0.25f;
    Check("stage objects", Call(&UnitRateNoMult, 7.0f, true), 1, 1e-6);
    // 60 fps and F9: exactly the game's values
    g_camScale = 1.0f; UpdateStepSpeed();
    for (const auto& c : g_stepSpeed) if (c.now != c.value) { ++bad; printf("FAIL constant at 60 fps\n"); }
    printf(bad ? "%d FAILED\n" : "step speeds: PASS\n", bad);
    return bad != 0;
}
