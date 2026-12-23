// Runs src/titlemovie.inl with a fake movie library: pictures per second at several frame rates. Exit code 0 = pass.
// Build and run (x86): cl /nologo /O2 /EHsc /Fobuild\ /Febuild\test_titlemovie.exe tests\test_titlemovie.cpp && build\test_titlemovie.exe
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <initializer_list>
static uintptr_t g_delta = 0;
static bool Matches(const char*, uintptr_t, const uint8_t*, size_t) { return true; }
static void Log(const char*, ...) {}
static void WriteCall(uintptr_t, const void*, size_t) {}
template <class T> static T* At(uintptr_t va) { return reinterpret_cast<T*>(va); }
#include "../src/titlemovie.inl"

static int bad = 0;
static void Check(const char* what, double got, double want, double tol)
{
    if (!(fabs(got - want) <= tol)) { ++bad; printf("FAIL %s: %.2f, expected %.2f\n", what, got, want); }
}
static double Rate(double fps, double seconds, double hitchAt = -1.0, double hitch = 0.0)
{
    MoviePace p; int n = 0, m = 0; double t = 100.0;
    for (double end = t + seconds; t < end; t += 1.0 / fps) {
        if (hitchAt > 0.0 && t - 100.0 > hitchAt) { t += hitch; hitchAt = -1.0; }
        n += MovieMayStep(p, &m, t, 30.0);
    }
    return n / seconds;
}
static int libAnswer = 1, seenPlayer = 0, seenPicture = 0;
static int __cdecl FakeDue(void* player, void* picture) { seenPlayer = int(intptr_t(player)); seenPicture = int(intptr_t(picture)); return libAnswer; }
static int __declspec(naked) __cdecl CallAsGame(void* player, void* picture, const uint8_t* movie)
{
    __asm {
        push esi
        mov  esi, dword ptr [esp + 0x10]
        push dword ptr [esp + 0x0C]
        push dword ptr [esp + 0x0C]
        call MovieDueHook
        add  esp, 8
        cmp  esi, dword ptr [esp + 0x10]
        je   kept
        mov  eax, -1
    kept:
        pop  esi
        ret
    }
}
int main()
{
    for (double fps : { 30.0, 60.0, 144.0, 200.0, 240.0, 360.0 }) { const double r = Rate(fps, 20.0); printf("%.0f fps: %.2f pictures per second\n", fps, r); Check("rate", r, 30.0, 0.7); }
    Check("20 fps shows what it can", Rate(20.0, 20.0), 20.0, 0.2);
    Check("a 0.15 s hitch gives no burst", Rate(240.0, 10.0, 5.0, 0.15), 29.65, 0.4);
    Check("after a long pause", Rate(240.0, 10.0, 5.0, 2.0), 24.1, 0.5);

    static uint8_t movie[0x274];
    *reinterpret_cast<int*>(movie + 0x44) = 30000;
    g_movieDue = reinterpret_cast<uintptr_t>(&FakeDue);
    void *pl = reinterpret_cast<void*>(0x11), *pic = reinterpret_cast<void*>(0x22);
    strcpy_s(reinterpret_cast<char*>(movie + 0x184), 64, "movie/m010.usm");
    int n = 0; for (int i = 0; i < 1000; ++i) n += CallAsGame(pl, pic, movie);
    Check("cutscene movies untouched", n, 1000, 0); Check("player", seenPlayer, 0x11, 0); Check("picture", seenPicture, 0x22, 0);
    strcpy_s(reinterpret_cast<char*>(movie + 0x184), 64, "movie_ui/Title_Alpha.usm");
    n = 0; for (int i = 0; i < 1000; ++i) n += CallAsGame(pl, pic, movie);
    Check("logo: one picture at once", n, 1, 1);
    libAnswer = 0; n = 0; for (int i = 0; i < 1000; ++i) n += CallAsGame(pl, pic, movie);
    Check("never before the library says so", n, 0, 0);
    printf(bad ? "%d FAILED\n" : "PASS\n", bad);
    return bad != 0;
}
