// Runs the script counter of src/intcounters.inl (the scene after RAY's throw) as the game calls it. Exit code 0 = pass.
// Build and run (x86): cl /nologo /O2 /EHsc /Fobuild\ /Febuild\test_scriptcounter.exe tests\test_scriptcounter.cpp && build\test_scriptcounter.exe
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cmath>
extern "C" { int32_t g_ticksSlow = 1; }
static uintptr_t g_delta = 0;
static bool Matches(const char*, uintptr_t, const uint8_t*, size_t) { return true; }
static void Log(const char*, ...) {}
static void WriteCall(uintptr_t, const void*, size_t) {}
template <class T> static T* At(uintptr_t va) { return reinterpret_cast<T*>(va); }
#include "../src/intcounters.inl"

static int bad = 0;
static void Check(const char* what, double got, double want, double tol = 1e-5)
{
    if (!(fabs(got - want) <= tol)) { ++bad; printf("FAIL %s: %.6f, expected %.6f\n", what, got, want); }
}
static int __declspec(naked) __cdecl RunScript(int frames)   // the game's loop: local at [ESP+0x10], ESI must be 0 after the call
{
    __asm {
        push ebx
        push esi
        push edi
        push ebp
        mov  ebx, dword ptr [esp + 0x14]
        sub  esp, 0x14
        mov  dword ptr [esp + 0x10], 0
        mov  dword ptr [esp + 0x0C], 0x1234
    next:
        mov  esi, 0x55
        call CounterScriptRay
        test esi, esi
        jne  wrong
        dec  ebx
        jne  next
        cmp  dword ptr [esp + 0x0C], 0x1234
        jne  wrong
        mov  eax, dword ptr [esp + 0x10]
        jmp  done
    wrong:
        mov  eax, -1
    done:
        add  esp, 0x14
        pop  ebp
        pop  edi
        pop  esi
        pop  ebx
        ret
    }
}

int main()
{
    g_ticksSlow = 1; Check("script count, tick", RunScript(120), 120);
    g_ticksSlow = 0; Check("script count, no tick", RunScript(50), 0);
    g_ticksSlow = 2; Check("script count, two ticks", RunScript(30), 60);
    printf(bad ? "%d FAILED\n" : "PASS\n", bad);
    return bad != 0;
}
