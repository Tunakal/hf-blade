// Runs the game's own Blade Mode stick history (0x00BD61B0 and its two copies) with src/inputwindow.inl's hook. Exit code 0 = pass.
// Build and run (x86): cl /nologo /O2 /EHsc /Fobuild\\ /Febuild\\test_stickhistory.exe tests\\test_stickhistory.cpp && build\\test_stickhistory.exe "<game exe>"
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
extern "C" int32_t g_ticksSlow = 1;
static uintptr_t g_delta = 0;
static bool Matches(const char*, uintptr_t, const uint8_t*, size_t) { return false; }
static void Log(const char*, ...) {}
static void WriteCall(uintptr_t, const void*, size_t) {}
#include "../src/inputwindow.inl"

// The game's array: vtable, data, count, capacity. Slot 2 (+8) appends two floats.
struct Hist { void** vt; float* data; uint32_t count, cap; };
static float store[64];
static void __fastcall Append(Hist* h, void*, const float* v) { h->data[h->count * 2] = v[0]; h->data[h->count * 2 + 1] = v[1]; ++h->count; }
static void* vt[4] = { nullptr, nullptr, reinterpret_cast<void*>(&Append), nullptr };
static Hist hist = { vt, store, 0, 20 };
static uint8_t obj[0x600];
static uint8_t* code;
static int bad = 0;
static uint16_t Step(float x, float y)
{
    uint16_t sw;
    __asm {
        pushad
        fninit
        lea   esi, obj
        push  0
        push  0
        push  esi
        push  esi              // the game's frame: two saved registers, then the two floats
        fld   x
        fld   y
        mov   eax, code
        call  eax
        add   esp, 16
        fnstsw sw
        popad
    }
    return sw;
}
int main(int argc, char** argv)
{
    FILE* f = argc > 1 ? fopen(argv[1], "rb") : nullptr;
    if (!f) { puts("give the game exe"); return 2; }
    fseek(f, 0, SEEK_END); std::vector<uint8_t> exe(ftell(f)); rewind(f); fread(exe.data(), 1, exe.size(), f); fclose(f);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS32*>(exe.data() + reinterpret_cast<IMAGE_DOS_HEADER*>(exe.data())->e_lfanew);
    auto* s = IMAGE_FIRST_SECTION(nt);
    code = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    *reinterpret_cast<Hist**>(obj + 0x170) = &hist;
    for (uintptr_t va : VA_STICK_HISTORY) {
        const uint32_t rva = uint32_t(va - 0x400000);
        if (rva + 0x80 > s->VirtualAddress + s->SizeOfRawData) return 1;
        memcpy(code + 1, exe.data() + s->PointerToRawData + rva - s->VirtualAddress, 0x6B);
        code[0] = 0x90;                                       // NOP, so that the CALL into this copy leaves room
        // the copy runs with a return address on top: shift the frame by 4 with POP ECX / PUSH ECX around it
        uint8_t* body = code + 0x100; body[0] = 0x8F; body[1] = 0x05; static uint32_t ret; uint32_t a = uint32_t(uintptr_t(&ret)); memcpy(body + 2, &a, 4);
        memcpy(body + 6, code + 1, 0x6B); body[6 + 0x6B] = 0xFF; body[7 + 0x6B] = 0x35; memcpy(body + 8 + 0x6B, &a, 4); body[12 + 0x6B] = 0xC3;
        uint8_t* site = body + 6;
        if (memcmp(site, kStickHistoryOrig, sizeof kStickHistoryOrig)) { ++bad; printf("FAIL 0x%08X: bytes\n", unsigned(va)); continue; }
        uint8_t* keep = code; code = body;
        for (int hook = 0; hook < 2; ++hook) {
            if (hook) { site[0] = 0xE8; const int32_t rel = int32_t(reinterpret_cast<uint8_t*>(&StickHistoryHook) - (site + 5)); memcpy(site + 1, &rel, 4); site[5] = 0x90; }
            for (int fps : { 60, 240 }) {
                hist.count = 0;
                for (int i = 0; i < fps; ++i) {               // one second, the stick value is the time in ms
                    g_ticksSlow = fps == 60 || i % 4 == 0;
                    const uint16_t sw = Step(i * 1000.0f / fps, 1);
                    if ((sw >> 11) & 7 || sw & 0x40) { ++bad; printf("FAIL 0x%08X: x87 stack not empty (%04X)\n", unsigned(va), sw); break; }
                }
                float lo = store[0], hi = store[0];
                for (uint32_t i = 0; i < hist.count; ++i) { const float a1 = store[i * 2], b1 = store[i * 2 + 1], v = a1 == 1 ? b1 : a1; if (v < lo || i == 0) lo = v; if (v > hi || i == 0) hi = v; }
                const float span = hi - lo, want = hook || fps == 60 ? 316.7f : 79.2f;
                const bool ok = hist.count == 20 && span > want - 2 && span < want + 2;
                if (!ok) ++bad;
                printf("%s 0x%08X %s, %3d fps: %u positions over %.0f ms\n", ok ? "ok  " : "FAIL", unsigned(va), hook ? "now   " : "before", fps, hist.count, span);
            }
        }
        code = keep;
    }
    printf(bad ? "%d failures\n" : "stick history: PASS\n", bad);
    return bad != 0;
}
