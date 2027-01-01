// The lock-on box of homing missiles (src/lockon.inl) at several sizes. No game needed.
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cmath>
static uintptr_t g_delta = 0x00100000;      // the exe is not always loaded at 0x00400000
static uint8_t g_code[2][6];
static int g_size[2] = { 1280, 720 };
static void* Map(uintptr_t va)
{
    if (va >= 0x00BC573A && va < 0x00BC5740) return g_code[0] + (va - 0x00BC573A);
    if (va >= 0x00BC5751 && va < 0x00BC5757) return g_code[1] + (va - 0x00BC5751);
    if (va == 0x01F206DC) return &g_size[0];
    if (va == 0x01F206E0) return &g_size[1];
    printf("FAIL: unknown address %08X\n", unsigned(va)); ExitProcess(2);
}
template <class T> static T* At(uintptr_t va) { return static_cast<T*>(Map(va)); }
static void Log(const char*, ...) {}
static void WriteBytes(uintptr_t va, const void* data, size_t len) { memcpy(Map(va), data, len); }
#include "../src/lockon.inl"
static int bad = 0;
static void Check(const char* what, bool ok) { if (!ok) { ++bad; printf("FAIL: %s (%dx%d: %.1f x %.1f)\n", what, g_size[0], g_size[1], g_lockW, g_lockH); } }
static void Reset(uintptr_t delta)
{
    const uintptr_t c[2] = { 0x0163CF90 + delta, 0x0163C7B0 + delta };
    for (int i = 0; i < 2; ++i) { g_code[i][0] = 0xD9; g_code[i][1] = 0x05; memcpy(g_code[i] + 2, &c[i], 4); }
}
static void Size(int w, int h) { g_size[0] = w; g_size[1] = h; LockOnTick(); }
int main()
{
    Reset(0); InstallLockOn(""); Check("nothing written without a match", !g_lockOn && *reinterpret_cast<uint32_t*>(g_code[0] + 2) == 0x0163CF90);
    Size(2560, 1440); Check("no change while off", g_lockW == 300.0f && g_lockH == 200.0f);
    Reset(g_delta); InstallLockOn("");
    // run the patched loads themselves
    float up = 0, side = 0;
    Size(2560, 1440);
    { const float* a = *reinterpret_cast<const float**>(g_code[0] + 2); const float* b = *reinterpret_cast<const float**>(g_code[1] + 2); up = *a; side = *b; }
    Check("the right value at the right place", up == 400.0f && side == 600.0f);
    Size(1280, 720); Check("720p as in the original", g_lockW == 300.0f && g_lockH == 200.0f);
    static const int S[][2] = { { 1920, 1080 }, { 2560, 1440 }, { 3840, 2160 }, { 1366, 768 } };
    for (auto& s : S) { Size(s[0], s[1]); Check("same share of the picture", fabs(g_lockW / s[0] - 300.0 / 1280) < 2e-4 && fabs(g_lockH / s[1] - 200.0 / 720) < 2e-4); }
    Size(1920, 1200); Check("16:10 like 1920x1080", fabs(g_lockW - 450) < 0.01 && fabs(g_lockH - 300) < 0.01);
    Size(3440, 1440); Check("ultrawide like 2560x1440", fabs(g_lockW - 600) < 0.01 && fabs(g_lockH - 400) < 0.01);
    Size(800, 600); Check("800x600 not larger than at 720p", fabs(g_lockW / 800 - 300.0 / 1280) < 1e-4 && g_lockH < 200);
    Size(3840, 2160); Check("inside the game's 2000 pixels", hypot(g_lockW, g_lockH) < 2000);
    Size(0, 0); Check("no size yet", g_lockW == 300.0f && g_lockH == 200.0f);
    printf(bad ? "%d failures\n" : "lock-on: PASS\n", bad);
    return bad != 0;
}
