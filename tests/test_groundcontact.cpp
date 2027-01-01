// Runs the hooks of src/groundcontact.inl outside the game and compares a 60 Hz tick at several frame rates. Exit code 0 = pass.
// Build and run (x86): cl /nologo /O2 /EHsc /Fobuild\ /Febuild\test_groundcontact.exe tests\test_groundcontact.cpp && build\test_groundcontact.exe
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <initializer_list>
extern "C" { float g_camScale = 1.0f; int32_t g_ticksSlow = 1; }
static uintptr_t g_delta = 0;
static bool Matches(const char*, uintptr_t, const uint8_t*, size_t) { return false; }
static void Log(const char*, ...) {}
static void WriteCall(uintptr_t, const void*, size_t) {}
static void WriteJmp(uintptr_t, const void*, size_t) {}
static void WriteBytes(uintptr_t, const void*, size_t) {}
template <class T> static T* At(uintptr_t va) { return reinterpret_cast<T*>(va); }
#include "../src/effectfade.inl"
#include "../src/groundcontact.inl"

static uint8_t player[0x5000], proxy[0x200], param[0x200];
static float moved[4];
static int bad = 0;
static float& F(uint8_t* o, int at) { return *reinterpret_cast<float*>(o + at); }
static int& I(uint8_t* o, int at) { return *reinterpret_cast<int*>(o + at); }
static void Check(const char* what, float m, double got, double want, double tol)
{
    if (fabs(got - want) > tol) { ++bad; printf("FAIL %s, mult %.4f: %.6f, expected %.6f\n", what, m, got, want); }
}
extern "C" __declspec(naked) void FakeSetMove()   // like 0x008E0C00: thiscall, one argument
{
    __asm {
        mov   eax, dword ptr [esp + 4]
        fld   dword ptr [eax + 4]
        fstp  dword ptr [moved + 4]
        ret   4
    }
}
static uint32_t Push(float* move)   // returns the x87 tag bits in use afterwards
{
    uint8_t env[28];
    __asm {
        pushad
        lea   esi, player
        lea   ecx, proxy
        push  dword ptr [move]
        call  SlopePushHook
        fnstenv env
        popad
    }
    return ~*reinterpret_cast<uint16_t*>(env + 8) & 0xFFFF;
}
static float Reach(float vx, float vy, float vz, float* d)   // 0x00B86EE4..0x00B86EF5 with x, y, z, w on the stack
{
    float result = 0;
    __asm {
        pushad
        mov   eax, d
        fld   vx
        fld   vy
        fld   vz
        call  GroundReachHook        // adds to ST1 = vy
        fstp  st(0)
        fstp  result
        fstp  st(0)
        popad
    }
    return result;
}
static float Keep()
{
    float result = 0;
    __asm {
        pushad
        lea   eax, param
        call  FreeRunKeepHook
        fstp  result
        popad
    }
    return result;
}
static void Count()
{
    __asm {
        pushad
        lea   esi, proxy
        mov   edi, 1
        mov   eax, 0x1234
        call  ProxyCount124
        call  ProxyCount120
        cmp   eax, 0x1234
        je    same
        inc   bad
    same:
        popad
    }
}

// The ninja run down steep ground, with the numbers of the recordings of 2026-12-31 (RESEARCH 45). One frame: the run's step along x, the first snap
// (0.2 m), the second (0.5 m), then the physics step, which goes on along x and down as far as the second snap did, or by the push on the ground
// (0.02 m) if that one found nothing. The next frame starts the fall when he is not supported and more than 0.14 m are left below him (0x00bddc4b), with the patch 0.14 m times the step.
static float g_reach, g_hit;
#define CALL_REACH(name, stub) static __declspec(noinline) float name() { \
    __asm { __asm pushad __asm lea esi, player __asm mov ebx, esi __asm call stub __asm fstp dword ptr [g_reach] __asm popad } return g_reach; }
CALL_REACH(Reach20, SnapReach20) CALL_REACH(Reach40, SnapReach40) CALL_REACH(Reach50, SnapReach50) CALL_REACH(Reach50Sam, SnapReach50Sam) CALL_REACH(Reach25, SnapReach25)
static void Stored(float y) { if (F(player, 0x54) != y) { ++bad; printf("FAIL: height %f, not %f\n", F(player, 0x54), y); } }
static __declspec(noinline) void Done1(float y)
{
    g_hit = y; I(proxy, 0x124) = 7;
    __asm {
        pushad
        lea   esi, player
        lea   ecx, proxy
        xor   ebx, ebx
        fld   dword ptr [g_hit]
        call  SnapDoneHook
        popad
    }
    Stored(g_hit); if (I(proxy, 0x124)) { ++bad; printf("FAIL: counter not stored\n"); }
}
static __declspec(noinline) void Done1Sam(float y)
{
    g_hit = y; I(proxy, 0x124) = 7;
    __asm {
        pushad
        lea   esi, player
        lea   eax, proxy
        fld   dword ptr [g_hit]
        call  SnapDoneSamHook
        popad
    }
    Stored(g_hit); if (I(proxy, 0x124)) { ++bad; printf("FAIL: counter not stored\n"); }
}
#define CALL_DONE2(name, stub, at) static __declspec(noinline) void name(float y) { g_hit = y; \
    __asm { __asm pushad __asm sub esp, 0x60 __asm mov eax, dword ptr [g_hit] __asm mov dword ptr [esp + at], eax \
            __asm lea esi, player __asm mov ebx, esi __asm call stub __asm add esp, 0x60 __asm popad } Stored(g_hit); }
CALL_DONE2(Done50, SnapDone50, 0x44) CALL_DONE2(Done50Sam, SnapDone50Sam, 0x54) CALL_DONE2(Done25, SnapDone25, 0x14)

static __declspec(noinline) float Limit(float limit)
{
    F(param, 0x160) = limit;
    __asm {
        pushad
        lea   esi, player
        lea   edx, param
        call  FallLimitHook
        fstp  dword ptr [g_reach]
        popad
    }
    return g_reach;
}
// Heights measured in the game on 2026-12-31: what the run must do with them. The first two are the places where he comes off at 60 fps.
static void Fall()
{
    static const struct { float height, up, step; bool falls; const char* what; } M[] = {
        { 0.549f, 0.29f, 1.0f, true, "60 fps, steep, 18:38:20" }, { 0.559f, 0.29f, 1.0f, true, "60 fps, steep, 18:38:27" }, { 0.480f, 0.21f, 1.0f, false, "60 fps, largest without a fall" },
        { 0.405f, 0.35f, 0.29f, true, "steep, 18:38:05" }, { 0.413f, 0.35f, 0.34f, true, "steep, 18:38:12" }, { 0.408f, 0.29f, 0.29f, true, "steep, 18:24:59" },
        { 0.377f, 0.99f, 0.33f, false, "foot of the rock" }, { 0.379f, 0.77f, 0.24f, false, "slope" }, { 0.388f, 0.21f, 0.23f, false, "steep, before the gap" },
        { 0.367f, 0.99f, 0.21f, false, "level ground" }, { 0.367f, 0.97f, 0.33f, false, "level ground" }, { 0.373f, 0.53f, 0.30f, false, "rock, on it" } };
    for (const auto& r : M) {
        g_camScale = r.step; UpdateGroundSnap(); Reach50(); UpdateGroundSnap();
        F(player, 0x41D4) = r.up;
        const float l = Limit(0.5f);
        if ((r.height > l) != r.falls) { ++bad; printf("FAIL: %s: measured %.3f, limit %.3f\n", r.what, r.height, l); }
    }
    // 18:43:04: a turn on the stairs left a gap of 0.105 m, the run begins in this frame
    g_camScale = 0.32f; UpdateGroundSnap(); Reach50(); UpdateGroundSnap(); UpdateGroundSnap(); F(player, 0x41D4) = 0.86f; Check("first frame of the run", 0.32, Limit(0.5f), 0.5, 0);
    g_camScale = 0.25f; UpdateGroundSnap(); Reach50(); g_camScale = 1.0f; UpdateGroundSnap(); Check("limit after F9", 1, Limit(0.5f), 0.5, 0);
}

// The tower jump: the hook ends in the game's landing code or behind it. Heights from the recording of 2026-12-31, 18:56.
static int g_landed;
static __declspec(naked) void LandCode() { __asm { mov g_landed, 1
        add esp, 4
        ret } }
static __declspec(naked) void FlyCode() { __asm { mov g_landed, 0
        ret } }
static __declspec(noinline) int Lands(int game, float m, int part, float fall, int surface, float height)
{
    g_camScale = m; I(player, 0x61C) = part; F(player, 0x894) = fall; I(player, 0x41E0) = surface; F(player, 0x41E4) = height;
    g_towerLand = reinterpret_cast<uintptr_t>(&LandCode); g_towerFly = reinterpret_cast<uintptr_t>(&FlyCode); g_landed = -1;
    __asm {
        pushad
        lea   esi, player
        mov   eax, game
        call  TowerLandHook
        popad
    }
    return g_landed;
}
static void Tower()
{
    static const struct { int game; float m; int part; float fall; int surface; float height; int lands; const char* what; } M[] = {
        { 1, 1.0f, 3, -0.19f, 1, 0.636f, 1, "60 fps, the game's own landing" }, { 0, 1.0f, 3, -0.013f, 1, 0.417f, 0, "60 fps, untouched" },
        { 1, 0.35f, 3, -0.008f, 1, 0.395f, 1, "the game's own landing" }, { 0, 0.41f, 3, 0.0f, 1, 0.3945f, 1, "hanging, 18:56:43" },
        { 0, 0.36f, 3, -0.028f, 1, 0.484f, 1, "slow, close" }, { 0, 0.32f, 3, -0.2f, 1, 0.685f, 0, "still falling" }, { 0, 0.34f, 3, -0.003f, 1, 0.548f, 0, "stopped by the first look-ahead" },
        { 0, 0.33f, 1, 0.26f, 1, 0.400f, 0, "take-off" }, { 0, 0.33f, 3, 0.05f, 1, 0.400f, 0, "going up" }, { 0, 0.33f, 3, -0.2f, 0, 0.0f, 0, "no wall below" } };
    for (const auto& r : M) {
        const int l = Lands(r.game, r.m, r.part, r.fall, r.surface, r.height);
        if (l != r.lands) { ++bad; printf("FAIL: tower jump, %s: %d\n", r.what, l); }
    }
}

struct Run { double height, air; };             // how far below the top he comes off (-1: never), ticks in the air
template <class Ground> static Run RunDown(float m, bool patched, double phase, double length, Ground ground)
{
    g_camScale = m;
    double x = -phase, y = ground(x), vy = 0, air = 0, height = -1;
    bool falls = false;
    for (int i = 0; i < 100; ++i) UpdateGroundSnap();
    F(player, 0x54) = F(player, 0x904) = float(y);
    for (int n = 0; x < length && n < 100000; ++n) {
        UpdateGroundSnap();
        F(player, 0x904) = F(player, 0x54);
        if (!falls) {
            x += 0.17 * m;
            double g = ground(x), second = -1;
            if (y < g) y = g;
            F(player, 0x54) = float(y);
            const bool first = y + (patched ? Reach20() : -0.2f) <= g;
            if (first) { if (patched) Done1(float(g)); y = g; F(player, 0x54) = float(y); }
            if (y + (patched ? Reach50() : -0.5f) <= g) { if (patched) Done50(float(g)); second = y - g; y = g; F(player, 0x54) = float(y); }
            const double along = (first ? 0.08 : second >= 0 ? 0.15 : 0.0) * m;
            x += along; g = ground(x);
            y -= first ? min(0.2 * m, y - g) : second >= 0 ? second : 0.02 * m;
            I(proxy, 0x10) = 0;
            if (y <= g) { y = g; if (first && ground(x - 0.1) - ground(x + 0.1) < 0.1) I(proxy, 0x10) = 2; }
            if (y - g > (patched ? 0.14 * m : 0.14) && I(proxy, 0x10) != 2) { falls = true; vy = 0; if (height < 0) height = ground(0) - y; }
        } else {
            x += 0.2 * m; vy += 36.75 / 3600 * m; y -= vy * m; air += m;
            if (y <= ground(x)) { y = ground(x); falls = false; }
        }
        F(player, 0x54) = float(y);
    }
    return { height, air };
}
struct Part { double length, steep; };
template <int N> static double Profile(const Part (&p)[N], double x)
{
    double y = 0;
    for (const Part& q : p) { if (x <= 0) break; y -= min(x, q.length) * q.steep; x -= q.length; }
    return y;
}
static void Snap()
{
    // the two ways down the rock in R-07 that were recorded: steepness from the surface normals
    static const Part A[] = { { 1.5, 0.45 }, { 1.4, 1.08 }, { 0.45, 2.43 }, { 0.2, 2.7 }, { 1.5, 4.65 } }, B[] = { { 1.5, 0.6 }, { 0.9, 1.05 }, { 0.8, 1.69 }, { 1.5, 2.27 }, { 0.9, 3.2 } };
    auto rockA = [](double x) { return Profile(A, x); };
    auto rockB = [](double x) { return Profile(B, x); };
    auto slope = [](double x) { return -0.9 * x; };
    // stairs of 0.19 m; his body is a ball of 0.35 m, which rolls over the edge
    auto stairs = [](double x) {
        const double n = floor(x / 0.6), d = x - n * 0.6;
        return -0.19 * n + 0.19 - min(0.19, d < 0.35 ? 0.35 - sqrt(0.35 * 0.35 - d * d) : 1.0);
    };
    // where he comes off depends on where the frames fall, at 60 fps too: the mean and the range over 40 starts
    struct Mean { double height, air, lo, hi; int stuck; };
    auto all = [](float m, bool patched, auto ground) {
        Mean r = { 0, 0, 1e9, 0, 0 };
        for (int i = 0; i < 40; ++i) {
            const Run a = RunDown(m, patched, i / 40.0 * 0.25, 9, ground);
            if (a.height < 0) { ++r.stuck; continue; }
            r.height += a.height / 40; r.air += a.air / 40; r.lo = min(r.lo, a.air); r.hi = max(r.hi, a.air);
        }
        return r;
    };
    I(player, 0x764) = int(size_t(&proxy[0]));
    const Mean wA = all(1, true, rockA), wB = all(1, true, rockB);
    for (float m : { 1.0f, 0.5f, 0.3f, 0.25f, 1.0f / 6 }) {
        for (int way = 0; way < 2; ++way) {
            const Mean a = way ? all(m, true, rockB) : all(m, true, rockA), o = way ? all(m, false, rockB) : all(m, false, rockA), &w = way ? wB : wA;
            printf("mult %.3f, rock %c: comes off %.2f m down, %.1f ticks in the air (%.0f to %.0f), never %d of 40; without the patch %.2f m, %.1f ticks, never %d\n",
                   m, 'A' + way, a.height, a.air, a.lo, a.hi, a.stuck, o.height, o.air, o.stuck);
            Check("rock, never comes off", m, a.stuck, w.stuck, 0); Check("rock, comes off", m, a.height, w.height, 1.0); Check("rock, ticks in the air", m, a.air, w.air, 4);
        }
        Check("slope, comes off", m, all(m, true, slope).stuck, 40, 0); Check("stairs, comes off", m, all(m, true, stairs).stuck, 40, 0);
        // every hook: the full way after a rest, what is left after a step, one frame's share while he goes up
        const struct { float (*reach)(); void (*done)(float); float full; } H[] = {
            { &Reach20, &Done1, 0.2f }, { &Reach40, &Done1Sam, 0.4f }, { &Reach50, &Done50, 0.5f }, { &Reach50Sam, &Done50Sam, 0.5f }, { &Reach25, &Done25, 0.25f } };
        for (const auto& h : H) {
            g_camScale = m; for (int i = 0; i < 100; ++i) UpdateGroundSnap();
            F(player, 0x54) = 1.0f; F(player, 0x904) = 1.0f;
            Check("full way", m, h.reach(), -h.full, 1e-6);
            h.done(0.9f); F(player, 0x904) = 0.9f; UpdateGroundSnap();
            Check("after a step", m, h.reach(), m == 1 ? -h.full : -h.full + 0.1, 1e-5);
            for (int i = 0; i < 100; ++i) UpdateGroundSnap();
            F(player, 0x54) = 1.05f;
            Check("start of a jump", m, h.reach(), -h.full * m, 1e-6);
        }
    }
    if (all(0.25f, false, rockB).stuck < 40) { ++bad; printf("FAIL: without the patch he should stick to the rock\n"); }
}

int main()
{
    g_proxySetMove = reinterpret_cast<uintptr_t>(&FakeSetMove);
    const float g = -36.75f;
    F(proxy, 0xF4) = g;
    F(param, 0x164) = 0.8f;
    for (float m : { 1.0f, 2.0f, 0.5f, 0.4f, 0.25f, 1.0f / 6 }) for (float slow : { 1.0f, 0.3f }) {
        g_camScale = m;
        const float step = m * slow, dt = step / 60;
        F(player, 0x910) = step;
        // push on the ground: hook + the game's g * dt^2, over one 60 Hz tick
        I(player, 0x8A0) = 1; I(proxy, 0x104) = 0;
        float move[4] = { 0.1f, 0, 0.1f, 0 };
        if (Push(move)) { ++bad; printf("FAIL x87 stack not empty\n"); }
        const double tick = (double(moved[1]) + g * dt * dt) / m;
        Check("slope push", m, tick, g * slow * slow / 3600.0, 1e-7);
        if (slow == 1.0f) printf("mult %.3f: push %.3f m/s, before %.3f\n", m, tick * 60, g * dt);
        // in the air, or with gravity off: untouched
        move[1] = -0.05f; I(player, 0x8A0) = 0; Push(move); Check("in the air", m, moved[1], -0.05f, 0);
        I(player, 0x8A0) = 1; I(proxy, 0x104) = 1; Push(move); Check("gravity off", m, moved[1], -0.05f, 0);
        float d[4] = { 0, -0.0102f * m, 0, 0 };
        Check("reach", m, Reach(1, -0.01f, 3, d), -0.0202, 1e-6);
        Check("free-run keep", m, pow(Keep(), 1 / m), 0.8, 1e-5);
    }
    for (float m : { 1.0f, 0.5f, 0.4f, 0.25f, 1.0f / 6 }) {   // time until the fall action (counter > 20)
        I(proxy, 0x124) = I(proxy, 0x120) = 0;
        double acc = 0; int frames = 0;
        while (I(proxy, 0x124) <= 20 && frames < 10000) { acc += m; g_ticksSlow = int(acc); acc -= g_ticksSlow; Count(); ++frames; }
        Check("fall counter", m, frames * m, 21, 1.01);
        Check("other counter", m, I(proxy, 0x120), I(proxy, 0x124), 0);
    }
    Snap();
    Fall();
    Tower();
    printf(bad ? "%d failures\n" : "ground contact: PASS\n", bad);
    return bad != 0;
}
