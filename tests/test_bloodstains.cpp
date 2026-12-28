// Runs the blood stain hook (src/bloodstains.inl) against made-up effects, also from several threads. Exit code 0 = pass.
// Build and run (x86): cl /nologo /O2 /EHsc /Fobuild\ /Febuild\test_bloodstains.exe tests\test_bloodstains.cpp && build\test_bloodstains.exe
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
namespace cfg { static const int kKeepBloodStains = 100; }
static bool Matches(const char*, uintptr_t, const uint8_t*, size_t) { return true; }
static void Log(const char*, ...) {}
static const void* g_target = nullptr;
static void WriteCall(uintptr_t, const void* t, size_t) { g_target = t; }
template <class T> static T* At(uintptr_t va) { return reinterpret_cast<T*>(va); }
#include "../src/bloodstains.inl"

struct Eff { uint8_t b[0x450]; };
template <class T> static T& F(Eff& e, int o) { return *reinterpret_cast<T*>(e.b + o); }
static int bad = 0;
static void Check(const char* what, double got, double want) { if (got != want) { ++bad; printf("FAIL %s: %g, expected %g\n", what, got, want); } }
static int seen = 0;
// The game's own fade for these effects: alpha * 0.9 per 60 Hz frame from frame 150 on, deleted below 0.01.
static int __fastcall GameFade(uint8_t* p, void*, void* arg)
{
    Eff& e = *reinterpret_cast<Eff*>(p);
    seen = static_cast<int>(reinterpret_cast<intptr_t>(arg));
    if (F<float>(e, 0x118) > 150.0f) F<float>(e, 0x25C) *= 0.9f;
    return F<float>(e, 0x25C) >= 0.01f;
}
static LONG nextSerial = 1;
static void Spawn(Eff& e, int est, int package = 0)
{
    memset(&e, 0, sizeof e);
    F<int>(e, 0x60) = package; F<int>(e, 0x68) = est; F<LONG>(e, 0x398) = nextSerial++; F<float>(e, 0x25C) = 1.0f;
}
typedef int (__fastcall* Hook)(uint8_t*, void*, void*);
static bool Step(Eff& e, float m)   // one frame; false = deleted
{
    F<float>(e, 0x118) += m;
    return reinterpret_cast<Hook>(const_cast<void*>(g_target))(e.b, nullptr, reinterpret_cast<void*>(77)) != 0;
}
static int Life(Eff& e, float m, int limit) { int n = 0; while (n < limit && Step(e, m)) ++n; return n; }

struct Job { Eff* e; int n; volatile LONG* dead; };
static DWORD WINAPI Worker(void* p)
{
    Job& j = *static_cast<Job*>(p);
    for (int f = 0; f < 2000; ++f) for (int i = 0; i < j.n; ++i) if (!Step(j.e[i], 1.0f)) InterlockedIncrement(j.dead);
    return 0;
}

int main()
{
    InstallBloodStains("");                     // no ini: the default
    Check("slots", g_stainSlots, 300);
    Check("call target", g_target == &StainFadeHook, 1);
    g_stainFadeOrig = &GameFade;
    static Eff e[1000];

    Spawn(e[0], 70); Check("another effect fades", Life(e[0], 1.0f, 100000), 193);
    Check("argument passed on", seen, 77);
    Spawn(e[0], 94, 0x10110); Check("same number, other package", Life(e[0], 1.0f, 100000), 193);
    for (int est : { 94, 97, 98, 99, 325, 327 }) for (float m : { 1.0f, 0.25f }) {
        Spawn(e[0], est); Check("stain stays", Life(e[0], m, 50000), 50000); Check("alpha", F<float>(e[0], 0x25C), 1.0);
    }

    Spawn(e[0], 94); F<int>(e[0], 0x3C) = 0x800008; Check("layer the game clears itself fades", Life(e[0], 1.0f, 100000), 193);

    // 350 stains one after another: the last 300 stay, the first 50 fade out instead of vanishing at once.
    for (int i = 0; i < 350; ++i) { Spawn(e[i], 94); Step(e[i], 0.25f); }
    for (int i = 0; i < 350; ++i) F<float>(e[i], 0x118) = 1000.0f;
    int kept = 0, early = 0;
    for (int i = 0; i < 350; ++i) { const int n = Life(e[i], 1.0f, 1000); if (n == 1000) { ++kept; if (i < 50) ++early; } else Check("fades over 43 frames", n, 43); }
    Check("kept", kept, 300); Check("kept too early ones", early, 0);

    // The memory of a stain is used again: the new one gets a place of its own, a new non-stain does not inherit one.
    Spawn(e[340], 94); Check("reused memory, stain", Life(e[340], 1.0f, 5000), 5000);
    Spawn(e[341], 15); Check("reused memory, other effect", Life(e[341], 1.0f, 5000), 193);

    // Six worker threads, 300 stains: none may go.
    static Eff w[300]; for (Eff& x : w) Spawn(x, 99);
    volatile LONG dead = 0; Job jobs[6]; HANDLE h[6];
    for (int i = 0; i < 6; ++i) { jobs[i] = { w + i * 50, 50, &dead }; h[i] = CreateThread(nullptr, 0, Worker, &jobs[i], 0, nullptr); }
    WaitForMultipleObjects(6, h, TRUE, INFINITE);
    Check("threads: stains gone", dead, 0);

    LARGE_INTEGER a, b, f; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a);
    for (int k = 0; k < 1000; ++k) for (Eff& x : w) Step(x, 0.0f);
    QueryPerformanceCounter(&b);
    printf("%.4f ms per frame for 300 stains\n", 1000.0 * double(b.QuadPart - a.QuadPart) / double(f.QuadPart) / 1000.0);
    printf(bad ? "FAILED\n" : "PASS\n");
    return bad != 0;
}
