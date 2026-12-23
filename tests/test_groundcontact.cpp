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

static uint8_t player[0x1000], proxy[0x200], param[0x200];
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
    printf(bad ? "%d failures\n" : "ground contact: PASS\n", bad);
    return bad != 0;
}
