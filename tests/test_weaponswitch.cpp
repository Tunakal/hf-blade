// Plays the boss weapon switch (src/weaponswitch.inl) against a made-up game: slow loads, attacks while loading, a new scene. Exit code 0 = pass.
// Build and run (x86): cl /nologo /O2 /EHsc /Fobuild\ /Febuild\test_weaponswitch.exe tests\test_weaponswitch.cpp && build\test_weaponswitch.exe
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdarg>
static ULONGLONG g_time = 100000;
static ULONGLONG FakeTick() { return g_time; }
#define GetTickCount64 FakeTick
namespace cfg { static const int kWeaponSwitch = 1, kWeaponSwitchPad = 2, kWeaponSwitchKey = 0; }
static uintptr_t g_delta = 0;
template <class T> static T* At(uintptr_t va) { return reinterpret_cast<T*>(va + g_delta); }
static const uintptr_t VA_RATE_MODE = 0x01F206D0, VA_WORLD_FLAGS = 0x01BEA070;
static uint32_t g_frameNo = 0;
static struct { bool on; } g_pm = {};
struct XPad { DWORD packet; WORD buttons; BYTE rest[10]; };
typedef DWORD (WINAPI* XInputGetStateFn)(DWORD, void*);
typedef void (__cdecl* SndPostFn)(const char*, int);
static SndPostFn g_sndPost = nullptr;
static WORD g_buttons = 0;
static DWORD WINAPI Pad(DWORD, void* s) { static_cast<XPad*>(s)->buttons = g_buttons; return ERROR_SUCCESS; }
static XInputGetStateFn g_xinputGet = &Pad;
static bool GameForeground() { return true; }
static bool KeyDown(int) { return false; }
static bool Matches(const char*, uintptr_t, const uint8_t*, size_t) { return true; }
static char g_last[300];
static void Log(const char* f, ...) { va_list a; va_start(a, f); vsnprintf(g_last, sizeof g_last, f, a); va_end(a); }
#include "../src/weaponswitch.inl"

static int bad = 0;
static void Check(const char* what, double got, double want) { if (got != want) { ++bad; printf("FAIL %s: %g, expected %g (%s)\n", what, got, want, g_last); } }

// The game: one player, its weapon object, the kind the attacks go by, and a loader that takes loadMs.
static uint8_t player[2][0x3000];
static int who = 0, weapon = 0, kind = 0, attached = 0, crashes = 0, idles = 0;
static ULONGLONG loadMs = 0, loadFrom = 0;
static void* vtable[0x400];
static int  __stdcall Owned(int) { return 1; }
static void __fastcall Detach(void*, void*) { weapon = 0; }
static void __fastcall SetKind(void*, void*, int k) { kind = k; }
static int  __fastcall Handle(void*, void*) { return weapon; }
static void __fastcall SetAction(void*, void*, int, int, int, int) { ++idles; }
static void __fastcall Attach(void*, void*) { weapon = *At<int>(VA_WS_EQUIPPED); ++attached; }
static void Stub(uintptr_t va, const void* f) { uint8_t* p = At<uint8_t>(va); p[0] = 0xE9; *reinterpret_cast<int32_t*>(p + 1) = int32_t(reinterpret_cast<uintptr_t>(f) - reinterpret_cast<uintptr_t>(p) - 5); }
static void Attack() { if (kind != 0 && !weapon) ++crashes; }    // what the game does: reads the weapon object of its kind
static bool Stopped() { return (*At<uint32_t>(VA_WORLD_FLAGS) >> 31) != 0; }
static void Frame(int ms = 4)
{
    g_time += ms; ++g_frameNo;
    int& load = *At<int>(VA_WS_LOADING); int& eq = *At<int>(VA_WS_EQUIPPED); const int req = *At<int>(VA_WS_REQUESTED);
    if (!load && req != eq) { load = 1; loadFrom = g_time; }
    if (load && g_time - loadFrom >= loadMs) { load = 0; eq = req; }
    WeaponSwitchTick();
}
static void Run(int ms) { for (int t = 0; t < ms; t += 4) Frame(); }
static void Press() { g_buttons = 2; Frame(); g_buttons = 0; }
static void Busy(bool on) { *reinterpret_cast<int*>(player[who] + 0x11A4) = on; *reinterpret_cast<int*>(player[who] + 0x2658) = !on; }

int main()
{
    uint8_t* m = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x01640000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));   // VA 0x00980000 to 0x01FC0000
    if (!m) { printf("no memory\n"); return 1; }
    g_delta = reinterpret_cast<uintptr_t>(m) - 0x00980000;
    Stub(VA_WS_OWNED, &Owned); Stub(VA_WS_DETACH, &Detach); Stub(VA_WS_REQUEST, &SetKind); Stub(VA_WS_BUSY, &Handle); Stub(VA_WS_SET_ACTION, &SetAction);
    for (int i = 0; i < 3; ++i) { At<int>(VA_WS_TABLE)[i * 2] = 0x18 - i; At<int>(VA_WS_TABLE)[i * 2 + 1] = i; }
    vtable[VA_WS_ATTACH_VT / 4] = reinterpret_cast<void*>(&Attach);
    for (int i = 0; i < 2; ++i) { *reinterpret_cast<void***>(player[i]) = vtable; *reinterpret_cast<int*>(player[i] + 0x2658) = 1; }
    *At<void*>(VA_WS_PLAYER) = player[0];
    g_ws.enabled = g_ws.freeze = g_ws.idleReset = true;
    *At<int>(VA_WS_EQUIPPED) = *At<int>(VA_WS_REQUESTED) = 2; weapon = kind = 2;
    Run(2000);

    loadMs = 40; Press(); Run(10); Check("fast load: world stopped", Stopped(), 1); Run(200);
    Check("fast load: weapon", weapon, 3); Check("fast load: kind", kind, 3); Check("fast load: world runs", Stopped(), 0); Check("fast load: attached once", attached, 1);

    // The crash of 2026-12-28: a load of 60 s, attacks all the time. No attack may find a kind without a weapon.
    Run(2000); loadMs = 60000; attached = 0; Press(); Run(2900); Check("slow load: still stopped", Stopped(), 1);
    Run(200); Check("slow load: world runs", Stopped(), 0); Check("slow load: attacks use the sword", kind, 0); Check("slow load: old idle ended", idles > 0, 1);
    for (int i = 0; i < 90; ++i) { Busy(true); Attack(); Run(500); Attack(); Busy(false); Run(300); Attack(); }
    Check("slow load: loaded, but not attached during attacks", attached, 0); Check("slow load: loader is done", *At<int>(VA_WS_EQUIPPED), 4);
    Run(1000); Check("slow load: attached afterwards", weapon, 4); Check("slow load: kind", kind, 4); Check("slow load: attached once", attached, 1);
    Attack(); Check("no attack without its weapon", crashes, 0);

    // The switch works again after that.
    Run(1000); loadMs = 40; Press(); Run(300); Check("next switch", weapon, 2); Check("next switch: kind", kind, 2);

    // A new scene while loading: the game builds a new player and attaches the weapon itself.
    Run(2000); loadMs = 8000; attached = 0; Press(); Run(5000); *At<void*>(VA_WS_PLAYER) = nullptr; Run(1000);
    who = 1; *At<void*>(VA_WS_PLAYER) = player[1]; Run(1000); *At<int>(VA_WS_LOADING) = 0; *At<int>(VA_WS_EQUIPPED) = 3; weapon = 3; Run(2000);
    Check("new scene: not attached twice", attached, 0); Check("new scene: kind", kind, 3); Check("new scene: finished", g_ws.pending, 0); Check("new scene: world runs", Stopped(), 0);
    Attack(); Check("new scene: attack", crashes, 0);

    // A press in a menu (2026-12-30: D-pad down is also the menu's "down"): nothing may change when the next scene starts.
    loadMs = 40; *At<int>(VA_WS_REQUESTED) = 3; Run(2000);
    *At<int>(VA_RATE_MODE) = 1; Run(100); Press(); Run(1000); *At<int>(VA_RATE_MODE) = 0; Run(3000); Check("press in a menu", weapon, 3);
    *At<uint32_t>(VA_WORLD_FLAGS) |= 0x80000000u; Press(); Run(500); *At<uint32_t>(VA_WORLD_FLAGS) &= 0x7FFFFFFFu; Run(3000); Check("press with the world stopped", weapon, 3);
    // Pressed during an attack: still waits for its end. Pressed during an attack that a scene change cuts off: forgotten.
    Busy(true); Run(100); Press(); Run(1000); Check("press in an attack: waits", weapon, 3); Busy(false); Run(1500); Check("press in an attack: done after it", weapon, 4);
    Run(2000); Busy(true); Run(100); Press(); Run(200); *At<int>(VA_RATE_MODE) = 1; Run(1000); *At<int>(VA_RATE_MODE) = 0; Busy(false); Run(3000); Check("press before a scene change", weapon, 4);
    printf(bad ? "FAILED\n" : "PASS\n");
    return bad != 0;
}
