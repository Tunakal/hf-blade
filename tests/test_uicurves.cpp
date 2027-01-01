// Interface curves (src/uicurves.inl): runs the game's own 0x00CABEC0 with and without the hook. Argument: path of the game exe.
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <vector>
static uint8_t* g_code;
static uint8_t* Map(uintptr_t va) { return g_code + (va - 0x00CABEC0); }
static bool Matches(const char*, uintptr_t va, const uint8_t* b, size_t n) { return !memcmp(Map(va), b, n); }
static void Log(const char*, ...) {}
static void WriteCall(uintptr_t va, const void* target, size_t len)
{
    uint8_t* p = Map(va); p[0] = 0xE8; const int32_t rel = int32_t(reinterpret_cast<const uint8_t*>(target) - (p + 5)); memcpy(p + 1, &rel, 4);
    for (size_t i = 5; i < len; ++i) p[i] = 0x90;
}
#include "../src/uicurves.inl"
#pragma pack(push, 1)
struct Key { float t; uint16_t v, pad; };
#pragma pack(pop)
struct Track { uint32_t keys, count, channel; float base, factor; };
typedef int(__stdcall* Eval)(float* out, const Track*, const Key*, uint32_t count, float t);
static int bad = 0;
static float At(const Track& tr, const std::vector<Key>& k, float t)
{
    float v = -999; uint16_t sw = 0; const Eval f = reinterpret_cast<Eval>(g_code);
    __asm fninit
    if (!f(&v, &tr, k.data(), uint32_t(k.size()), t)) { ++bad; printf("FAIL no value at %f\n", t); }
    __asm fnstsw sw
    if (sw & 0x3841) { ++bad; printf("FAIL x87 stack %04X\n", sw); }
    return v;
}
static Track Make(int channel, const std::vector<float>& times, const std::vector<float>& values, std::vector<Key>& keys)
{
    float lo = values[0], hi = values[0]; for (float v : values) { if (v < lo) lo = v; if (v > hi) hi = v; }
    const Track t = { 0, uint32_t(times.size()), uint32_t(channel), lo, (hi - lo) / 65535.0f };
    keys.clear(); for (size_t i = 0; i < times.size(); ++i) keys.push_back({ times[i], uint16_t(lroundf((values[i] - lo) / t.factor)), 0 });
    return t;
}
int main(int argc, char** argv)
{
    FILE* f = argc > 1 ? fopen(argv[1], "rb") : nullptr; if (!f) { printf("no game exe\n"); return 2; }
    std::vector<uint8_t> d(0xF00000); d.resize(fread(d.data(), 1, d.size(), f)); fclose(f);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(d.data() + reinterpret_cast<const IMAGE_DOS_HEADER*>(d.data())->e_lfanew);
    const IMAGE_SECTION_HEADER& sec = IMAGE_FIRST_SECTION(nt)[0];
    g_code = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    memcpy(g_code, d.data() + (0x00CABEC0 - 0x400000 - sec.VirtualAddress + sec.PointerToRawData), 0x130);

    // the turn of the lower right line as in core0007.uid, part 10: 180, -179.5, -178.1, -175.8 ... degrees at 1/60, 2/60 ...
    std::vector<float> time, deg = { 180, -179.5f, -178.1f, -175.8f, -172.9f, -169.3f }, rad; for (size_t i = 0; i < deg.size(); ++i) { time.push_back((i + 1) / 60.0f); rad.push_back(deg[i] * 3.14159265f / 180); }
    std::vector<Key> k; const Track turn = Make(5, time, rad, k);
    std::vector<Key> ks; const Track slow = Make(5, { 0.0f, 1.0f }, { 0.0f, 6.2831853f }, ks);           // a real turn over a second
    std::vector<Key> kp; const Track jump = Make(0, { 0.1f, 0.1166667f, 0.2f }, { -300.0f, 420.0f, 440.0f }, kp);
    std::vector<Key> km; const Track move = Make(1, { 0.1f, 0.1166667f, 0.2f }, { 10.0f, 60.0f, 80.0f }, km);
    std::vector<Key> ka; const Track alpha = Make(11, { 0.1f, 0.1166667f }, { 0.0f, 255.0f }, ka);
    auto Off = [&](float t) { const float c = cosf(At(turn, k, t)); return c > -0.97f; };    // the line lies flat (180 degrees) in this part of the turn
    int before = 0, after = 0, n = 0; for (float t = 1 / 60.0f; t < 0.083f; t += 1 / 360.0f) { ++n; before += Off(t); }
    const float s0 = At(slow, ks, 0.3f), m0 = At(move, km, 0.11f), a0 = At(alpha, ka, 0.11f), p0 = At(jump, kp, 0.11f);
    std::vector<float> at60; for (float t : time) at60.push_back(At(turn, k, t));
    InstallUiCurves("");
    for (float t = 1 / 60.0f; t < 0.083f; t += 1 / 360.0f) after += Off(t);
    printf("line drawn in a wrong direction: %d of %d pictures at 360 fps before, %d now\n", before, n, after);
    if (before < 3 || after) { ++bad; printf("FAIL turn\n"); }
    for (size_t i = 0; i < time.size(); ++i) if (fabsf(At(turn, k, time[i]) - at60[i]) > 1e-3f || (i && fabsf(At(turn, k, time[i] - 0.0002f) - at60[i]) > 2e-3f)) { ++bad; printf("FAIL 60 fps changed at key %u\n", unsigned(i)); }
    if (At(slow, ks, 0.3f) != s0 || At(move, km, 0.11f) != m0 || At(alpha, ka, 0.11f) != a0) { ++bad; printf("FAIL a smooth curve changed\n"); }
    if (At(jump, kp, 0.11f) != p0) { ++bad; printf("FAIL the move of a place changed\n"); }
    printf(bad ? "%d failures\n" : "interface curves: PASS\n", bad);
    return bad != 0;
}
