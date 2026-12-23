// Runs the generated stubs of src/movespeed.inl and whole moves with them. Exit code 0 = pass.
// Build and run (x86): cl /nologo /O2 /EHsc /Fobuild\ /Febuild\test_movespeed.exe tests\test_movespeed.cpp && build\test_movespeed.exe
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <initializer_list>
extern "C" { float g_camScale = 1.0f; }
static uintptr_t g_delta = 0;
static bool Matches(const char*, uintptr_t, const uint8_t*, size_t) { return true; }
static void Log(const char*, ...) {}
static void WriteCall(uintptr_t, const void*, size_t) {}
static void WriteBytes(uintptr_t, const void*, size_t) {}
#include "../src/movespeed.inl"

static int bad = 0;
static void Check(const char* what, unsigned va, double got, double want, double tol)
{
    if (!(fabs(got - want) <= tol)) { ++bad; printf("FAIL %s %08X: %.6f, expected %.6f\n", what, va, got, want); }
}
static uint8_t object[0x6000], other[0x6000];
static uint8_t* stubs;
static float& F(uint8_t* o, int off) { return *reinterpret_cast<float*>(o + off); }

// Calls a stub with ST0 = a and a marker below it. Checks registers, flags and the depth of the x87 stack.
static float Run(const uint8_t* stub, uint8_t base, float a, int depthChange)
{
    static const float marker = 1234.5f;
    float top = 0, below = 0, below2 = 0;
    uint32_t f0, f1, r[6];
    uint16_t status;
    uint8_t* o = object; uint8_t* no = other;
    uint8_t *vEsi = base == 6 ? o : no, *vEdi = base == 7 ? o : no, *vEax = base == 0 ? o : no;
    __asm {
        push ebx
        push esi
        push edi
        fninit
        fld  marker
        fld  a
        mov  ecx, 11111111h
        mov  edx, 22222222h
        mov  ebx, stub
        mov  eax, vEax
        mov  esi, vEsi
        mov  edi, vEdi
        cmp  eax, 0
        pushfd
        pop  f0
        call ebx
        pushfd
        pop  f1
        mov  r[0], eax
        mov  r[4], ecx
        mov  r[8], edx
        mov  r[12], esi
        mov  r[16], edi
        fnstsw status
        pop  edi
        pop  esi
        pop  ebx
        fstp top
        fstp below
    }
    if (depthChange > 0) __asm fstp below2
    __asm fninit
    const int depth = (8 - ((status >> 11) & 7)) & 7;
    const float under = depthChange < 0 ? top : depthChange ? below2 : below;
    if (f0 != f1 || (status & 0x41) || depth != 2 + depthChange || under != marker || r[0] != uint32_t(vEax) || r[1] != 0x11111111 || r[2] != 0x22222222
        || r[3] != uint32_t(vEsi) || r[4] != uint32_t(vEdi)) { ++bad; printf("FAIL state after the stub: depth %d status %04X\n", depth, status); }
    return top;
}

static float* __stdcall Copy(float* out, const float* in, const float*) { memcpy(out, in, 16); return out; }

int main()
{
    const size_t n = _countof(MOVE_SITES);
    stubs = static_cast<uint8_t*>(VirtualAlloc(nullptr, n * kMoveStub, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    for (size_t i = 0; i < n; ++i)
        if (BuildMoveStub(stubs + i * kMoveStub, MOVE_SITES[i]) > kMoveStub) { printf("FAIL stub too long\n"); return 1; }

    for (float m : { 2.0f, 1.0f, 0.5f, 0.25f, 1 / 6.0f }) {
        g_camScale = m;
        UpdateMoveSpeed();
        for (size_t i = 0; i < n; ++i) {
            const MoveSite& s = MOVE_SITES[i];
            const int reg = (s.modrm >> 3) & 7;
            const uint8_t base = s.modrm & 7;
            const float k = g_moveFactor[s.factor], a = 0.37f, v = 0.81f;
            memset(object, 0, sizeof object);
            F(object, s.offset) = v;
            const bool store = s.op == 0xD9 && (reg == 2 || reg == 3), load = s.op == 0xD9 && reg == 0;
            const float top = Run(stubs + i * kMoveStub, base, a, load ? 1 : store && reg == 3 ? -1 : 0);
            if (store) {
                Check("store", unsigned(s.va), F(object, s.offset), a * k, 1e-5 * k);
                if (reg == 2) Check("value kept", unsigned(s.va), top, a, 0);
                if (m == 1.0f) Check("60 fps", unsigned(s.va), F(object, s.offset), a, 0);
                continue;
            }
            Check("field untouched", unsigned(s.va), F(object, s.offset), v, 0);
            double want, plain;
            if (load) { plain = v; want = v * k; }
            else if (reg == 1) { plain = double(a) * v; want = plain * k; }
            else if (reg == 6) { plain = double(a) / v; want = plain * k; }
            else { plain = double(a) + v; want = s.how == kMoveAdd ? a + double(v) * k : a * double(k) + v; }
            Check("value", unsigned(s.va), top, want, 2e-6 * (1 + fabs(want)));
            if (m == 1.0f) Check("60 fps", unsigned(s.va), top, float(plain), 1e-7);
        }
    }

    // Whole moves, 1.5 s, against 60 fps
    auto way = [](float m, MoveFactor f, float kept, bool patched) {      // place += speed; speed *= kept ^ step
        g_camScale = m; UpdateMoveSpeed();
        double x = 0, v = 1;
        for (int i = 0, c = int(90 / m + 0.5f); i < c; ++i) { x += v * (patched ? g_moveFactor[f] : 1); v *= pow(kept, m); }
        return x;
    };
    struct { const char* name; MoveFactor f; float kept; } moves[] = { { "pushed back", kKeep70, 0.7f }, { "end of a dash", kKeep88, 0.88f },
        { "up and down", kKeep92, 0.92f }, { "slide", kKeep96, 0.96f }, { "flying back", kMult, 1.0f } };
    for (const auto& w : moves) for (float m : { 0.5f, 0.25f, 1 / 6.0f }) {
        const double want = way(1, w.f, w.kept, true);
        Check(w.name, 0, way(m, w.f, w.kept, true), want, want * 1e-3);
        if (way(m, w.f, w.kept, false) < want * 1.8) { ++bad; printf("FAIL %s: the unpatched move should be too long\n", w.name); }
    }
    for (float m : { 1.0f, 0.5f, 0.25f, 1 / 6.0f }) {
        g_camScale = m; UpdateMoveSpeed();
        const double speed = 0.3, frame = speed * m;                       // way of one frame at 0.3 per 60 Hz frame
        Check("way kept as a speed", 0, frame * g_moveFactor[kInv] * m * 60 / m, speed * 60, 1e-4);
        Check("root motion * step", 0, frame * m * g_moveFactor[kInv] / m, speed, 1e-6);
        Check("aim, way * step", 0, frame * m * g_moveFactor[kInv2], speed, 1e-6);
        Check("aim, ticks", 0, frame * (20 / (m / m * g_moveFactor[kMult])), speed * 20, 1e-5);
        Check("moved in a frame", 0, g_moveConst[2].now / m, 0.01, 1e-7);
        Check("0.7 per frame", 0, g_moveConst[0].now / m, 0.7, 1e-6);
        double gap = 1;
        for (int i = 0, c = int(6 / m + 0.5f); i < c; ++i) gap *= 1 - g_moveConst[3].now;
        Check("lean", 0, gap, pow(0.9, 6), 1e-3);
        static float out[4];
        g_rotate = &Copy;
        const float in[4] = { float(frame), -float(frame), 0, 1 };
        RotateToSpeed(out, in, nullptr);
        Check("rotate x", 0, out[0], speed, 1e-6); Check("rotate y", 0, out[1], -speed, 1e-6); Check("rotate w", 0, out[3], 1, 0);
    }
    g_camScale = 1.0f; UpdateMoveSpeed();
    for (float f : g_moveFactor) if (f != 1.0f) { ++bad; printf("FAIL factor at 60 fps\n"); }
    for (const auto& c : g_moveConst) if (c.now != c.value) { ++bad; printf("FAIL constant at 60 fps\n"); }
    printf(bad ? "%d FAILED\n" : "move speeds: PASS (%d sites)\n", bad ? bad : int(n));
    return bad != 0;
}
