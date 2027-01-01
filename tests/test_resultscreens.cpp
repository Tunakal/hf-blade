// Ranking list (src/resultscreens.inl): the game's own row and bar code at 30 and 360 fps. Argument: path of the game exe.
#include <windows.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
extern "C" { volatile int32_t g_counterStep = 1; }
static float g_camScale = 1.0f, g_uiScale = 1.0f;
static uint8_t* g_image; static uintptr_t g_delta;
template <class T> static T* At(uintptr_t va) { return reinterpret_cast<T*>(va + g_delta); }
static bool Matches(const char*, uintptr_t va, const uint8_t* b, size_t n) { return !memcmp(At<uint8_t>(va), b, n); }
static void Log(const char*, ...) {}
static void WriteJmp(uintptr_t va, const void* to, size_t n)
{
    uint8_t* p = At<uint8_t>(va); p[0] = 0xE9; const int32_t rel = int32_t(reinterpret_cast<const uint8_t*>(to) - (p + 5)); memcpy(p + 1, &rel, 4);
    for (size_t i = 5; i < n; ++i) p[i] = 0x90;
}
static void WriteBytes(uintptr_t va, const void* d, size_t n) { memcpy(At<uint8_t>(va), d, n); }
#include "../src/resultscreens.inl"
#include "../src/timesteps.inl"
static int bad = 0;
static uint8_t nodes[16 * 0x400], parts[0x100], row[0x400];
static void Call(uintptr_t va, void* self) { const void* f = At<uint8_t>(va); __asm { pushad __asm mov ecx, self __asm call f __asm popad } }
static void Fresh()
{
    memset(nodes, 0, sizeof nodes); memset(row, 0, sizeof row); *reinterpret_cast<uint8_t**>(parts + 0x7C) = nodes; *reinterpret_cast<int*>(parts + 0x80) = 16;
    *reinterpret_cast<uint8_t**>(row + 0x18) = parts;
}
// Drawn frames until the list is complete, one original frame every `per` drawn frames
static int Bars(int per)
{
    Fresh(); row[0xD8] = 1; row[0xD9] = 1; for (int i = 0; i < 5; ++i) *reinterpret_cast<int*>(row + 0x24 + i * 4) = i;
    for (int f = 1; f < 5000; ++f) { g_counterStep = f % per == 0; Call(VA_RANK_BARS, row); if (row[0xDA]) return f; }
    return -1;
}
static int Row(int per)
{
    Fresh(); row[0x194] = 1; row[0x195] = 1; *reinterpret_cast<int*>(row + 0x19C) = 3; for (int i = 0; i < 10; ++i) *reinterpret_cast<int*>(row + 0x30 + i * 4) = i;
    for (int f = 1; f < 5000; ++f) { g_counterStep = f % per == 0; Call(VA_RANK_ROW, row); if (row[0x196]) { for (int i = 0; i < 9; ++i) if (!*reinterpret_cast<int*>(nodes + i * 0x400 + 0x3B0)) { ++bad; printf("FAIL rank %d not shown\n", i); } return f; } }
    return -1;
}
// The chapter menu's own code, called in the middle: EBP is the menu, EAX, ECX and DL as the code before leaves them
static uint8_t menu[0x100], screen[0x40], node[0x80];
static void CallMenu(uintptr_t va, int eax_, void* ecx_)
{
    const void* f = At<uint8_t>(va); void* m = menu; uintptr_t args[4] = { uintptr_t(f), uintptr_t(m), uintptr_t(eax_), uintptr_t(ecx_) }; uintptr_t* a = args;
    __asm { pushad __asm mov esi, a __asm mov eax, [esi + 8] __asm mov ecx, [esi + 12] __asm mov edx, 5 __asm mov edi, [esi] __asm mov ebp, [esi + 4] __asm call edi __asm popad }
}
static int Wait(int per)
{
    memset(menu, 0, sizeof menu); int& n = *reinterpret_cast<int*>(menu + 0x68);
    for (int f = 1; f < 5000; ++f) { g_counterStep = f % per == 0; CallMenu(0x009ACFC4, n, nullptr); if (n >= 3) return f; }
    return -1;
}
static int Fade(uintptr_t va, int slot, int per, bool scaled)
{
    memset(menu, 0, sizeof menu); *reinterpret_cast<uint8_t**>(menu + slot) = screen; *reinterpret_cast<uint8_t**>(screen + 0x18) = node;
    g_uiScale = scaled ? 1.0f / per : 1.0f; UpdateTimeSteps();
    for (int f = 1; f < 5000; ++f) { CallMenu(va, 0, screen); if (menu[0x56] == 6) { if (*reinterpret_cast<float*>(node + 0x5C) < 0.999f) { ++bad; printf("FAIL alpha\n"); } return f; } }
    return -1;
}
int main(int argc, char** argv)
{
    FILE* f = argc > 1 ? fopen(argv[1], "rb") : nullptr; if (!f) { printf("no game exe\n"); return 2; }
    std::vector<uint8_t> d; fseek(f, 0, SEEK_END); d.resize(ftell(f)); fseek(f, 0, SEEK_SET); if (fread(d.data(), 1, d.size(), f) != d.size()) return 2; fclose(f);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(d.data() + reinterpret_cast<const IMAGE_DOS_HEADER*>(d.data())->e_lfanew); const auto* s = IMAGE_FIRST_SECTION(nt);
    const size_t kImage = nt->OptionalHeader.SizeOfImage;
    g_image = static_cast<uint8_t*>(VirtualAlloc(nullptr, kImage, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE)); if (!g_image) return 2;
    g_delta = reinterpret_cast<uintptr_t>(g_image) - 0x400000;
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i) memcpy(g_image + s[i].VirtualAddress, d.data() + s[i].PointerToRawData, min(s[i].SizeOfRawData, kImage - s[i].VirtualAddress));
    const auto& rel = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];   // the menu code reads its constants by address
    for (uint32_t o = 0; o + 8 <= rel.Size;) {
        const auto* b = reinterpret_cast<const IMAGE_BASE_RELOCATION*>(g_image + rel.VirtualAddress + o); if (!b->SizeOfBlock) break;
        const auto* e = reinterpret_cast<const uint16_t*>(b + 1);
        for (size_t i = 0; i < (b->SizeOfBlock - 8) / 2; ++i) if (e[i] >> 12 == IMAGE_REL_BASED_HIGHLOW) *reinterpret_cast<uint32_t*>(g_image + b->VirtualAddress + (e[i] & 0xFFF)) += uint32_t(g_delta);
        o += b->SizeOfBlock;
    }
    uint8_t keep = *At<uint8_t>(0x009AD74F); *At<uint8_t>(0x009AD74F) = 0xC3;   // end of this state: return to the test
    const int wait0 = Wait(1), fadeA0 = Fade(0x009ACF81, 0x1C, 1, false), fadeB0 = Fade(0x009AD054, 0x20, 1, false);
    const int bars0 = Bars(1), row0 = Row(1), barsFast = Bars(12), rowFast = Row(12);
    InstallResultScreens(""); InstallTimeSteps("");
    if (!g_rankBarsResume) { ++bad; printf("FAIL not installed\n"); }
    const int bars1 = Bars(1), row1 = Row(1), bars2 = Bars(12), row2 = Row(12);
    const int wait1 = Wait(1), fadeA1 = Fade(0x009ACF81, 0x1C, 1, true), fadeB1 = Fade(0x009AD054, 0x20, 1, true);
    const int wait2 = Wait(12), fadeA2 = Fade(0x009ACF81, 0x1C, 12, true), fadeB2 = Fade(0x009AD054, 0x20, 12, true);
    if (*reinterpret_cast<uint32_t*>(At<uint8_t>(0x009AD28F)) != uint32_t(reinterpret_cast<uintptr_t>(&g_timeSteps[74].now))) { ++bad; printf("FAIL chapter list fade not patched\n"); }
    *At<uint8_t>(0x009AD74F) = keep;
    printf("chapter menu: wait %d, fades %d and %d original frames; with the fix at 360 fps %d, %d and %d pictures\n", wait0, fadeA0, fadeB0, wait2, fadeA2, fadeB2);
    if (wait0 != 3 || fadeA0 != 8 || fadeB0 != 8 || wait1 != wait0 || fadeA1 != fadeA0 || fadeB1 != fadeB0) { ++bad; printf("FAIL 30 fps menu\n"); }
    if (wait2 != 36 || abs(fadeA2 - 96) > 1 || abs(fadeB2 - 96) > 1) { ++bad; printf("FAIL menu not in real time\n"); }
    printf("original frames: bars %d, ranks %d. At 360 fps without the fix %d and %d pictures, with it %d and %d\n", bars0, row0, barsFast, rowFast, bars2, row2);
    if (bars0 < 40 || row0 < 40 || barsFast != bars0 || rowFast != row0) { ++bad; printf("FAIL the game's code does not count as read\n"); }
    if (bars1 != bars0 || row1 != row0) { ++bad; printf("FAIL 30 fps changed\n"); }
    if (bars2 != bars0 * 12 || row2 != row0 * 12) { ++bad; printf("FAIL not in real time\n"); }
    printf(bad ? "%d failures\n" : "result screens: PASS\n", bad);
    return bad != 0;
}
