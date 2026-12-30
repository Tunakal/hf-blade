// Runs the game's own controller listing (0x00DDB140) with 0 to 9 fake DirectInput devices, without and with src/padguard.inl. Exit code 0 = pass.
// Build and run (x86): cl /nologo /O2 /EHsc /Fobuild\\ /Febuild\\test_padguard.exe tests\\test_padguard.cpp && build\\test_padguard.exe "<game exe>"
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
static uintptr_t g_delta = 0;
extern "C" int32_t g_padListFull = 0;
template <class T> static T* At(uintptr_t va) { return reinterpret_cast<T*>(va + g_delta); }
static void Log(const char*, ...) {}
static bool Matches(const char* n, uintptr_t va, const uint8_t* b, size_t len) { const bool ok = !memcmp(At<uint8_t>(va), b, len); if (!ok) printf("bytes differ: %s\n", n); return ok; }
static void WriteJmp(uintptr_t va, const void* t, size_t len)
{
    uint8_t* p = At<uint8_t>(va); memset(p, 0x90, len); p[0] = 0xE9;
    const int32_t rel = int32_t(uintptr_t(t) - (uintptr_t(p) + 5)); memcpy(p + 1, &rel, 4);
}
#include "../src/padguard.inl"

struct Dev { void** vt; int refs, format, coop, objects; };
static Dev devs[10];
static int attached = 0, created = 0, xbox = -1;       // xbox: which device is an XBOX 360 pad
static HRESULT __stdcall Release(Dev* d) { return --d->refs; }
static HRESULT __stdcall Unacquire(Dev*) { return 0; }
static HRESULT __stdcall SetFormat(Dev* d, const void*) { ++d->format; return 0; }
static HRESULT __stdcall SetCoop(Dev* d, HWND, DWORD) { ++d->coop; return 0; }
static HRESULT __stdcall ListObjects(Dev* d, void*, void*, DWORD) { ++d->objects; return 0; }
static void* devVt[32];
struct Di { void** vt; };
static HRESULT __stdcall CreateDevice(Di*, const GUID*, Dev** out, void*) { Dev* d = &devs[created++]; d->refs = 1; *out = d; return 0; }
typedef BOOL (__stdcall* EnumFn)(const void*, void*);
static HRESULT __stdcall EnumDevices(Di*, DWORD, EnumFn cb, void* ref, DWORD)
{
    static uint8_t inst[0x244];                              // DIDEVICEINSTANCEA; the product name is at +0x12C
    for (int i = 0; i < attached; ++i) {
        strcpy_s(reinterpret_cast<char*>(inst + 0x12C), 64, i == xbox ? "Controller (XBOX 360 For Windows)" : "USB Headset");
        if (!cb(inst, ref)) break;
    }
    return 0;
}
static void* diVt[8];
static Di di = { diVt };
static uintptr_t faultAt = 0;
static int Filter(EXCEPTION_POINTERS* e) { faultAt = uintptr_t(e->ExceptionRecord->ExceptionAddress) - g_delta; return EXCEPTION_EXECUTE_HANDLER; }
static bool Run(int n)
{
    attached = n; created = 0; faultAt = 0; memset(devs, 0, sizeof devs); for (Dev& d : devs) d.vt = devVt;
    memset(At<uint8_t>(0x01DD0598), 0, 0x28);                // flags, pointers, key repeat
    *At<uint32_t>(0x01DD0804) = 0; *At<Di*>(0x01DD06E4) = &di;
    __try { reinterpret_cast<void (*)()>(At<void>(0x00DDB140))(); } __except (Filter(GetExceptionInformation())) { return false; }
    return true;
}
int main(int argc, char** argv)
{
    FILE* f = argc > 1 ? fopen(argv[1], "rb") : nullptr;
    if (!f) { puts("give the game exe"); return 2; }
    fseek(f, 0, SEEK_END); std::vector<uint8_t> exe(ftell(f)); rewind(f); fread(exe.data(), 1, exe.size(), f); fclose(f);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS32*>(exe.data() + reinterpret_cast<IMAGE_DOS_HEADER*>(exe.data())->e_lfanew);
    uint8_t* img = static_cast<uint8_t*>(VirtualAlloc(nullptr, nt->OptionalHeader.SizeOfImage, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!img) { puts("no memory"); return 2; }
    auto* s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i) memcpy(img + s[i].VirtualAddress, exe.data() + s[i].PointerToRawData, min(s[i].SizeOfRawData, max(s[i].Misc.VirtualSize, s[i].SizeOfRawData)));
    g_delta = uintptr_t(img) - nt->OptionalHeader.ImageBase;
    auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
    for (uint32_t o = 0; o < dir.Size;) {
        auto* b = reinterpret_cast<IMAGE_BASE_RELOCATION*>(img + dir.VirtualAddress + o); if (!b->SizeOfBlock) break;
        auto* e = reinterpret_cast<uint16_t*>(b + 1);
        for (uint32_t i = 0; i < (b->SizeOfBlock - 8) / 2; ++i) if (e[i] >> 12 == 3) *reinterpret_cast<uint32_t*>(img + b->VirtualAddress + (e[i] & 0xFFF)) += uint32_t(g_delta);
        o += b->SizeOfBlock;
    }
    if (!dir.Size) { puts("the exe has no relocations"); return 2; }
    devVt[2] = reinterpret_cast<void*>(&Release); devVt[8] = reinterpret_cast<void*>(&Unacquire); devVt[11] = reinterpret_cast<void*>(&SetFormat); devVt[13] = reinterpret_cast<void*>(&SetCoop); devVt[4] = reinterpret_cast<void*>(&ListObjects);
    diVt[3] = reinterpret_cast<void*>(&CreateDevice); diVt[4] = reinterpret_cast<void*>(&EnumDevices);
    int bad = 0, crashes = 0, seen = 0, lost = 0;
    for (int hook = 0; hook < 2; ++hook) {
        if (hook) { InstallPadGuard(); if (!g_padListBack) return 1; }
        for (int n = 0; n <= 9; ++n) for (xbox = -1; xbox < n; ++xbox) {
            g_padListFull = 0;
            const bool alive = Run(n);
            const int listed = *At<int>(0x01DD0804);
            const bool over = xbox >= 4 && xbox < 8;                                      // its flag lands on a pointer
            bool ok;
            if (!hook) {                                                                 // the game as it is
                if (n <= 4) ok = alive;
                else if (over) { ok = !alive; crashes += !alive; if (faultAt == 0x00DDB19C) ++seen; }
                else { ok = alive && !listed; lost += ok; }                              // every controller dropped
            } else {
                const int want = n < 4 ? n : 4;
                ok = alive && created == want && g_padListFull == (n > 4) && listed == (n > 0);
                for (int i = 0; i < want; ++i) ok &= *At<Dev*>(0x01DD05A8 + 4 * i) == &devs[i] && *At<int>(0x01DD0598 + 4 * i) == (i == xbox) && devs[i].refs == 1 && devs[i].format == 1 && devs[i].coop == 1 && devs[i].objects == 1;
                ok &= *At<int>(0x01DD05B8) == 0 && *At<int>(0x01DD05BC) == 0;             // key repeat settings untouched
            }
            if (!ok) ++bad;
            if (!ok || !alive || (!hook && n == 5)) printf("%s %s, %d devices, XBOX 360 pad: %d: %s 0x%08X\n", ok ? "ok  " : "FAIL", hook ? "now   " : "before", n, xbox, alive ? (listed ? "listed" : "none listed") : "crash at", unsigned(faultAt));
        }
    }
    printf("before: %d crashes (%d at 0x00DDB19C), %d times every controller dropped\n", crashes, seen, lost);
    if (!seen || !lost) ++bad;
    printf(bad ? "%d failures\n" : "controller list: PASS\n", bad);
    return bad != 0;
}
