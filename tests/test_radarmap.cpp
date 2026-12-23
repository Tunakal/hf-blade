// Places the radar model and its icons with src/radarmap.inl and a plain camera, and compares where both are drawn.
// Build and run (x86): cl /nologo /O2 /EHsc /Fobuild\ /Febuild\test_radarmap.exe tests\test_radarmap.cpp && build\test_radarmap.exe
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cmath>
static uintptr_t g_delta = 0;
static int g_w = 1920, g_h = 1200, bad = 0;
static void Log(const char*, ...) {}
static void* target[2];
static void* written[0x20]; static uintptr_t site[0x20]; static int nWritten = 0;
static void WriteCall(uintptr_t va, const void* t, size_t) { site[nWritten] = va; written[nWritten++] = const_cast<void*>(t); }
struct UiScale { float w, h, kx, ky; };
static UiScale GetUiScale()     // as in hudaspect.inl
{
    UiScale s = { float(g_w), float(g_h), 1.0f, 1.0f };
    const float r = (s.w / s.h) / (16.0f / 9.0f);
    if (r > 1.005f) s.kx = 1.0f / r; else if (r < 0.995f) s.ky = r;
    return s;
}
// Camera at the origin, plane at distance 1: "zoom" pixels per unit on both axes.
static float g_zoom = 1000.0f;
static int __fastcall Project(void*, void*, float* out, const float* p)
{ out[0] = g_w * 0.5f + p[0] * g_zoom; out[1] = g_h * 0.5f - p[1] * g_zoom; out[2] = 0; out[3] = 1; return 1; }
static int __fastcall Unproject(void*, void*, float* out, const float* s)
{ out[0] = (s[0] - g_w * 0.5f) / g_zoom; out[1] = (g_h * 0.5f - s[1]) / g_zoom; out[2] = -1; out[3] = 1; return 1; }
static const uintptr_t VA_WORLD_TO_SCREEN = 0x00D9FA80;
static int __fastcall UiWorldToScreen(void* cam, void* e, float* out, const void* pos)      // as in hudaspect.inl
{
    const int ok = Project(cam, e, out, static_cast<const float*>(pos));
    const UiScale s = GetUiScale();
    out[0] = s.w * 0.5f + (out[0] - s.w * 0.5f) / s.kx;
    out[1] = s.h * 0.5f + (out[1] - s.h * 0.5f) / s.ky;
    return ok;
}
static bool UiCallsTo(const uintptr_t*, size_t, uintptr_t) { return true; }
#include "../src/radarmap.inl"

static void Check(const char* what, double got, double want)
{ if (fabs(got - want) > 0.02) { ++bad; printf("FAIL %dx%d %s: %.3f, expected %.3f\n", g_w, g_h, what, got, want); } }

int main()
{
    // The wrappers call the game's functions at fixed addresses: put jumps to the stand-ins there, with g_delta.
    uint8_t* mem = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!mem) return 2;
    auto jmp = [&](size_t at, const void* to) { mem[at] = 0xE9; *reinterpret_cast<int32_t*>(mem + at + 1) = int32_t(uintptr_t(to) - uintptr_t(mem + at) - 5); };
    jmp(0x80, reinterpret_cast<const void*>(&Project)); jmp(0xB0, reinterpret_cast<const void*>(&Unproject));
    g_delta = uintptr_t(mem) + 0x80 - VA_WORLD_TO_SCREEN;
    InstallRadarMap();
    if (nWritten != 6) { ++bad; printf("FAIL %d calls written\n", nWritten); }
    typedef int(__fastcall* Fn)(void*, void*, float*, const float*);
    auto at = [&](uintptr_t va) { for (int i = 0; i < nWritten; ++i) if (site[i] == va) return reinterpret_cast<Fn>(written[i]); return Fn(nullptr); };
    const int sizes[][2] = { { 1920, 1080 }, { 1920, 1200 }, { 2560, 1080 }, { 3440, 1440 }, { 1280, 960 } };
    for (auto& z : sizes) {
        g_w = z[0]; g_h = z[1];
        const UiScale s = GetUiScale();
        const float ui[4] = { g_w * 1094.0f / 1280.0f, g_h * 144.0f / 720.0f, 0, 1 };      // as the game computes the centre
        float a[4], drawn[4];
        at(0x00C2FF1A)(nullptr, nullptr, a, ui);                                            // the model's anchor
        Project(nullptr, nullptr, drawn, a);
        float mx = ui[0], my = ui[1];                                                       // Raiden's mark: UI, scaled when drawn
        mx = s.w / 2 + (mx - s.w / 2) * s.kx; my = s.h / 2 + (my - s.h / 2) * s.ky;
        Check("model centre x", drawn[0], mx); Check("model centre y", drawn[1], my);
        for (float ang = 0; ang < 6.3f; ang += 0.7f) {                                      // points of the model, turned
            const float p[4] = { a[0] + 0.05f * cosf(ang), a[1] + 0.05f * sinf(ang), -1, 1 };
            Project(nullptr, nullptr, drawn, p);
            for (uintptr_t va : VA_RADAR_ICON_CALLS) {
                float icon[4]; at(va)(nullptr, nullptr, icon, p);
                Check("icon x", s.w / 2 + (icon[0] - s.w / 2) * s.kx, drawn[0]); Check("icon y", s.h / 2 + (icon[1] - s.h / 2) * s.ky, drawn[1]);
            }
            float grid[4]; at(0x00C4696F)(nullptr, nullptr, grid, p);
            Check("grid x", grid[0] - ui[0], drawn[0] - mx); Check("grid y", grid[1] - ui[1], drawn[1] - my);
        }
        if (g_w == 1920 && g_h == 1200) Check("offset that was missing", my - ui[1], 36.0);
        if (g_w == 1920 && g_h == 1080) Check("16:9 unchanged", my - ui[1], 0.0);
    }
    printf(bad ? "RESULT: FAIL (%d)\n" : "RESULT: PASS\n", bad);
    return bad != 0;
}
