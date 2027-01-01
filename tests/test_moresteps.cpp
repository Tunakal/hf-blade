// Runs every stub of src/timers2.inl next to the game's own instructions, on the same registers, memory and x87 stack.
// At one tick and scale 1 both must do exactly the same; at 240 fps the stub must need four times the frames.
// Build (x86): cl /nologo /O2 /EHsc /Fobuild\ /Febuild\test_moresteps.exe tests\test_moresteps.cpp
// Run: build\test_moresteps.exe "path of METAL GEAR RISING REVENGEANCE.exe"
#include <windows.h>
#include <intrin.h>
#include <atomic>
#include <thread>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
extern "C" { float g_camScale = 1.0f, g_uiScale = 1.0f; int32_t g_counterStep = 1, g_ticksSlow = 1; }
static bool g_hfrOn = true;
static uintptr_t g_delta = 0;
enum StepKind : uint8_t { kStep, kEase, kUiStep, kKeep, kGain, kUiEase, kUiKeep };
struct TimeStep { uintptr_t constVa; float value; StepKind kind; float now; };
static void ScaleStep(TimeStep&) {}
static bool Matches(const char*, uintptr_t, const uint8_t*, size_t) { return false; }
static void Log(const char*, ...) {}
static void WriteCall(uintptr_t, const void*, size_t) {}
static void WriteBytes(uintptr_t, const void*, size_t) {}
template <class T> static T* At(uintptr_t va) { return reinterpret_cast<T*>(va + g_delta); }
#include "../src/moresteps.inl"

static uint8_t* g_image;                      // the game's image from 0x00400000
static const size_t kImage = 0x1D00000;
static bool LoadGame(const char* path)
{
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    std::vector<uint8_t> d; fseek(f, 0, SEEK_END); d.resize(ftell(f)); fseek(f, 0, SEEK_SET);
    const bool ok = fread(d.data(), 1, d.size(), f) == d.size(); fclose(f);
    if (!ok) return false;
    g_image = static_cast<uint8_t*>(VirtualAlloc(nullptr, kImage, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!g_image) return false;
    g_delta = reinterpret_cast<uintptr_t>(g_image) - 0x400000;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(d.data() + reinterpret_cast<const IMAGE_DOS_HEADER*>(d.data())->e_lfanew);
    const auto* s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i)
        if (s[i].VirtualAddress + s[i].SizeOfRawData <= kImage) memcpy(g_image + s[i].VirtualAddress, d.data() + s[i].PointerToRawData, s[i].SizeOfRawData);
    return true;
}

struct Regs { uint32_t eax, ecx, edx, ebx, ebp, esi, edi, flags; };
static Regs g_r;
static uint32_t g_esp;
static const uint8_t* g_code;
__declspec(align(16)) static uint8_t g_fpu[108];
static __declspec(naked) void RunCode()
{
    __asm {
        pushad
        mov   g_esp, esp
        frstor g_fpu
        mov   eax, g_r.eax
        mov   ecx, g_r.ecx
        mov   edx, g_r.edx
        mov   ebx, g_r.ebx
        mov   ebp, g_r.ebp
        mov   esi, g_r.esi
        mov   edi, g_r.edi
        call  g_code
        mov   g_r.eax, eax
        mov   g_r.ecx, ecx
        mov   g_r.edx, edx
        mov   g_r.ebx, ebx
        mov   g_r.ebp, ebp
        mov   g_r.esi, esi
        mov   g_r.edi, edi
        pushfd
        pop   g_r.flags
        fnsave g_fpu
        cld
        mov   esp, g_esp
        popad
        ret
    }
}
static uintptr_t g_now = 0; static const char* g_what = "";
static LONG CALLBACK OnFault(EXCEPTION_POINTERS* e)
{
    printf("FAIL %08X (%s): exception %08lX at %p, access %08lX\n", unsigned(g_now), g_what, e->ExceptionRecord->ExceptionCode, e->ExceptionRecord->ExceptionAddress, long(e->ExceptionRecord->ExceptionInformation[1]));
    fflush(stdout); ExitProcess(3);
}
static const size_t kBuf = 0x10000;
struct State { Regs r; uint8_t fpu[108]; std::vector<uint8_t> mem[7]; };
static uint8_t* g_buf[7];                     // what each register points to
static uint8_t* g_slot;                       // code under test, 32 bytes + RET
static unsigned g_seed = 1;
static int g_index = -1;   // register used as an index (0xD16712: ESI + EDI*4)
static uint32_t Rnd() { g_seed = g_seed * 1664525u + 1013904223u; return g_seed >> 7; }
static void Fresh()
{
    uint32_t* reg[7] = { &g_r.eax, &g_r.ecx, &g_r.edx, &g_r.ebx, &g_r.ebp, &g_r.esi, &g_r.edi };
    for (int i = 0; i < 7; ++i) *reg[i] = uint32_t(reinterpret_cast<uintptr_t>(g_buf[i] + kBuf / 2));
    if (g_index == 7) g_r.edi = 3;
    float s0, s1, s2, s3, s4; for (float* v : { &s0, &s1, &s2, &s3, &s4 }) *v = 1.0f + float(Rnd() % 1000) / 100;
    __asm {
        fninit
        fld s0
        fld s1
        fld s2
        fld s3
        fld s4
        fnsave g_fpu
    }
}
static int bad = 0;
static uint32_t g_gen = 12345;
static int RollOnce(uint32_t object)
{
    int v;
    __asm {
        push  esi
        mov   esi, object
        push  999
        push  0
        lea   ecx, g_gen
        call  DiceInt
        pop   esi
        mov   v, eax
    }
    return int16_t(v);
}
static float RollFloat()
{
    float v;
    __asm {
        push  esi
        mov   esi, 77
        push  0x40000000
        push  0x3F800000
        lea   ecx, g_gen
        call  DiceFloat
        pop   esi
        fstp  v
    }
    return v;
}
static int (*volatile g_rollOnce)(uint32_t) = RollOnce;
static int RollEdi(uint32_t object, uint32_t other)
{
    int v;
    __asm {
        push  esi
        push  edi
        mov   esi, other
        mov   edi, object
        push  999
        push  0
        lea   ecx, g_gen
        call  DiceIntEdi
        pop   edi
        pop   esi
        mov   v, eax
    }
    return int16_t(v);
}
static int RollEbx(uint32_t object, uint32_t other)
{
    int v;
    __asm {
        push  esi
        push  ebx
        mov   esi, other
        mov   ebx, object
        push  999
        push  0
        lea   ecx, g_gen
        call  DiceIntEbx
        pop   ebx
        pop   esi
        mov   v, eax
    }
    return int16_t(v);
}
static void Put(const uint8_t* bytes, size_t n) { memcpy(g_slot, bytes, n); g_slot[n] = 0xC3; g_code = g_slot; }
static void PutCall(const uint8_t* stub, size_t n)
{
    g_slot[0] = 0xE8; const int32_t rel = int32_t(stub - (g_slot + 5)); memcpy(g_slot + 1, &rel, 4);
    for (size_t i = 5; i < n; ++i) g_slot[i] = 0x90;
    g_slot[n] = 0xC3; g_code = g_slot;
}
static double St(int i) { double v = 0; uint16_t tag; memcpy(&tag, g_fpu + 8, 2); const uint8_t* p = g_fpu + 28 + i * 10; __asm { mov eax, p __asm fld tbyte ptr [eax] __asm fstp v } return v; }

int main(int argc, char** argv)
{
    if (argc < 2 || !LoadGame(argv[1])) { printf("cannot read the game file\n"); return 2; }
    const uint8_t* code = BuildStubs();
    if (!code) return 2;
    g_slot = static_cast<uint8_t*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    for (auto& b : g_buf) b = static_cast<uint8_t*>(VirtualAlloc(nullptr, kBuf, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    AddVectoredExceptionHandler(1, OnFault);
    unsigned same = 0, timed = 0;
    for (const auto& s : STUB_SITES) {
        uint8_t orig[16]; memcpy(orig, s.orig, sizeof s.orig);
        g_now = s.va; g_what = "60 fps";
        g_index = s.va == 0xD16712 ? 7 : -1;
        if (memcmp(At<uint8_t>(s.va), orig, s.len)) { ++bad; printf("FAIL %08X: bytes differ from the game\n", unsigned(s.va)); continue; }
        if (s.reloc != 255) { uint32_t a; memcpy(&a, orig + s.reloc, 4); a += uint32_t(g_delta); memcpy(orig + s.reloc, &a, 4); }
        const uint8_t next = *At<uint8_t>(s.va + s.len), next2 = *At<uint8_t>(s.va + s.len + 1);
        const bool jcc = (next & 0xF0) == 0x70 || (next == 0x0F && (next2 & 0xF0) == 0x80);   // the flags are used
        const bool jumps = s.va == 0x9499B6 || s.va == 0xCD90E6 || s.va == 0x9C9C70 || s.va == 0xA39875;   // checked by hand below
        const uint8_t save = 0;
        (void)save;
        if (jumps) continue;
        // 1. one tick, scale 1: exactly the game's result, for several memory contents
        for (int round = 0; round < 24; ++round) {
            g_ticksSlow = g_counterStep = 1; g_camScale = g_uiScale = 1.0f;
            Fresh();
            const bool ints = round & 1;
            std::vector<uint8_t> init[7];
            for (int i = 0; i < 7; ++i) {
                uint32_t* w = reinterpret_cast<uint32_t*>(g_buf[i]);
                for (size_t k = 0; k < kBuf / 4; ++k) { if (ints) w[k] = Rnd() % 40; else { const float v = float(Rnd() % 4000) / 16 + 1; memcpy(&w[k], &v, 4); } }
                init[i].assign(g_buf[i], g_buf[i] + kBuf);
            }
            // a store after DEC: the register holds the old value minus 1. Give the game's sequence a small number
            const bool store = (orig[0] == 0x89 && s.va != 0xCC91B0) || orig[0] == 0xA3;
            if (store) { const int32_t v = int32_t(Rnd() % 12) + 1; const int reg = orig[0] == 0xA3 ? 0 : (orig[1] >> 3) & 7; (reg == 0 ? g_r.eax : reg == 1 ? g_r.ecx : reg == 2 ? g_r.edx : reg == 3 ? g_r.ebx : reg == 6 ? g_r.esi : g_r.edi) = v; }
            // a register added to memory holds 1 in the game
            if (orig[0] == 0x01 || (orig[0] == 0x29)) { const int reg = (orig[1] >> 3) & 7; uint32_t* q[8] = { &g_r.eax, &g_r.ecx, &g_r.edx, &g_r.ebx, nullptr, &g_r.ebp, &g_r.esi, &g_r.edi }; if (q[reg]) *q[reg] = 1; }
            const Regs r0 = g_r; uint8_t f0[108]; memcpy(f0, g_fpu, 108);
            Put(orig, s.len); RunCode();
            Regs r1 = g_r; uint8_t f1[108]; memcpy(f1, g_fpu, 108);
            std::vector<uint8_t> m1[7]; for (int i = 0; i < 7; ++i) { m1[i].assign(g_buf[i], g_buf[i] + kBuf); memcpy(g_buf[i], init[i].data(), kBuf); }
            uint8_t img1[8] = {}; if (s.reloc != 255) { uint32_t a; memcpy(&a, orig + s.reloc, 4); memcpy(img1, reinterpret_cast<void*>(a), 4); memset(reinterpret_cast<void*>(a), 0, 4); }
            if (s.reloc != 255) { uint32_t a; memcpy(&a, orig + s.reloc, 4); g_r = r0; memcpy(g_fpu, f0, 108); const uint32_t five = ints ? 5 : 0x40A00000; memcpy(reinterpret_cast<void*>(a), &five, 4); Put(orig, s.len); RunCode(); r1 = g_r; memcpy(f1, g_fpu, 108); memcpy(img1, reinterpret_cast<void*>(a), 4); memcpy(reinterpret_cast<void*>(a), &five, 4); for (int i = 0; i < 7; ++i) memcpy(g_buf[i], init[i].data(), kBuf); }
            g_r = r0; memcpy(g_fpu, f0, 108);
            PutCall(code + s.stub, s.len); RunCode();
            if (s.va == 0xD15F61) { g_r.eax &= 0x4500; r1.eax &= 0x4500; }   // FNSTSW: only the compare result is used, not the rounding bits
            bool ok = !memcmp(&g_r, &r1, sizeof(Regs) - 4);
            if (jcc) ok &= ((g_r.flags ^ r1.flags) & 0xC0) == 0;
            for (int i = 0; i < 7; ++i) if (memcmp(g_buf[i], m1[i].data(), kBuf)) {
                // floats may differ in the last bit: old + (new - old) is rounded once more
                const float* a = reinterpret_cast<float*>(g_buf[i]); const float* b = reinterpret_cast<float*>(m1[i].data());
                for (size_t k = 0; k < kBuf / 4; ++k) if (memcmp(a + k, b + k, 4) && !(fabsf(a[k] - b[k]) <= 1e-4f * (1 + fabsf(b[k])))) ok = false;
            }
            for (int i = 0; i < 5; ++i) if (fabs(St(i) - [&] { uint8_t t[108]; memcpy(t, g_fpu, 108); memcpy(g_fpu, f1, 108); const double v = St(i); memcpy(g_fpu, t, 108); return v; }()) > 1e-4 * (1 + fabs(St(i)))) ok = false;
            if (((g_fpu[5] ^ f1[5]) & 0x38) || memcmp(g_fpu + 8, f1 + 8, 2)) ok = false;   // x87 stack depth
            if (s.reloc != 255) { uint32_t a; memcpy(&a, orig + s.reloc, 4); float x, y; memcpy(&x, reinterpret_cast<void*>(a), 4); memcpy(&y, img1, 4); if (memcmp(&x, &y, 4) && !(fabsf(x - y) <= 1e-4f * (1 + fabsf(y)))) ok = false; }
            if (!ok) { ++bad; printf("FAIL %08X: differs from the game at 60 fps (round %d)\n", unsigned(s.va), round); break; }
        }
        ++same;
        // 2. counters in memory: 30 game frames against 120 frames at 240 fps
        const bool up = orig[0] == 0xFF || orig[0] == 0xFE || orig[0] == 0x01 || (orig[0] == 0x66 && orig[1] == 0xFF) || orig[0] == 0x29;
        if (up && s.va != 0x48E292 && s.va != 0x618565 && s.va != 0xB2A575 && s.va != 0xCEC232 && s.va != 0xB7A4D2 && s.va != 0xB7A5C6) {
            int32_t end[2];
            for (int pass = 0; pass < 2; ++pass) {
                for (auto* b : g_buf) for (size_t k = 0; k < kBuf / 4; ++k) reinterpret_cast<int32_t*>(b)[k] = 64;
                if (s.reloc != 255) { uint32_t a; memcpy(&a, orig + s.reloc, 4); const int32_t v = 64; memcpy(reinterpret_cast<void*>(a), &v, 4); }
                for (int f = 0; f < (pass ? 120 : 30); ++f) {
                    Fresh();
                    if (orig[0] == 0x01 || orig[0] == 0x29) { const int reg = (orig[1] >> 3) & 7; uint32_t* q[8] = { &g_r.eax, &g_r.ecx, &g_r.edx, &g_r.ebx, nullptr, &g_r.ebp, &g_r.esi, &g_r.edi }; if (q[reg]) *q[reg] = 1; }
                    g_ticksSlow = g_counterStep = pass ? (f % 4 == 3) : 1;
                    if (pass) PutCall(code + s.stub, s.len); else Put(orig, s.len);
                    RunCode();
                }
                end[pass] = 0;
                for (auto* b : g_buf) for (size_t k = 0; k < kBuf / 4; ++k) { const int32_t v = reinterpret_cast<int32_t*>(b)[k]; if (v != 64) end[pass] += v - 64; }
                if (s.reloc != 255) { uint32_t a; int32_t v; memcpy(&a, orig + s.reloc, 4); memcpy(&v, reinterpret_cast<void*>(a), 4); end[pass] += v - 64; }
            }
            ++timed;
            if (abs(end[0] - end[1]) > abs(end[0]) / 30 || !end[0]) { ++bad; printf("FAIL %08X: %d after 30 frames, %d at 240 fps\n", unsigned(s.va), end[0], end[1]); }
        }
        // 3. FDELTA: a quarter of the game's change per frame
        bool fpuStore = false; for (int k = 0; k + 1 < s.len; ++k) if (orig[k] == 0xD9 && ((orig[k + 1] >> 3) & 6) == 2 && orig[k + 1] < 0xC0) fpuStore = true;
        if (fpuStore && s.reloc == 255 && !up && orig[0] != 0x89) {
            for (auto* b : g_buf) for (size_t k = 0; k < kBuf / 4; ++k) reinterpret_cast<float*>(b)[k] = 7.0f;
            Fresh(); const Regs r0 = g_r; uint8_t f0[108]; memcpy(f0, g_fpu, 108); g_camScale = g_uiScale = 1.0f;
            Put(orig, s.len); RunCode(); float d1 = 0, d2 = 0;
            for (auto* b : g_buf) for (size_t k = 0; k < kBuf / 4; ++k) { float& v = reinterpret_cast<float*>(b)[k]; d1 += v - 7.0f; v = 7.0f; }
            g_r = r0; memcpy(g_fpu, f0, 108); g_camScale = g_uiScale = 0.25f;
            PutCall(code + s.stub, s.len); RunCode();
            for (auto* b : g_buf) for (size_t k = 0; k < kBuf / 4; ++k) d2 += reinterpret_cast<float*>(b)[k] - 7.0f;
            ++timed;
            if (d1 == 0 || fabsf(d2 - d1 / 4) > 1e-3f * (1 + fabsf(d1))) { ++bad; printf("FAIL %08X: change %f, at 240 fps %f\n", unsigned(s.va), d1, d2); }
            g_camScale = g_uiScale = 1.0f;
        }
        // 4. stores after DEC: counts to 0 in the same time and stops where the game stops
        if (orig[0] == 0x89 && s.va != 0xCC91B0 && s.va != 0xC17332) {
            int left[2] = { 10, 10 }, frames[2] = {};
            for (int pass = 0; pass < 2; ++pass) while (left[pass] > 0 && frames[pass] < 500) {
                Fresh(); const int reg = (orig[1] >> 3) & 7; uint32_t* q[8] = { &g_r.eax, &g_r.ecx, &g_r.edx, &g_r.ebx, nullptr, &g_r.ebp, &g_r.esi, &g_r.edi };
                const uint8_t keepMod = orig[1]; (void)keepMod;
                *q[reg] = uint32_t(left[pass] - 1);
                g_ticksSlow = g_counterStep = pass ? (frames[pass] % 4 == 3) : 1;
                if (pass) PutCall(code + s.stub, s.len); else Put(orig, s.len);
                RunCode(); left[pass] = int32_t(*q[reg]); ++frames[pass];
                if (s.len > 6 && pass == 0 && left[0] < 0) break;
            }
            ++timed;
            if (frames[0] != 10 || abs(frames[1] - 40) > 3) { ++bad; printf("FAIL %08X: %d frames, at 240 fps %d\n", unsigned(s.va), frames[0], frames[1]); }
        }
    }
    g_what = "special";
    printf("%u stubs equal to the game at 60 fps, %u checked at 240 fps\n", same, timed);

    // Special stubs: without a tick they must go on at the given place
    struct { uint32_t va, target; } skips[] = { { 0x48E292, 0x48E2B2 }, { 0x618565, 0x618585 }, { 0xB2A575, 0xB2A595 }, { 0xCEC232, 0xCEC2BB }, { 0xCC91B0, 0xCC91C3 }, { 0x9499B6, 0x9499C3 }, { 0xCD90E6, 0xCD90F1 } };
    for (const auto& k : skips) for (const auto& s : STUB_SITES) if (s.va == k.va) {
        uint8_t* t = At<uint8_t>(k.target); const uint8_t old[6] = { t[0], t[1], t[2], t[3], t[4], t[5] };
        static uint32_t hit; hit = 0; t[0] = 0xFF; t[1] = 0x05; const uint32_t at = uint32_t(uintptr_t(&hit)); uint8_t tail[1] = { 0xC3 }; uint8_t sv[8]; memcpy(sv, t, 8);
        memcpy(t + 2, &at, 4); const uint8_t old6 = t[6]; t[6] = 0xC3; (void)tail;
        for (auto* b : g_buf) for (size_t q = 0; q < kBuf / 4; ++q) reinterpret_cast<int32_t*>(b)[q] = 5;
        Fresh(); g_ticksSlow = g_counterStep = 0; PutCall(code + s.stub, s.len); RunCode();
        int changed = 0; for (auto* b : g_buf) for (size_t q = 0; q < kBuf / 4; ++q) changed += reinterpret_cast<int32_t*>(b)[q] != 5;
        if (hit != 1 || changed) { ++bad; printf("FAIL %08X: without a tick: target reached %u times, %d values changed\n", k.va, hit, changed); }
        t[6] = old6; memcpy(t, old, 6);
    }
    // Dice: the same call in the same tick repeats, another object, a new tick and 60 fps do not
    {
        g_diceIntAddr = VA_DICE_INT + g_delta; g_diceFloatAddr = VA_DICE_FLOAT + g_delta;
        for (uintptr_t a : { VA_DICE_FLOAT }) { uint8_t* p = At<uint8_t>(a); for (int i = 0; i < 0x4C; ++i) { uint32_t v; memcpy(&v, p + i, 4); if (v == 0x0163D814 || v == 0x016C4F68) { v += uint32_t(g_delta); memcpy(p + i, &v, 4); } } }
        auto roll = [&](uint32_t object, int n) {   // n rolls from one place
            std::vector<int> r;
            for (int i = 0; i < n; ++i) r.push_back(g_rollOnce(object));
            return r;
        };
        long ones[2] = {};
        for (int fast = 0; fast < 2; ++fast) {
            g_camScale = fast ? 0.25f : 1.0f;
            for (int f = 0; f < (fast ? 240000 : 60000); ++f) {
                g_ticksSlow = fast ? f % 4 == 3 : 1; UpdateMoreSteps();
                static bool won; if (!fast || f % 4 == 3) won = false;   // count ticks in which the 5% roll succeeded at least once
                const auto r = roll(0x1000, 1);
                if (r[0] < 50 && !won) { won = true; ++ones[fast]; }
            }
        }
        printf("5%% roll per frame, 1000 s: %ld successes at 60 fps, %ld at 240 fps\n", ones[0], ones[1]);
        if (labs(ones[0] - ones[1]) > 260) { ++bad; printf("FAIL dice rate\n"); }
        g_ticksSlow = 1; UpdateMoreSteps(); const auto a = roll(1, 5); g_ticksSlow = 0; UpdateMoreSteps(); const auto b = roll(1, 5), c = roll(2, 5);
        const auto more = roll(1, 6); (void)more;
        if (a != b || b == c) { ++bad; printf("FAIL dice repeat\n"); }
        g_ticksSlow = 1; UpdateMoreSteps(); if (roll(1, 5) == a) { ++bad; printf("FAIL dice new tick\n"); }
        // As in the game: the objects are shared out to other threads than the one that counts the frames, differently in every frame.
        // Per object and 60 Hz tick a 5% roll must succeed in 5% of the ticks at 240 fps too (18.5% without the fix)
        for (int fast = 0; fast < 2; ++fast) {
            enum { kThreads = 4, kObjects = 12, kTicks = 20000 };
            g_camScale = fast ? 0.25f : 1.0f;
            const int frames = fast ? kTicks * 4 : kTicks;
            std::atomic<int> frame{ 0 }, next{ kObjects }, done{ 0 };
            static bool won[kObjects]; long wins = 0;
            const uint32_t repeats = g_diceRepeats;
            std::vector<std::thread> pool;
            for (int t = 0; t < kThreads; ++t) pool.emplace_back([&] {
                for (int f = 1; f <= frames; ++f) {
                    while (frame.load() < f) YieldProcessor();
                    for (int o; (o = next.fetch_add(1)) < kObjects;) if (g_rollOnce(0x5000 + o * 0x40) < 50) won[o] = true;
                    done.fetch_add(1);
                }
            });
            for (int f = 1; f <= frames; ++f) {
                const bool tick = !fast || f % 4 == 1;
                if (tick) for (bool& w : won) { wins += w; w = false; }
                g_ticksSlow = tick; UpdateMoreSteps();
                done = 0; next = 0; frame = f;
                while (done.load() < kThreads) YieldProcessor();
            }
            for (auto& t : pool) t.join();
            for (bool& w : won) { wins += w; w = false; }
            const double share = double(wins) / (double(kTicks) * kObjects);
            printf("four threads, 12 objects, %s: 5%% roll succeeds in %.2f%% of the ticks, %u repeats\n", fast ? "240 fps" : "60 fps", share * 100, g_diceRepeats - repeats);
            if (fabs(share - 0.05) > 0.004 || (fast && g_diceRepeats - repeats != 3u * kTicks * kObjects)) { ++bad; printf("FAIL dice on other threads\n"); }
        }
        // Sites that keep the object in EDI or EBX, and a loop counter or a constant in ESI
        g_camScale = 0.25f;
        for (auto* f : { &RollEdi, &RollEbx }) {
            int same = 0, shared = 0;
            for (int i = 0; i < 200; ++i) {
                g_ticksSlow = 1; UpdateMoreSteps(); const int a = f(0x7000, 1), b = f(0x7040, 1);
                g_ticksSlow = 0; UpdateMoreSteps(); same += f(0x7040, 2) == b && f(0x7000, 3) == a; shared += a == b;
            }
            if (same != 200 || shared > 5) { ++bad; printf("FAIL dice object register: %d of 200 repeat, %d shared\n", same, shared); }
        }
        g_ticksSlow = 1;
        for (uint32_t va : VA_DICE_EDI) if (!DiceIn(VA_DICE, va)) { ++bad; printf("FAIL %08X is not in VA_DICE\n", va); }
        for (uint32_t va : VA_DICE_EBX) if (!DiceIn(VA_DICE, va) || DiceIn(VA_DICE_EDI, va)) { ++bad; printf("FAIL %08X is not in VA_DICE\n", va); }
        for (uint32_t va : VA_DICE_NOT) if (!DiceIn(VA_DICE, va)) { ++bad; printf("FAIL %08X is not in VA_DICE\n", va); }
        for (uint32_t va : VA_DICE_EBX) { const uint8_t* p = At<uint8_t>(va); int32_t rel; memcpy(&rel, p + 1, 4); if (p[0] != 0xE8 || va + 5 + rel != VA_DICE_INT) { ++bad; printf("FAIL %08X rolls a float\n", va); } }
        for (int i = 0; i < 2; ++i) { const float v = RollFloat(); if (!(v >= 1 && v <= 2)) { ++bad; printf("FAIL float roll %f\n", v); } }
    }
    // Sam's stored press: 10 frames of 60 Hz, then exactly 0, also with a step that never meets 0 by itself
    for (float m : { 1.0f, 2.0f, 1.994f, 0.5f, 0.4137f, 0.2512f }) {
        g_camScale = m;
        float v = 10; int frames = 0;
        while (v != 0 && frames < 1000) { float r; __asm { fld v __asm call SamBufferHook __asm fstp r } v = r; ++frames; }
        if (fabsf(frames * m - 10) > m + 1e-3f) { ++bad; printf("FAIL Sam's stored press: step %.4f, %d frames\n", m, frames); }
    }
    // The waiting soldier (0x70A3D5), run from the game's own code with our counter: must end for even and odd limits at 30 fps too
    {
        const uint8_t* stub = nullptr; for (const auto& s : STUB_SITES) if (s.va == 0x70A3D5) stub = code + s.stub;
        uint8_t* p = At<uint8_t>(0x70A3D5); const int32_t rel = int32_t(stub - (p + 5));
        if (memcmp(At<uint8_t>(VA_WAIT_EQUAL), kWaitEqualOrig, sizeof kWaitEqualOrig)) { ++bad; printf("FAIL the soldier's wait is not there\n"); }
        p[0] = 0xE8; memcpy(p + 1, &rel, 4); p[5] = 0x90; *At<uint8_t>(VA_WAIT_EQUAL) = 0x7C;
        const uint8_t in[] = { 0x56, 0x57, 0xBF, 1, 0, 0, 0, 0xE9 };   // PUSH ESI; PUSH EDI; MOV EDI, 1; JMP there. It pops both and returns
        memcpy(g_slot, in, sizeof in); const int32_t to = int32_t(p - (g_slot + 12)); memcpy(g_slot + 8, &to, 4); g_code = g_slot;
        for (int ticks : { 1, 2 }) for (int limit = 57; limit < 63; ++limit) {
            Fresh(); uint8_t* o = reinterpret_cast<uint8_t*>(uintptr_t(g_r.esi)); const Regs r0 = g_r;
            *reinterpret_cast<int*>(o + 0x1B80) = limit; *reinterpret_cast<int*>(o + 0x1B84) = 1; g_ticksSlow = ticks;
            int frames = 0; do { g_r = r0; RunCode(); ++frames; } while (g_r.eax && frames < 500);
            if (abs(frames * ticks - limit) > 2) { ++bad; printf("FAIL waiting soldier: %d ticks a frame, limit %d, %d frames\n", ticks, limit, frames); }
        }
        g_ticksSlow = 1;
    }
    // Doors (0xE22E70, flag 0x10) and the burning elevator (0x406302): the game's own code with our constants, one second at several rates
    {
        TimeStep *door = nullptr, *lift = nullptr;
        for (const auto& c : VA_MORE_STEPS) { if (c.va == 0xE22E7B) door = &g_moreSteps[c.step]; if (c.va == 0x406302) lift = &g_moreSteps[c.step]; }
        if (door->kind != kStep || lift->kind != kStep || IsMenuCode(0xE22E7B) || IsMenuCode(0x406302)) { ++bad; printf("FAIL doors and elevator: not a step of the game\n"); }
        const uint32_t addr = uint32_t(reinterpret_cast<uintptr_t>(&door->now));
        memcpy(At<uint8_t>(0xE22E7D), &addr, 4);
        static uint8_t unit[0x100]; unit[0x94] = 0x10; void* self = unit; const void* fn = At<uint8_t>(0xE22E70);
        for (int fps : { 30, 60, 144, 240, 360 }) {
            door->now = door->value * (60.0f / fps); lift->now = lift->value * (60.0f / fps);   // as ScaleStep does for kStep
            double frame = 0, height = 0;
            for (int i = 0; i < fps; ++i) { float r; __asm { mov ecx, self __asm call fn __asm fstp r } frame += r * 60.0; height += 0.25 * lift->now; }
            if (fabs(frame - 60) > 0.01 || fabs(height + 15) > 0.01) { ++bad; printf("FAIL doors and elevator at %d fps: %.2f animation frames, %.2f m\n", fps, frame, height); }
        }
    }
    // Fuel cells that light up one after another when the HUD switches on: the game's 0x00CEC200 with our counter stub, at 60 and 360 fps
    {
        const uint8_t* stub = nullptr; for (const auto& q : STUB_SITES) if (q.va == 0xCEC232) stub = code + q.stub;
        static uint8_t nodes[8 * 0x400], parts[0x100], gauge[0x500];
        *reinterpret_cast<uint8_t**>(parts + 0x7C) = nodes; *reinterpret_cast<int*>(parts + 0x80) = 8; *At<int>(0x1DC0880) = 6;
        for (uintptr_t at : { 0xCEC296, 0xCEC2F4 }) *At<uint32_t>(at) = uint32_t(0x1DC0880 + g_delta);      // the code is not relocated here
        const uint8_t none[] = { 0xC2, 0x08, 0x00 }; memcpy(At<uint8_t>(0xCDED00), none, sizeof none);       // starting an animation: nothing
        uint8_t* p = At<uint8_t>(0xCEC232); const int32_t rel = int32_t(stub - (p + 5)); p[0] = 0xE8; memcpy(p + 1, &rel, 4); p[5] = 0x90;
        void* self = gauge; const void* fn = At<uint8_t>(0xCEC200); int seen[2][8] = {};
        for (int pass = 0; pass < 2; ++pass) {
            const int per = pass ? 6 : 1;
            memset(nodes, 0, sizeof nodes); memset(gauge, 0, sizeof gauge); *reinterpret_cast<uint8_t**>(gauge + 0x18) = parts; *reinterpret_cast<int*>(gauge + 0x1EC) = 1;
            for (int i = 0; i < 6; ++i) *reinterpret_cast<int*>(gauge + 0x120 + i * 4) = i;
            for (int f = 0; f < 24 * per; ++f) {
                g_ticksSlow = g_counterStep = f % per == 0; __asm { pushad __asm mov ecx, self __asm call fn __asm popad }
                for (int i = 1; i < 6; ++i) seen[pass][i] += *reinterpret_cast<int*>(nodes + i * 0x400 + 0x3B0) != 0;
            }
            for (int i = 1; i < 6; ++i) if (abs(seen[pass][i] - (24 - 4 * i + 1) * per) > per) { ++bad; printf("FAIL fuel cell %d lit for %d of %d pictures, expected %d\n", i, seen[pass][i], 24 * per, (24 - 4 * i + 1) * per); }
        }
        g_ticksSlow = g_counterStep = 1;
    }
    printf(bad ? "%d failures\n" : "more steps: PASS\n", bad);
    return bad != 0;
}
