// HUD aspect ([Display] HudAspect). See docs/RESEARCH.md section 26.
// The game lays its UI out in a 1280x720 space and stretches each axis to the render size, so on screens that
// are not 16:9 the HUD and the menus are distorted. Three UI matrices reach the shaders; the UI gets copies
// scaled in clip space, so that it fills the centred 16:9 area instead. Two things need the opposite:
//  - full-screen quads (menu dimming, screen blur) keep the game's matrices;
//  - markers on enemies and objectives get their screen position from the game camera, so that position is
//    moved outwards first and lands on the target again after the scaling.

static const uintptr_t VA_UI_W = 0x01F206DC, VA_UI_H = 0x01F206E0;                        // render size (int)
static const uintptr_t VA_UI_MTX_3D = 0x00CACBD0, VA_UI_MTX_FLAG = 0x00CACC70, VA_UI_MTX_ORTHO = 0x00CACC90;
static const uintptr_t VA_UI_MTX_3D_CALLS[]    = { 0x00A20E85, 0x00A20F55, 0x00A20FB5, 0x00A3AD52 };
static const uintptr_t VA_UI_MTX_FLAG_CALLS[]  = { 0x00A20F5F };
static const uintptr_t VA_UI_MTX_ORTHO_CALLS[] = { 0x00A20E8F, 0x00A20F69, 0x00A20FBF, 0x00A3AD5C };
// The game's UI matrices, and where the two renderers push them: 0 = 3D UI, 1 = flagged, 2 = 2D (pixels).
static const uintptr_t VA_UI_MTX[3]       = { 0x01DC2B80, 0x01DC2C40, 0x01DC2C80 };
static const uintptr_t VA_UI_TEXT_PUSH[3] = { 0x00CCCD71, 0x00CCCD56, 0x00CCCD78 };
static const uintptr_t VA_UI_QUAD_PUSH[3] = { 0x00CCBB56, 0x00CCBB3B, 0x00CCBB5D };       // PUSH imm32; JMP rel8
static const uint8_t   kUiQuadJmp[3]      = { 0x13, 0x29, 0x0C };
static const uintptr_t VA_UI_QUAD_RESUME  = 0x00CCBB70, VA_UI_QUAD_RESUME_FLAG = 0x00CCBB6B;
static const uintptr_t VA_UI_SCISSOR = 0x00F98BF0;                                        // cdecl (x, y, w, h)
static const uintptr_t VA_UI_SCISSOR_CALLS[] = { 0x00A20DF2, 0x00CCBF54, 0x00CCD1FF };
static const uintptr_t VA_WORLD_TO_SCREEN = 0x00D9FA80;                                   // thiscall (float* out, const vec* pos)
static const uintptr_t VA_WTS_UI_CALLS[] = {
    0x009876E8, 0x00987846, 0x0098458A, 0x00993731,   // panels that follow Raiden (weapons, QTE call, codec call), weapon select
    0x00CB76EA, 0x00CB7FFB, 0x00CB819B, 0x00CB8CFA, 0x00CB93DA, 0x00CBB93E, 0x00CC0FC0, 0x00CC64F8, 0x00CDA7E9, 0x00CEBCFB,
    0x00CEBDAD, 0x00CEE44B, 0x00CEE4F6, 0x00CEEBD3, 0x00CEEC85, 0x00CEF0B5, 0x00CEF244, 0x00CEF49C, 0x00CEFAEC, 0x00CEFC07,
    0x00CF2314, 0x00CF23F7, 0x00CF3265, 0x00CFF9C7, 0x00CFF9E3, 0x00CFFD8F, 0x00D001E8, 0x00D005B4, 0x00D009C4, 0x00D00B8F,
    0x00D00D9B, 0x00D015CC, 0x00D018F6, 0x00D073A7, 0x00D17591, 0x00D17968, 0x00D17D81, 0x00D24F2A, 0x00D2A2E0, 0x00D2AEB0,
    0x00D2C23E, 0x00D3280A, 0x00D32B8D, 0x00D33352, 0x00D33670, 0x00D35BFE, 0x00D3C120, 0x00D3C3F9, 0x00D3CE3B, 0x00D3E22D,
    0x00D3FA32, 0x00D3FE8A, 0x00D4266B, 0x00D42682, 0x00D42D7D, 0x00D440BD, 0x00D4414B, 0x00D44167, 0x00D4431F, 0x00D4433B,
};

alignas(16) static float g_uiScaled[3][16];
extern "C" {
    uintptr_t g_uiMtx3d = 0, g_uiMtxFlag = 0, g_uiMtxOrtho = 0, g_uiQuadResume = 0, g_uiQuadResumeFlag = 0;
    uintptr_t g_uiGame[3] = {}, g_uiOurs[3] = {};
}

struct UiScale { float w, h, kx, ky; };
static UiScale GetUiScale()
{
    UiScale s = { float(*At<int>(VA_UI_W)), float(*At<int>(VA_UI_H)), 1.0f, 1.0f };
    if (s.w < 1.0f || s.h < 1.0f) return s;
    const float r = (s.w / s.h) / (16.0f / 9.0f);
    if (r > 1.005f) s.kx = 1.0f / r;        // wider than 16:9
    else if (r < 0.995f) s.ky = r;          // taller
    return s;
}

// Row vectors: clip x is column 0, clip y column 1.
extern "C" void __cdecl UiCopyScaled(int which)
{
    const float* m = reinterpret_cast<const float*>(g_uiGame[which]);
    const UiScale s = GetUiScale();
    for (int i = 0; i < 16; i += 4) {
        g_uiScaled[which][i]     = m[i] * s.kx;
        g_uiScaled[which][i + 1] = m[i + 1] * s.ky;
        g_uiScaled[which][i + 2] = m[i + 2];
        g_uiScaled[which][i + 3] = m[i + 3];
    }
}

// The matrix builders are thiscall (ECX = UI manager) without arguments; their callers reload ECX.
extern "C" __declspec(naked) void UiMtx3dHook()
{
    __asm {
        call  dword ptr [g_uiMtx3d]
        push  0
        call  UiCopyScaled
        add   esp, 4
        ret
    }
}
extern "C" __declspec(naked) void UiMtxFlagHook()
{
    __asm {
        call  dword ptr [g_uiMtxFlag]
        push  1
        call  UiCopyScaled
        add   esp, 4
        ret
    }
}
extern "C" __declspec(naked) void UiMtxOrthoHook()
{
    __asm {
        call  dword ptr [g_uiMtxOrtho]
        push  2
        call  UiCopyScaled
        add   esp, 4
        ret
    }
}

// The matrix for one quad. Shader kinds 1, 3 and 4 (+0x0C) draw a copy of the screen (blur, distortion), and a
// 2D quad whose origin (world matrix at +0x20) is the top-left corner is the dimming behind menus: both cover
// the screen and keep the game's matrix. The corner is not exact: the game shifts y by 1 to 2 pixels.
// [Display] LogUiQuads=1 (diagnostic): log each distinct squeezed quad once, to find full-screen layers the test
// below misses (2026-12-09: the red low-health tint stays in the 16:9 band on 16:10).
static int g_logUiQuads = 0;
static void LogUiQuad(const uint8_t* quad, int which, int kind)
{
    static uint32_t seen[512];
    static int nSeen = 0;
    const float* f = reinterpret_cast<const float*>(quad);
    const uint32_t* u = reinterpret_cast<const uint32_t*>(quad);
    uint32_t key = 2166136261u;
    auto mix = [&](uint32_t v) { key = (key ^ v) * 16777619u; };
    mix(uint32_t(which)); mix(uint32_t(kind)); mix(u[0x78 / 4]);
    mix(uint32_t(int(f[0x50 / 4]))); mix(uint32_t(int(f[0x54 / 4])));
    mix(uint32_t(int(f[0x20 / 4] * 100.0f))); mix(uint32_t(int(f[0x34 / 4] * 100.0f)));
    for (int i = 0; i < nSeen; ++i) if (seen[i] == key) return;
    if (nSeen >= _countof(seen)) return;
    seen[nSeen++] = key;
    Log("uiquad %d: mode=%d kind=%d type=%u vtbl=0x%08X pos=(%.1f, %.1f) m00=%.3f m11=%.3f tex=0x%08X "
        "+60: %08X %08X %08X %08X %08X %08X %08X %08X", nSeen, which, kind, u[0x78 / 4],
        unsigned(u[0] - g_delta), f[0x50 / 4], f[0x54 / 4], f[0x20 / 4], f[0x34 / 4], u[0x124 / 4],
        u[0x60 / 4], u[0x64 / 4], u[0x68 / 4], u[0x6C / 4], u[0x70 / 4], u[0x74 / 4], u[0x7C / 4], u[0x80 / 4]);
}

// The start-up logos (2026-12-12) are 2D quads too. The full-screen ones are drawn in two parts, 1024 and 256 wide on a
// 1280 wide layout, and the left part starts in the corner: the test took it for a dimming layer and left it stretched
// next to a right part that was not. The boot object (0x01BE9180) holds the logo object at +0x8C, and clears it when
// the logos end, so the corner test is skipped while it is set.
static const uintptr_t VA_BOOT_OBJ = 0x01BE9180, VA_BOOT_OBJ_MOV = 0x00A52E2B, VA_LOGO_SET = 0x00A52C5E, VA_LOGO_CLEAR = 0x00A52D57;
static const uint8_t kLogoSet[]   = { 0x89, 0x85, 0x8C, 0x00, 0x00, 0x00 };                             // MOV [EBP+8C], EAX
static const uint8_t kLogoClear[] = { 0xC7, 0x85, 0x8C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };     // MOV [EBP+8C], 0
static const uint32_t* g_logoObj = nullptr;

static void InstallLogoAspect()
{
    const uint8_t* mov = At<uint8_t>(VA_BOOT_OBJ_MOV);      // MOV ECX, boot object
    if (mov[0] != 0xB9 || *reinterpret_cast<const uint32_t*>(mov + 1) != uint32_t(VA_BOOT_OBJ + g_delta) ||
        memcmp(At<uint8_t>(VA_LOGO_SET), kLogoSet, sizeof kLogoSet) || memcmp(At<uint8_t>(VA_LOGO_CLEAR), kLogoClear, sizeof kLogoClear)) {
        Log("Logos: boot code not matched, the start-up logos stay stretched.");
        return;
    }
    g_logoObj = At<uint32_t>(VA_BOOT_OBJ + 0x8C);
    Log("Logos: the start-up logos keep 16:9.");
}

// The red low-health layer (cDamageDispBase, and its prologue twin) is a UI layout of its own: red strips down both sides.
// Its draw method only queues the quads, so they are marked there: +0x120 (the matrix mode loaded last) starts at -1 in
// every new quad, and the renderer overwrites it when it loads the matrix. See docs/RESEARCH.md section 26e.
static const uintptr_t VA_LAYOUT_DRAW = 0x00CCA890;                                       // thiscall (int), RET 4
static const uintptr_t VA_TINT_DRAW_SLOT[] = { 0x016B8EA0, 0x016B8EE4 };                  // vtable + 0x0C of the two classes
static const uintptr_t VA_UI_ENQUEUE = 0x00A30800, VA_UI_ENQUEUE_RESUME = 0x00A30805;     // thiscall (object, layer, order)
static const uint8_t   kUiEnqueueOrig[] = { 0x53, 0x8B, 0x5C, 0x24, 0x08 };               // PUSH EBX; MOV EBX,[ESP+8]
static const uintptr_t VA_UI_QUAD_RENDER = 0x00CCBA80;                                    // vtable slot 1 of every quad class
static const uint32_t  kFullScreenQuad = 0xFFFFFF16;
extern "C" {
    volatile LONG g_tintDraws = 0;          // draw methods of the layer running now; the UI is drawn by several worker threads
    uintptr_t g_uiEnqueueResume = 0;
}

static DWORD g_tintTls = TLS_OUT_OF_INDEXES;   // non-null in a thread that is inside the layer's draw method

extern "C" void __cdecl MarkTintQuad(uint8_t* quad)
{
    if (!quad || !TlsGetValue(g_tintTls)) return;
    if ((*reinterpret_cast<const uintptr_t* const*>(quad))[1] != VA_UI_QUAD_RENDER + g_delta) return;   // text has other fields there
    *reinterpret_cast<uint32_t*>(quad + 0x120) = kFullScreenQuad;
    static bool logged = false;
    if (!logged) { logged = true; Log("HUD aspect: the red low-health layer covers the whole screen."); }
}

#include "uidiag.inl"
extern "C" __declspec(naked) void UiEnqueueHook()
{
    __asm {
        cmp   dword ptr [g_logUiOrder], 0
        je    tint
        pushad
        push  dword ptr [esp + 0x2C]        // order, layer, object: each PUSH moves the next one to the same place
        push  dword ptr [esp + 0x2C]
        push  dword ptr [esp + 0x2C]
        call  UiDiagAdd
        add   esp, 12
        popad
    tint:
        cmp   dword ptr [g_tintDraws], 0
        je    plain
        pushad
        push  dword ptr [esp + 0x24]        // object: above PUSHAD (0x20) and the return address
        call  MarkTintQuad
        add   esp, 4
        popad
    plain:
        push  ebx
        mov   ebx, dword ptr [esp + 8]
        jmp   dword ptr [g_uiEnqueueResume]
    }
}

static int __fastcall TintDraw(void* self, void*, int arg)
{
    typedef int(__thiscall* Fn)(void*, int);
    TlsSetValue(g_tintTls, self);
    InterlockedIncrement(&g_tintDraws);
    const int r = reinterpret_cast<Fn>(VA_LAYOUT_DRAW + g_delta)(self, arg);
    InterlockedDecrement(&g_tintDraws);
    TlsSetValue(g_tintTls, nullptr);
    return r;
}

static void InstallTintAspect()
{
    bool ok = Matches("UiEnqueue", VA_UI_ENQUEUE, kUiEnqueueOrig, sizeof kUiEnqueueOrig);
    for (uintptr_t va : VA_TINT_DRAW_SLOT) ok = ok && *At<uintptr_t>(va) == VA_LAYOUT_DRAW + g_delta;
    if (!ok) { Log("HUD aspect: red low-health layer not matched, it stays in the 16:9 area."); return; }
    g_tintTls = TlsAlloc();
    if (g_tintTls == TLS_OUT_OF_INDEXES) return;
    g_uiEnqueueResume = VA_UI_ENQUEUE_RESUME + g_delta;
    WriteJmp(VA_UI_ENQUEUE, &UiEnqueueHook, sizeof kUiEnqueueOrig);
    const uintptr_t draw = reinterpret_cast<uintptr_t>(&TintDraw);
    for (uintptr_t va : VA_TINT_DRAW_SLOT) WriteBytes(va, &draw, sizeof draw);
}

extern "C" uintptr_t __cdecl UiQuadMatrix(const uint8_t* quad, int which)
{
    const int kind = *reinterpret_cast<const int*>(quad + 0x0C);
    bool full = kind == 1 || kind == 3 || kind == 4 || *reinterpret_cast<const uint32_t*>(quad + 0x120) == kFullScreenQuad;
    if (!full && which == 2 && !(g_logoObj && *g_logoObj)) {
        const float x = *reinterpret_cast<const float*>(quad + 0x50), y = *reinterpret_cast<const float*>(quad + 0x54);
        full = fabsf(x) < 3.0f && fabsf(y) < 3.0f;
        // The vertical half of the grid on chapter select is the horizontal one turned by 90 degrees, so it starts in the
        // top-right corner (world matrix: m00 = m11 = 0).
        const float m00 = *reinterpret_cast<const float*>(quad + 0x20), m11 = *reinterpret_cast<const float*>(quad + 0x34);
        if (fabsf(m00) < 0.01f && fabsf(m11) < 0.01f && fabsf(y) < 3.0f && fabsf(x - float(*At<int>(VA_UI_W))) < 3.0f) full = true;
    }
    if (!full && g_logUiQuads) LogUiQuad(quad, which, kind);
    return full ? g_uiGame[which] : g_uiOurs[which];
}

// Replace "PUSH matrix; JMP" in the quad renderer: ESI = quad. ECX is kept (the shader object).
extern "C" __declspec(naked) void UiQuad3dHook()
{
    __asm {
        push  ecx
        push  0
        push  esi
        call  UiQuadMatrix
        add   esp, 8
        pop   ecx
        push  eax
        jmp   dword ptr [g_uiQuadResume]
    }
}
extern "C" __declspec(naked) void UiQuadFlagHook()
{
    __asm {
        push  1
        push  esi
        call  UiQuadMatrix
        add   esp, 8
        push  eax
        jmp   dword ptr [g_uiQuadResumeFlag]    // loads ECX itself
    }
}
extern "C" __declspec(naked) void UiQuad2dHook()
{
    __asm {
        push  ecx
        push  2
        push  esi
        call  UiQuadMatrix
        add   esp, 8
        pop   ecx
        push  eax
        jmp   dword ptr [g_uiQuadResume]
    }
}

static int __fastcall UiWorldToScreen(void* cam, void*, float* out, const void* pos)
{
    typedef int(__thiscall* Fn)(void*, float*, const void*);
    const int ok = reinterpret_cast<Fn>(VA_WORLD_TO_SCREEN + g_delta)(cam, out, pos);
    if (ok) {
        const UiScale s = GetUiScale();
        out[0] = s.w * 0.5f + (out[0] - s.w * 0.5f) / s.kx;
        out[1] = s.h * 0.5f + (out[1] - s.h * 0.5f) / s.ky;
    }
    return ok;
}

static int __cdecl UiScissor(int x, int y, int w, int h)
{
    typedef int(__cdecl* Fn)(int, int, int, int);
    const UiScale s = GetUiScale();
    x = int(s.w * 0.5f + (float(x) - s.w * 0.5f) * s.kx);
    y = int(s.h * 0.5f + (float(y) - s.h * 0.5f) * s.ky);
    return reinterpret_cast<Fn>(VA_UI_SCISSOR + g_delta)(x, y, int(float(w) * s.kx + 0.5f), int(float(h) * s.ky + 0.5f));
}

static bool UiCallsTo(const uintptr_t* sites, size_t n, uintptr_t target)
{
    for (size_t i = 0; i < n; ++i) {
        const uint8_t* p = At<uint8_t>(sites[i]);
        if (p[0] != 0xE8 || sites[i] + 5 + *reinterpret_cast<const int32_t*>(p + 1) != target) {
            Log("Signature mismatch at UI call 0x%08X. HUD aspect not applied.", (unsigned)(sites[i] + g_delta));
            return false;
        }
    }
    return true;
}

#include "radarmap.inl"

static void InstallHudAspect(const char* ini)
{
    if (!GetPrivateProfileIntA("Display", "HudAspect", cfg::kHudAspect, ini)) { Log("HUD aspect: off (HudAspect=0)."); return; }
    g_logUiQuads = GetPrivateProfileIntA("Display", "LogUiQuads", 0, ini);
    g_logUiOrder = GetPrivateProfileIntA("Display", "LogUiOrder", 0, ini);
    g_uiDevice = At<void**>(0x01F206D4);
    g_uiDrawDelayIni = g_uiDrawDelay = GetPrivateProfileIntA("Display", "UiDrawDelay", 0, ini);
    bool ok = true;
    for (int i = 0; i < 3; ++i) {
        const uint32_t m = uint32_t(VA_UI_MTX[i] + g_delta);
        const uint8_t *text = At<uint8_t>(VA_UI_TEXT_PUSH[i]), *quad = At<uint8_t>(VA_UI_QUAD_PUSH[i]);
        ok = ok && text[0] == 0x68 && *reinterpret_cast<const uint32_t*>(text + 1) == m && quad[0] == 0x68 &&
             *reinterpret_cast<const uint32_t*>(quad + 1) == m && quad[5] == 0xEB && quad[6] == kUiQuadJmp[i];
        g_uiGame[i] = m;
        g_uiOurs[i] = reinterpret_cast<uintptr_t>(g_uiScaled[i]);
    }
    if (!ok) Log("Signature mismatch at the UI matrix pushes. HUD aspect not applied.");
    ok = ok && UiCallsTo(VA_UI_MTX_3D_CALLS, _countof(VA_UI_MTX_3D_CALLS), VA_UI_MTX_3D) &&
         UiCallsTo(VA_UI_MTX_FLAG_CALLS, _countof(VA_UI_MTX_FLAG_CALLS), VA_UI_MTX_FLAG) &&
         UiCallsTo(VA_UI_MTX_ORTHO_CALLS, _countof(VA_UI_MTX_ORTHO_CALLS), VA_UI_MTX_ORTHO) &&
         UiCallsTo(VA_UI_SCISSOR_CALLS, _countof(VA_UI_SCISSOR_CALLS), VA_UI_SCISSOR) &&
         UiCallsTo(VA_WTS_UI_CALLS, _countof(VA_WTS_UI_CALLS), VA_WORLD_TO_SCREEN);
    if (!ok) return;

    g_uiMtx3d = VA_UI_MTX_3D + g_delta;
    g_uiMtxFlag = VA_UI_MTX_FLAG + g_delta;
    g_uiMtxOrtho = VA_UI_MTX_ORTHO + g_delta;
    g_uiQuadResume = VA_UI_QUAD_RESUME + g_delta;
    g_uiQuadResumeFlag = VA_UI_QUAD_RESUME_FLAG + g_delta;
    for (uintptr_t va : VA_UI_MTX_3D_CALLS) WriteCall(va, &UiMtx3dHook, 5);
    for (uintptr_t va : VA_UI_MTX_FLAG_CALLS) WriteCall(va, &UiMtxFlagHook, 5);
    for (uintptr_t va : VA_UI_MTX_ORTHO_CALLS) WriteCall(va, &UiMtxOrthoHook, 5);
    for (uintptr_t va : VA_UI_SCISSOR_CALLS) WriteCall(va, &UiScissor, 5);
    for (uintptr_t va : VA_WTS_UI_CALLS) WriteCall(va, &UiWorldToScreen, 5);
    for (int i = 0; i < 3; ++i) WriteBytes(VA_UI_TEXT_PUSH[i] + 1, &g_uiOurs[i], 4);
    InstallLogoAspect();
    WriteJmp(VA_UI_QUAD_PUSH[0], &UiQuad3dHook, 7);
    WriteJmp(VA_UI_QUAD_PUSH[1], &UiQuadFlagHook, 7);
    WriteJmp(VA_UI_QUAD_PUSH[2], &UiQuad2dHook, 7);
    InstallTintAspect();
    InstallRadarMap();
    Log("HUD aspect: the UI keeps its 16:9 proportions (%u marker calls).", (unsigned)_countof(VA_WTS_UI_CALLS));
}
