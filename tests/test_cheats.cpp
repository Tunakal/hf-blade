// Runs the infinite health hook (src/cheats.inl) on a copy of the game's own damage function. Exit code 0 = pass.
// Build and run (x86): cl /nologo /O2 /EHsc /Fobuild\ /Febuild\test_cheats.exe tests\test_cheats.cpp && build\test_cheats.exe "<game exe>"
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
static uintptr_t g_delta = 0;
static char g_ini[MAX_PATH] = "";
static bool Matches(const char*, uintptr_t, const uint8_t*, size_t) { return false; }
static void Log(const char*, ...) {}
static void ShakeReadIni(bool) {}
static void WriteJmp(uintptr_t, const void*, size_t) {}
static void WriteCall(uintptr_t, const void*, size_t) {}
template <class T> static T* At(uintptr_t va) { return reinterpret_cast<T*>(va); }
#include "../src/cheats.inl"

static uint8_t pl[0x4000], other[0x4000];
static uint8_t* player = pl;
static uint32_t flags90 = 0, flags94 = 0;
static uint8_t* fn;
static int bad = 0;

static __declspec(naked) void __cdecl Hit(void* who, int raw, int scaled)   // the stack of 0x00B94640
{
    __asm {
        push  ebp
        mov   ebp, esp
        push  dword ptr [ebp + 12]   // its argument: damage before armour
        call  inner
        add   esp, 4
        pop   ebp
        ret
    inner:
        push  esi
        mov   ecx, dword ptr [ebp + 8]
        mov   eax, dword ptr [ebp + 16]
        push  eax
        call  dword ptr [fn]
        pop   esi
        ret
    }
}
static void Check(const char* name, uint8_t* who, int hp, int raw, int scaled, int want)
{
    int& h = *reinterpret_cast<int*>(who + 0x870);
    *reinterpret_cast<int*>(who + 0x3828) = 4;
    h = hp;
    Hit(who, raw, scaled);
    const bool ok = h == want;
    if (!ok) ++bad;
    printf("%s %-44s HP %5d - %5d = %5d (expected %d)\n", ok ? "ok  " : "FAIL", name, hp, scaled, h, want);
}
int main(int argc, char** argv)
{
    FILE* f = argc > 1 ? fopen(argv[1], "rb") : nullptr;
    if (!f) { puts("give the game exe"); return 2; }
    fseek(f, 0, SEEK_END); std::vector<uint8_t> exe(ftell(f)); rewind(f);
    fread(exe.data(), 1, exe.size(), f); fclose(f);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS32*>(exe.data() + reinterpret_cast<IMAGE_DOS_HEADER*>(exe.data())->e_lfanew);
    auto* s = IMAGE_FIRST_SECTION(nt);
    const uint8_t* src = nullptr;
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s)
        if (0x787840 >= s->VirtualAddress && 0x787840 < s->VirtualAddress + s->SizeOfRawData) src = exe.data() + s->PointerToRawData + 0x787840 - s->VirtualAddress;
    if (!src || memcmp(src, kChHitOrig, sizeof kChHitOrig)) { puts("FAIL: the damage function is not there"); return 1; }
    fn = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    memcpy(fn, src, 0x62);
    int fixed = 0;
    for (int i = 0; i < 0x5E; ++i) {
        uint32_t v; memcpy(&v, fn + i, 4);
        if (v != 0x1BEA090 && v != 0x1BEA094) continue;
        const uint32_t to = reinterpret_cast<uint32_t>(v == 0x1BEA090 ? &flags90 : &flags94);
        memcpy(fn + i, &to, 4); ++fixed;
    }
    if (fixed != 2) { printf("FAIL: %d flag addresses\n", fixed); return 1; }
    Check("game, small hit", pl, 1000, 300, 300, 700);
    Check("game, hit bigger than the health", pl, 1000, 2500, 2500, 0);
    g_chHitCont = reinterpret_cast<uintptr_t>(fn) + sizeof kChHitOrig;
    g_chPlayer = &player;
    fn[0] = 0xE9; *reinterpret_cast<int32_t*>(fn + 1) = int32_t(reinterpret_cast<uint8_t*>(&CheatHitHook) - (fn + 5));
    for (uint32_t bar : { 0u, 0x80000000u }) {
        flags90 = bar;
        g_chNoKill = g_chNoDamage = 0;
        Check("cheat off, small hit", pl, 1000, 300, 300, 700);
        Check("cheat off, big hit kills", pl, 1000, 2500, 2500, 0);
        g_chNoKill = 1;
        Check("cheat on, small hit", pl, 1000, 300, 300, 700);
        Check("cheat on, hit of exactly the health", pl, 1000, 1000, 1000, 1);
        Check("cheat on, big hit leaves 1", pl, 1000, 2500, 2500, 1);
        Check("cheat on, second hit in the same frame", pl, 1, 2500, 2500, 1);
        Check("cheat on, already at 0", pl, 0, 50, 50, 0);
        Check("cheat on, scripted kill", pl, 1000, 30000, 30000, 0);
        Check("cheat on, scripted kill with armour", pl, 1000, 30000, 15000, 0);
        Check("cheat on, not the player", other, 1000, 2500, 2500, 0);
        for (LONG health : { 0, 1 }) {
            g_chNoKill = health; g_chNoDamage = 1;
            Check("no damage, small hit", pl, 1000, 300, 300, 1000);
            Check("no damage, big hit", pl, 1000, 2500, 2500, 1000);
            Check("no damage, at 1", pl, 1, 1, 1, 1);
            Check("no damage, scripted kill", pl, 1000, 30000, 15000, 0);
            Check("no damage, not the player", other, 1000, 300, 300, 700);
        }
    }
    *reinterpret_cast<int*>(pl + 0x3828) = 0;
    *reinterpret_cast<int*>(pl + 0x870) = 1000;
    Hit(pl, 2500, 2500);   // the game takes no damage here
    if (*reinterpret_cast<int*>(pl + 0x870) != 1000) { ++bad; puts("FAIL: no cells, damage taken"); }
    float& timer = *reinterpret_cast<float*>(pl + 0x8D8);
    float& timer2 = *reinterpret_cast<float*>(other + 0x8D8);
    for (float t : { -1.0f, 0.0f, 0.5f }) {
        timer = timer2 = t;
        g_chNoDamage = 0;
        const bool game = CheatInvincible(pl) == (t > 0) && CheatInvincible(other) == (t > 0);
        g_chNoDamage = 1;
        const bool on = CheatInvincible(pl) == 1 && CheatInvincible(other) == (t > 0);
        if (!game || !on) { ++bad; printf("FAIL: invincible, timer %.1f\n", t); }
    }
    printf(bad ? "%d failures\n" : "cheats: PASS\n", bad);
    return bad != 0;
}
