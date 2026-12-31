// Turns towards a target with the helpers' formulas and src/turnspeed.inl at several frame rates, and compares with 60 fps. Exit code 0 = pass.
// Build and run (x86): cl /nologo /O2 /EHsc /Fobuild\ /Febuild\test_turnspeed.exe tests\test_turnspeed.cpp && build\test_turnspeed.exe
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <initializer_list>
extern "C" { float g_camScale = 1.0f; int32_t g_ticksSlow = 1; }
static uintptr_t g_delta = 0;
static int bad = 0;
static uintptr_t site[256]; static const void* hook[256]; static int calls = 0, writes = 0;
static bool Matches(const char*, uintptr_t, const uint8_t*, size_t) { return true; }
static void Log(const char*, ...) {}
static void WriteCall(uintptr_t va, const void* t, size_t) { site[calls] = va; hook[calls++] = t; }
static void WriteBytes(uintptr_t, const void*, size_t) { ++writes; }
#include "../src/stepspeed.inl"
#include "../src/turnspeed.inl"

static void Check(const char* what, float m, double got, double want, double tol)
{ if (!(fabs(got - want) <= tol)) { ++bad; printf("FAIL %s, mult %.4f: %.5f, expected %.5f\n", what, m, got, want); } }

static double Turn(double angle, double to, double share, double limit)     // 0x00DDE210
{ double d = (to - angle) * share; return angle + (d > limit ? limit : d < -limit ? -limit : d); }

struct Bullet { double angle, step; };                                      // 0x00ACC460 on one axis
static void __fastcall FakeBullet(Bullet* b, void*, const float*, const float* to, float share, float limit, int step)
{ b->angle = Turn(b->angle, *to, step ? share * b->step : share, step ? limit * b->step : limit); }
static int __fastcall FakeAngle(void*, void*, float* out, float from, float to, float share, float, float limit)    // 0x00A8DB10
{ *out = float(Turn(from, to, share, limit)); return 0; }
static void __cdecl FakeSlerp(float* out, const float* from, const float* to, float share, int) { *out = *from + (*to - *from) * share; }

// Armstrong and others: 0x00A984B0 multiplies the share and the largest angle by the step; the caller did so with the largest angle already.
static uint8_t object[0x1000];
static float Limit(float k, bool fmul, bool patched)     // the caller's code with the hook in place of the FLD or FMUL [ESI+0x910]
{
    const float step = *reinterpret_cast<float*>(object + 0x910);
    if (!patched) return k * step;
    void (*stub)() = fmul ? &FmulStepNoMult : &FldStepNoMult;
    float r;
    if (fmul) __asm { push esi
        lea  esi, object
        fld  k
        call stub
        fstp r
        pop  esi }
    else __asm { push esi
        lea  esi, object
        call stub
        fmul k
        fstp r
        pop  esi }
    return r;
}
static double Attacker(float m, double slow, float share, float k, double ticks, bool fmul, bool patched)
{
    g_camScale = m;
    const double step = m * slow; *reinterpret_cast<float*>(object + 0x910) = float(step);
    double a = 0;
    for (int i = 0, n = int(ticks / m + 0.5); i < n; ++i) a = Turn(a, 2.5, share * step, Limit(k, fmul, patched) * step);
    return a;
}

int main()
{
    uint8_t* mem = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x400000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!mem) return 2;
    g_delta = uintptr_t(mem) - VA_ANGLE_TURN;
    auto jmp = [&](uintptr_t va, const void* to) { uint8_t* p = mem + (va - VA_ANGLE_TURN); p[0] = 0xE9; *reinterpret_cast<int32_t*>(p + 1) = int32_t(uintptr_t(to) - uintptr_t(p) - 5); };
    jmp(VA_BULLET_TURN, reinterpret_cast<const void*>(&FakeBullet)); jmp(VA_ANGLE_TURN, reinterpret_cast<const void*>(&FakeAngle)); jmp(VA_SLERP, reinterpret_cast<const void*>(&FakeSlerp));
    InstallTurnSpeed("");
    if (writes != 143 || calls != 124) { ++bad; printf("FAIL %d constants, %d calls\n", writes, calls); }
    auto at = [&](uintptr_t va) { for (int i = 0; i < calls; ++i) if (site[i] == va) return hook[i]; return static_cast<const void*>(nullptr); };
    typedef void(__fastcall* BulletHook)(Bullet*, void*, const float*, const float*, float, float, int);
    typedef int(__fastcall* AngleHook)(void*, void*, float*, float, float, float, float, float);
    typedef void(__cdecl* SlerpHook)(float*, const float*, const float*, float, int);

    // frames of `ticks` 60 Hz ticks with the constants, as the patched FLDs read them
    auto character = [](float m, int share, int limit, double ticks, bool patched) {
        g_camScale = m; UpdateTurnSpeed();
        const TurnConst &s = g_turnConst[share], &l = g_turnConst[limit];
        double a = 0;
        for (int i = 0, n = int(ticks / m + 0.5); i < n; ++i) a = Turn(a, 2.5, patched ? s.now : s.value, patched ? l.now : l.value);
        return a;
    };
    // slow = slow motion: it stays in the step and is not touched by the patch
    auto missile = [&](float m, uintptr_t va, int kind, double ticks, double slow, bool patched) {
        g_camScale = m;
        Bullet b = { 0, m * slow };
        const float to = 2.0f, r = float(b.step);
        for (int i = 0, n = int(ticks / m + 0.5); i < n; ++i) {
            const float share = kind ? powf(kind == 1 ? 0.08f : 0.11f, r) : 0.1f, limit = kind == 2 ? 0.0558505f : 0.0523599f * r;
            if (patched) reinterpret_cast<BulletHook>(at(va))(&b, nullptr, &to, &to, share, limit, 1); else FakeBullet(&b, nullptr, &to, &to, share, limit, 1);
        }
        return b.angle;
    };
    for (float m : { 1.0f, 0.5f, 0.25f, 1 / 6.0f }) {
        for (int i = 0; i < 7; ++i) for (int l = 7; l < 13; ++l) for (int t : { 3, 12, 40 }) {
            const double want = character(1, i, l, t, false);
            Check("character", m, character(m, i, l, t, true), want, m == 1.0f ? 0 : 0.03);
        }
        for (double slow : { 1.0, 0.25 }) for (int t : { 12, 48, 120 }) {
            for (uintptr_t va : VA_BULLET_TURN_CALLS) Check("missile", m, missile(m, va, 0, t, slow, true), missile(1, va, 0, t, slow, false), m == 1.0f ? 0 : 0.03);
            Check("missile, 0.08 ^ step", m, missile(m, 0x00AD4694, 1, t, slow, true), missile(1, 0x00AD4694, 1, t, slow, false), m == 1.0f ? 0 : 0.03);
            Check("missile, 0.11 ^ step", m, missile(m, 0x00ADB84C, 2, t, slow, true), missile(1, 0x00ADB84C, 2, t, slow, false), m == 1.0f ? 0 : 0.03);
        }
        for (double slow : { 1.0, 0.25 }) for (int t : { 6, 20, 60 }) for (bool fmul : { false, true })
            for (float k : { 0.0698132f, 0.10472f, 0.279253f, 0.558505f }) for (float share : { 0.1f, 0.3f })
                Check("attacker", m, Attacker(m, slow, share, k, t, fmul, true), Attacker(1, slow, share, k, t, fmul, false), m == 1.0f ? 1e-6 : 0.09);
        for (int t : { 2, 6, 20 }) {
            float a = 0, w = 0, p = 0, q = 0; const float to = 2.0f, pto = 1.0f;
            g_camScale = m;
            for (int i = 0, n = int(t / m + 0.5f); i < n; ++i) reinterpret_cast<AngleHook>(at(0x00B00A90))(nullptr, nullptr, &a, a, to, powf(0.3f, m), 0, 0.261799f);
            for (int i = 0; i < t; ++i) FakeAngle(nullptr, nullptr, &w, w, to, 0.3f, 0, 0.261799f);
            Check("angle, 0.3 ^ step", m, a, w, m == 1.0f ? 0 : 0.04);
            for (int i = 0, n = int(t / m + 0.5f); i < n; ++i) reinterpret_cast<SlerpHook>(at(0x0089907B))(&p, &p, &pto, 0.2f, 5);
            for (int i = 0; i < t; ++i) FakeSlerp(&q, &q, &pto, 0.2f, 5);
            Check("slerp", m, p, q, 1e-4);
            float full = 0; reinterpret_cast<SlerpHook>(at(0x00C00481))(&full, &full, &pto, 1.0f, 5); Check("slerp, whole way", m, full, 1, 0);
        }
    }
    // The faults themselves, at 240 fps
    if (character(0.25f, 0, 12, 6, false) < character(1, 0, 12, 6, false) * 1.5) { ++bad; printf("FAIL: an unpatched character should turn too fast\n"); }
    if (missile(0.25f, 0x00AD5019, 0, 24, 1, false) > missile(1, 0x00AD5019, 0, 24, 1, false) * 0.4) { ++bad; printf("FAIL: an unpatched missile should turn too slowly\n"); }
    if (Attacker(0.25f, 1, 0.2f, 0.10472f, 20, false, false) > Attacker(1, 1, 0.2f, 0.10472f, 20, false, false) * 0.3) { ++bad; printf("FAIL: an unpatched attacker should turn too slowly\n"); }
    printf("Armstrong's grab, 20 ticks, 240 fps: %.2f rad with the patch, %.2f without, %.2f at 60 fps\n", Attacker(0.25f, 1, 0.2f, 0.10472f, 20, false, true),
           Attacker(0.25f, 1, 0.2f, 0.10472f, 20, false, false), Attacker(1, 1, 0.2f, 0.10472f, 20, false, false));
    printf(bad ? "RESULT: FAIL (%d)\n" : "turn speeds: PASS\n", bad);
    return bad != 0;
}
