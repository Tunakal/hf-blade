// Runs the entry hook of src/screeneffects.inl outside the game. Exit code 0 = pass.
// Build and run (x86): cl /nologo /O2 /EHsc /Fobuild\ /Febuild\test_screeneffects.exe tests\test_screeneffects.cpp && build\test_screeneffects.exe
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
static uintptr_t g_delta = 0;
static int bad = 0, logs = 0;
static bool Matches(const char*, uintptr_t, const uint8_t*, size_t) { return true; }
static void Log(const char*, ...) { ++logs; }
static void WriteJmp(uintptr_t, const void*, size_t) {}
static void WriteBytes(uintptr_t, const void*, size_t) {}
#include "../src/config.h"
#include "../src/screeneffects.inl"

static uint8_t emitter[0x100], part[0x40];
static uint32_t result, keptB, keptS, keptD, keptP, stackAfter, stackBefore;
extern "C" __declspec(naked) void On()   { __asm { mov result, 0 } __asm { jmp done } __asm { done: ret } }
extern "C" __declspec(naked) void Skip() { __asm { mov result, 1 } __asm { ret } }
static int Run(uint32_t package, uint32_t effect, int16_t screen, uint32_t flags)
{
    memcpy(emitter + 0x60, &package, 4); memcpy(emitter + 0x68, &effect, 4); memcpy(part + 0x0E, &screen, 2); memcpy(part + 4, &flags, 4);
    result = 99;
    __asm {
        pushad
        lea   ebx, part
        lea   esi, emitter
        mov   edi, 0x1234
        mov   ebp, 0x5678
        mov   stackBefore, esp
        call  EffectEntryHook
        mov   stackAfter, esp
        mov   keptB, ebx
        mov   keptS, esi
        mov   keptD, edi
        mov   keptP, ebp
        popad
    }
    if (keptB != uint32_t(uintptr_t(part)) || keptS != uint32_t(uintptr_t(emitter)) || keptD != 0x1234 || keptP != 0x5678 || stackAfter != stackBefore) { ++bad; printf("FAIL registers\n"); }
    return int(result);
}
static void Check(const char* what, int got, int want) { if (got != want) { ++bad; printf("FAIL %s: %d, expected %d\n", what, got, want); } }

int main()
{
    g_effectEntryOn = reinterpret_cast<uintptr_t>(&On); g_effectEntrySkip = reinterpret_cast<uintptr_t>(&Skip);
    for (int mask = 0; mask < 4; ++mask) {
        g_hideRipperGlow = mask & 1; g_hideBladeGlow = (mask & 2) != 0;
        const int red = mask & 1, blue = mask >> 1;
        Check("Ripper edges", Run(0x10010, 100, -3, 0), red);
        Check("Ripper sparks on the body", Run(0x10010, 100, 5, 0), 0);
        Check("end burst of Ripper Mode", Run(0x10010, 0x66, -3, 0), 0);
        Check("Blade Mode in Ripper Mode", Run(0, 0, -3, 0), blue);
        Check("Blade Mode", Run(0, 2, -3, 0), blue);
        Check("slow motion without blue", Run(0, 1, -3, 0), 0);
        Check("other effect of package 0", Run(0, 94, -3, 0), 0);
        Check("effect 0 of another package", Run(0x20010, 0, -3, 0), 0);
        Check("switched off in the data", Run(0x20010, 7, 1, 0x20000000), 1);
    }
    Check("one log line each", logs, 2);
    printf(bad ? "RESULT: FAIL (%d)\n" : "screen effects: PASS\n", bad);
    return bad != 0;
}
