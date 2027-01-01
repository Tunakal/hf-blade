// Sizes of the frame's drawing memory (src/primheap.inl). No game needed.
#include <windows.h>
#include <intrin.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
static uintptr_t g_delta = 0;
static uint8_t g_code[2][24];
static int g_writes = 0;
static bool g_match = true;
template <class T> static T* At(uintptr_t) { static uint8_t b[64]; return reinterpret_cast<T*>(b); }
static bool Matches(const char*, uintptr_t, const uint8_t*, size_t) { return g_match; }
static void Log(const char*, ...) {}
static void WriteJmp(uintptr_t, const void*, size_t) {}
static void WriteBytes(uintptr_t va, const void* data, size_t len)
{
    const int site = va >= 0x00A53234; const uintptr_t at = va - (site ? 0x00A53234 : 0x00A521FC);
    if (at + len <= 24) memcpy(g_code[site] + at, data, len);
    ++g_writes;
}
#include "../src/primheap.inl"
static int bad = 0;
static void Check(const char* what, bool ok) { if (!ok) { ++bad; printf("FAIL: %s\n", what); } }
int main()
{
    // what a frame needs, as measured on 2027-01-01 at 2560x1440: one effect that grows with the picture, and the rest
    const double effect = 1633824.0 / (2560.0 * 1440.0), rest = 1749984.0 - 1633824.0;
    static const struct { int w, h; } S[] = { { 1920, 1200 }, { 2560, 1080 }, { 2560, 1440 }, { 2560, 1600 }, { 3440, 1440 }, { 2880, 1800 }, { 3840, 2160 }, { 5120, 1440 }, { 5120, 2880 } };
    Check("the game's size does not hold 2560x1440", 1749984 > 0x34A000 / 2);
    for (const auto& s : S) {
        const uint32_t v = PrimBlockSize(1, s.w, s.h), i = PrimBlockSize(2, s.w, s.h);
        const double need = effect * s.w * s.h + rest * 4;      // four times the menu parts of that screen
        printf("%dx%d: %.2f MB of vertices per frame, needed about %.2f\n", s.w, s.h, v / 2097152.0, need / 1048576.0);
        Check("vertices fit", v / 2 > need); Check("indices grow alike", i > 0x20B000 && (i & 0xFFF) == 0 && (v & 0xFFF) == 0);
        Check("objects unchanged", PrimBlockSize(0, s.w, s.h) == 0x280000);
    }
    Check("1080p unchanged", PrimBlockSize(1, 1920, 1080) == 0x34A000 && PrimBlockSize(1, 1280, 720) == 0x34A000);
    Check("upper limit", PrimBlockSize(1, 7680, 4320) < 36u << 20);
    InstallPrimHeap("", 1920, 1080); InstallPrimHeap("", 0, 0); Check("nothing written at 1080p", g_writes == 0);
    g_match = false; InstallPrimHeap("", 2560, 1440); Check("nothing written without a match", g_writes == 0); g_match = true;
    for (auto& c : g_code) memcpy(c, kPrimSizes, 24);
    InstallPrimHeap("", 2560, 1440);
    for (auto& c : g_code) {
        Check("code around the sizes kept", c[0] == 0xC7 && c[8] == 0xC7 && c[16] == 0xC7 && c[11] == 0x14 && c[19] == 0x18);
        Check("sizes written", *reinterpret_cast<uint32_t*>(c + 4) == 0x280000 && *reinterpret_cast<uint32_t*>(c + 12) == PrimBlockSize(1, 2560, 1440) && *reinterpret_cast<uint32_t*>(c + 20) == PrimBlockSize(2, 2560, 1440));
    }
    printf(bad ? "%d failures\n" : "drawing memory: PASS\n", bad);
    return bad != 0;
}
