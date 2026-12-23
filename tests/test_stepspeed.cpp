// Runs the code of src/stepspeed.inl like the game does: speed at the start, then speed * step per frame. Exit code 0 = pass.
// Build and run (x86): cl /nologo /O2 /EHsc /Fobuild\ /Febuild\test_stepspeed.exe tests\test_stepspeed.cpp && build\test_stepspeed.exe
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <initializer_list>
extern "C" { float g_camScale = 1.0f; }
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
static uint8_t object[0x1000];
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
    // 60 fps and F9: exactly the game's values
    g_camScale = 1.0f; UpdateStepSpeed();
    for (const auto& c : g_stepSpeed) if (c.now != c.value) { ++bad; printf("FAIL constant at 60 fps\n"); }
    printf(bad ? "%d FAILED\n" : "step speeds: PASS\n", bad);
    return bad != 0;
}
