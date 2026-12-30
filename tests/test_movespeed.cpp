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
static float g_under;   // what a load pushed down
static float& F(uint8_t* o, int off) { return *reinterpret_cast<float*>(o + off); }

// Calls a stub with ST0 = a and a marker below it. Checks registers, flags and the depth of the x87 stack.
static float Run(const uint8_t* stub, uint8_t base, float a, int depthChange)
{
    static const float marker = 1234.5f;
    float top = 0, below = 0, below2 = 0;
    uint32_t f0, f1, r[6];
    uint16_t status;
    uint8_t* o = object; uint8_t* no = other;
    uint8_t *vEsi = base == 6 ? o : no, *vEdi = base == 7 ? o : no, *vEax = base == 0 ? o : no, *vEbx = base == 3 ? o : no;
    uint8_t* vEcx = base == 1 ? o : reinterpret_cast<uint8_t*>(0x11111111);
    static const uint8_t* target; static uint32_t after;
    target = stub;
    __asm {
        push ebx
        push esi
        push edi
        fninit
        fld  marker
        fld  a
        mov  ecx, vEcx
        mov  edx, 22222222h
        mov  ebx, vEbx
        mov  eax, vEax
        mov  esi, vEsi
        mov  edi, vEdi
        cmp  eax, 0
        pushfd
        pop  f0
        call dword ptr [target]
        mov  after, ebx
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
    g_under = below;
    const float under = depthChange < 0 ? top : depthChange ? below2 : below;
    if (f0 != f1 || (status & 0x41) || depth != 2 + depthChange || under != marker || r[0] != uint32_t(vEax) || r[1] != uint32_t(vEcx) || r[2] != 0x22222222
        || r[3] != uint32_t(vEsi) || r[4] != uint32_t(vEdi) || after != uint32_t(vEbx)) { ++bad; printf("FAIL state after the stub: depth %d status %04X\n", depth, status); }
    return top;
}

// Calls one of MOVE_HOOKS with st0..st2, a stack slot at [esp+slot] and EDX pointing at a vtable. EBX, ESI, EDI must survive.
static float g_top[3];
static uint32_t g_edx;
static int g_depth;
static void RunHook(void (*hook)(), int slot, float value, int depth, float st0, float st1, float st2)
{
    static uint32_t vtable[32]; static float in[3]; static void (*target)(); static float area[16]; static int nIn;
    static uint32_t saved, r[3];
    uint16_t status;
    vtable[0x70 / 4] = 0xABCD1234;
    memset(area, 0, sizeof area); area[slot / 4] = value;
    in[0] = st0; in[1] = st1; in[2] = st2; target = hook; nIn = depth;
    uint8_t* o = object;
    const uint32_t vt = uint32_t(uintptr_t(vtable));
    __asm {
        push ebx
        push esi
        push edi
        fninit
        cmp  nIn, 3
        jl   two
        fld  in[8]
    two:
        cmp  nIn, 2
        jl   one
        fld  in[4]
    one:
        cmp  nIn, 1
        jl   none
        fld  in[0]
    none:
        mov  edx, vt
        mov  saved, esp
        sub  esp, 64
        mov  ecx, 15
    fill:
        mov  eax, area[ecx * 4]
        mov  [esp + ecx * 4], eax
        dec  ecx
        jns  fill
        mov  esi, o
        mov  ebx, 33333333h
        mov  edi, 44444444h
        call dword ptr [target]
        mov  g_edx, edx
        mov  r[0], ebx
        mov  r[4], esi
        mov  r[8], edi
        add  esp, 64
        cmp  esp, saved
        je   level
        int  3
    level:
        fnstsw status
        pop  edi
        pop  esi
        pop  ebx
    }
    g_depth = (8 - ((status >> 11) & 7)) & 7;
    for (int i = 0; i < 3; ++i) { float x = 0; if (i < g_depth) { __asm { fstp x } } g_top[i] = x; }
    __asm fninit
    if (r[0] != 0x33333333 || r[1] != uint32_t(uintptr_t(o)) || r[2] != 0x44444444 || (status & 0x41)) { ++bad; printf("FAIL registers after a hook\n"); }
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
            if (load && s.how == kMoveBefore) { plain = want = v; Check("value below", unsigned(s.va), g_under, a * k, 1e-6 * k); }
            else if (load) { plain = v; want = v * k; }
            else if (reg == 1) { plain = double(a) * v; want = plain * k; }
            else if (reg == 6) { plain = double(a) / v; want = plain * k; }
            else if (reg == 4) { plain = double(a) - v; want = s.how == kMoveSub ? a - double(v) * k : (double(a) - v) * k; }
            else if (reg == 5) { plain = double(v) - a; want = s.how == kMoveBefore ? v - a * double(k) : (double(v) - a) * k; }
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
    // RESEARCH 56
    for (float m : { 1.0f, 0.5f, 0.25f, 1 / 6.0f }) {
        g_camScale = m; UpdateMoveSpeed();
        // broken bridge: every press adds step / 60 * constant; 3 are needed
        int presses = 0;
        for (float sum = 0; sum < 2.9999f; sum += m * (1 / 60.0f) * g_moveConst[5].now) ++presses;
        Check("bridge presses", 0, presses, 3, 0);
        // Raptor out of its tank: down by 0.2 per frame while a counter in 60 Hz frames goes from 0 to 5
        double y = 0; float t = 0;
        while (t < 4.9999f) { y -= 1 * g_moveConst[7].now; t += m; }
        Check("raptor", 0, y, -1, 1e-3 + 0.21 * m * (m == 1 / 6.0f));
        double old = 0; for (t = 0; t < 4.9999f; t += m) old -= 0.2;
        if (m < 0.6f && old > -1.9) { ++bad; printf("FAIL raptor: the unpatched way should be too long\n"); }
        // Slider: speed grows by 0.002 per 60 Hz frame up to 0.2, the step is in the move already
        auto climb = [](float mm, float add) { double h = 0, v = 0; for (int i = 0, c = int(60 / mm + 0.5f); i < c; ++i) { v += add; if (v > 0.2) v = 0.2; h += v * mm; } return h; };
        Check("slider climb", 0, climb(m, 0.002f * g_moveFactor[kMult]), climb(1, 0.002f), 0.07);
        if (m < 0.6f && climb(m, 0.002f) < climb(1, 0.002f) * 1.3) { ++bad; printf("FAIL slider: the unpatched climb should be too fast\n"); }
        // GRAD: the way of a frame times 14 frames; flying to its place: share of the gap, not more than 0.25 per frame
        Check("look ahead", 0, 0.39 * m * g_moveConst[13].now, 0.39 * 14, 1e-5);
        double gap = 10;
        for (int i = 0, c = int(60 / m + 0.5f); i < c; ++i) { double way = gap * g_moveConst[11].now; if (way * way > g_moveConst[12].now) way = 0.25 * m; gap -= way; }
        double gap1 = 10;
        for (int i = 0; i < 60; ++i) { double way = gap1 * 0.08; if (way * way > 0.0625) way = 0.25; gap1 -= way; }
        Check("fly to place", 0, gap, gap1, 0.05);
        // sinking slider
        float limit = 0.03f, dist = 5, slot = 7, top = 9;
        const void* hook = reinterpret_cast<const void*>(&SliderSinkHook);
        __asm {
            fninit
            fld  dist
            fld  limit
            push 0
            call hook
            pop  eax
            mov  slot, eax
            fstp st(0)
            fstp top
            fninit
        }
        Check("sink, way", 0, top, 0.03 * m, 1e-7); Check("sink, x", 0, slot, 0, 0);
    }
    // RESEARCH 58: along a curve
    for (float m : { 1.0f, 0.5f, 0.25f, 1 / 6.0f }) {
        g_camScale = m; UpdateMoveSpeed();
        const int frames = int(60 / m + 0.5f);
        double slider = 0, old = 0, rail = 0, push = 0.2, railWant = 0, pushWant = 0.2;
        for (int i = 0; i < frames; ++i) { slider += g_moveConst[31].now; old += 0.25; rail += push * g_moveFactor[kKeep70] + 0.05 * g_moveFactor[kMult]; push *= pow(0.7, m); }
        for (int i = 0; i < 60; ++i) { railWant += pushWant + 0.05; pushWant *= 0.7; }
        Check("slider, 15 units in a second", 0, slider, 15, 1e-3);
        if (m < 0.6f && old < 29) { ++bad; printf("FAIL slider: the unpatched way should be too long\n"); }
        Check("rail with a push", 0, rail, railWant, 2e-3);
        // boss Sam: max(0.4, 0.08 * way * 0.49 * step), then * mult per frame
        for (double d : { 5.0, 20.0 }) Check("sam's distance", 0, fmax(0.4, 0.08 * d * g_moveConst[33].now * m) * g_moveFactor[kMult] * frames, fmax(0.4, 0.08 * d * 0.49) * 60, 1e-3);
    }
    // RESEARCH 59: GRAD. Height: a share of the gap with the step, at most so much per frame
    for (float m : { 1.0f, 0.5f, 0.25f, 1 / 6.0f }) {
        g_camScale = m; UpdateMoveSpeed();
        struct { int up, down; double limit; } limits[] = { { 26, 34, 0.15 }, { 18, 35, 0.1 }, { 36, 37, 0.12 } };
        for (const auto& l : limits) for (double dir : { 1.0, -1.0 }) {
            auto rise = [&](float mm, double up, double down) {
                double y = 0; for (int i = 0, c = int(60 / mm + 0.5f); i < c; ++i) { double w = (dir * 20 - y) * 0.07 * mm; y += w > up ? up : w < down ? down : w; } return y; };
            const double want = dir * l.limit * 60;
            Check("grad height", 0, rise(m, g_moveConst[l.up].now, g_moveConst[l.down].now), want, 1e-3);
            if (m < 0.6f && fabs(rise(m, l.limit, -l.limit)) < fabs(want) * 1.5) { ++bad; printf("FAIL grad height: the unpatched way should be too long\n"); }
        }
    }
    // ... along a curve: starts for 50 frames, the largest change in a frame goes on until 0.82. One slow frame must not matter
    auto curve = [](float m, float slow, bool patched) {
        double t = 0, prev = 0, top = 0, time = 0; int i = 0;
        auto step = [&] { const float s = i++ == int(45 / m) ? slow : m; g_camScale = s; UpdateMoveSpeed(); time += s / 60; return s; };
        while (t < 50) { t += step(); const double s = fmin(1, t * 0.02 * t * 0.02), d = (0.18 * s - prev) * (patched ? g_moveFactor[kInv] : 1); prev = 0.18 * s; top = fmax(top, d); }
        for (double p = 0.18; p < 0.82; ) { step(); p += top * (patched ? g_moveFactor[kMult] : 1); }
        return time;
    };
    const double curveTime = curve(1, 1, false);
    for (float m : { 1.0f, 0.5f, 0.25f, 1 / 6.0f }) for (float slow : { m, 0.75f, 1.0f }) Check("grad curve, seconds", 0, curve(m, slow, true), curveTime, 0.05);
    if (curve(0.25f, 0.75f, false) > curveTime * 0.7) { ++bad; printf("FAIL grad curve: one slow frame should make the unpatched move too short\n"); }
    // RESEARCH 57
    for (float m : { 1.0f, 0.5f, 0.25f, 1 / 6.0f }) {
        g_camScale = m; UpdateMoveSpeed();
        const float share = 1 - powf(0.7f, m), jump = 1 - powf(0.6f, m);
        for (int slot : { 0x1C, 0x0C }) {
            RunHook(slot == 0x1C ? &JumpShareHook1C : &JumpShareHook0C, slot, 0.4f, 1, 5, 0, 0);
            Check("jump share", 0, g_top[0], jump, 1e-6); Check("jump, below", 0, g_top[1], 5, 0); Check("jump, depth", 0, g_depth, 2, 0);
            if (g_edx != 0xABCD1234) { ++bad; printf("FAIL jump: EDX\n"); }
        }
        Check("share 1", 0, PathShare(1), 1, 0); Check("share 0", 0, PathShare(0), 0, 0); Check("share above 1", 0, PathShare(1.2f), m == 1 ? 1.2f : 1, 0);
        RunHook(&BeamHook, 0x14, 0.25f, 1, 3, 0, 0);
        Check("beam, way", 0, g_top[0], 0.25 * m, 1e-7); Check("beam, x", 0, g_top[1], 0.75 * m, 1e-6); Check("beam, depth", 0, g_depth, 2, 0);
        RunHook(&PullHook, 0, 0, 2, 3, 5, 0);
        Check("pull, turn", 0, g_top[0], 0.3, 1e-7); Check("pull, z", 0, g_top[1], 3 * share, 1e-5); Check("pull, x", 0, g_top[2], 5 * share, 1e-5); Check("pull, depth", 0, g_depth, 3, 0);
        // Sam's slides: 0.4 per frame, 0.84 kept
        auto slide = [](bool patched) {
            double x = 0, v = 0.4;
            for (int i = 0, c = int(90 / g_camScale + 0.5f); i < c; ++i) {
                F(object, 0x920) = float(v); F(object, 0x541C) = 0.84f;
                if (patched) { RunHook(&SamSlideHook, 0, 0, 0, 0, 0, 0); x += g_top[0]; } else x += v;
                v *= pow(0.84, g_camScale);
            }
            return x;
        };
        Check("sam", 0, slide(true), 2.5, 2e-3); Check("sam, depth", 0, g_depth, 1, 0);
        if (m < 0.6f && slide(false) < 4.5) { ++bad; printf("FAIL sam: the unpatched slide should be too long\n"); }
        F(object, 0x541C) = 1.0f; F(object, 0x920) = 0.4f; RunHook(&SamSlideHook, 0, 0, 0, 0, 0, 0); Check("sam, nothing lost", 0, g_top[0], 0.4 * m, 1e-6);
        // attack in the air: +BE4 is scaled only right after the way without a target
        F(object, 0xBE4) = 0.06f;
        RunHook(&AirRiseHook, 0, 0, 1, 2, 0, 0); Check("air, target", 0, g_top[0], 2.06, 1e-6); Check("air, depth", 0, g_depth, 1, 0);
        RunHook(&AirNoTargetHook, 0, 0, 0, 0, 0, 0); Check("air, range", 0, g_top[0], 90000, 0);
        RunHook(&AirRiseHook, 0, 0, 1, 2, 0, 0); Check("air, no target", 0, g_top[0], 2 + 0.06 * m, 1e-6);
        RunHook(&AirRiseHook, 0, 0, 1, 2, 0, 0); Check("air, target again", 0, g_top[0], 2.06, 1e-6);
        // Raptor pushed back: 0.025 * remaining time per frame, the time runs in 60 Hz frames
        auto push = [](float mm, double k) { double x = 0; for (double c = 20; c > 0; c -= mm) x -= k * c / 60; return x; };
        const double want = push(1, -0.025);
        Check("raptor push", 0, push(m, g_moveConst[19].now), want, fabs(want) * 0.06);
        if (m < 0.6f && push(m, -0.025) < want * 1.8) { ++bad; printf("FAIL raptor push: the unpatched way should be too long\n"); }
        // Monsoon flying: speed += k; speed *= 0.97 ^ step
        auto fly = [](float mm, double k) { double v = 0, x = 0; for (int i = 0, c = int(60 / mm + 0.5f); i < c; ++i) { v += k; v *= pow(0.97, mm); x += v * mm; } return x; };
        Check("monsoon", 0, fly(m, g_moveConst[21].now), fly(1, 0.08), fly(1, 0.08) * 0.02);
        // Monsoon hovering: the height swings by the same amount
        auto bob = [](float mm, double way, double turn) { double y = 0, top = 0, a = 0; for (int i = 0, c = int(360 / mm + 0.5f); i < c; ++i) { y += cos(a) * way; a += turn; if (y > top) top = y; } return top; };
        Check("hover", 0, bob(m, g_moveConst[22].now, g_moveConst[23].now), bob(1, 0.008, 0.0174532924), 0.01);
    }
    g_camScale = 1.0f; UpdateMoveSpeed();
    if (g_pullShare != g_pullTurn) { ++bad; printf("FAIL pull at 60 fps\n"); }
    for (float f : g_moveFactor) if (f != 1.0f) { ++bad; printf("FAIL factor at 60 fps\n"); }
    for (const auto& c : g_moveConst) if (c.now != c.value) { ++bad; printf("FAIL constant at 60 fps\n"); }
    printf(bad ? "%d FAILED\n" : "move speeds: PASS (%d sites)\n", bad ? bad : int(n));
    return bad != 0;
}
