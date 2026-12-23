// ---------------------------------------------------------------------------
// Photo mode (F10): freeze the world, fly a free camera, hide the HUD. See docs/RESEARCH.md §16.
// Included into dllmain.cpp after the patching helpers; uses Log/At/WriteCall/WriteJmp/Matches/g_delta.
//
//  - Freeze: the game's own "stop world" bit 31 of 0x1bea070 (skips AI, objects, slow-rate cascade and
//    the Havok step; rendering and the camera tick keep running). Re-asserted every frame.
//  - Input: 0xa1e8a0 calls a disabled hook 0xdf7c00 ("return 0"); when it returns non-zero the game
//    zeroes all pads. We point that call at PhotoBlockInput.
//  - Camera: cCameraApp::UpdateMatrices 0xdb8090 calls the view builder 0xdb7e00 at 0xdb8097; just
//    before it we write eye/target/up/FOV into the main camera 0x1bea1d0, so view, projection,
//    view-proj and the culling frustum all follow.
//  - HUD: the render-queue executor 0xf9ae10 skips the draw items of the five UI layers.
//  - Mouse: the end of the game's DirectInput mouse poll 0xdd9710 adds its deltas to our counters and
//    zeroes them for the game; the photo tick drains them (look, wheel = FOV, menu pointer).
//  - Menu: photoui.cpp draws it just before Present; the game's Reset call goes through pui::ResetHook.
//  - Time: frozen with a one-frame step (the stop bit is lifted for 1/60 s of game time), or slow
//    motion (the ms -> multiplier scale and its minimum are scaled down).
//  Threads: input and state are updated on the main thread (after Present); the camera hook runs on
//  the game-logic thread and reads a locked snapshot.
// ---------------------------------------------------------------------------
static const uintptr_t VA_WORLD_FLAGS   = 0x01BEA070;   // bit 31 = world stopped
static const uintptr_t VA_MAIN_CAMERA   = 0x01BEA1D0;   // cCameraGame
static const uintptr_t VA_VIEW_BUILD    = 0x00DB7E00;   // thiscall, builds the view from eye/target/up
static const uintptr_t VA_VIEW_CALL     = 0x00DB8097;   // CALL 0xdb7e00 inside UpdateMatrices
static const uintptr_t VA_PAD_GATE_FN   = 0x00DF7C00;   // xor eax,eax; ret
static const uintptr_t VA_PAD_GATE_CALL = 0x00A1E8A7;   // CALL 0xdf7c00 inside the pad copy
static const uintptr_t VA_UI_EXEC       = 0x00F9AE76;   // MOV ECX,[EAX+0xC]; MOV EAX,[EAX+8]
static const uintptr_t VA_UI_EXEC_CONT  = 0x00F9AE7C;
static const uintptr_t VA_UI_EXEC_SKIP  = 0x00F9AE87;
static const uint8_t   kUiExecOrig[]    = { 0x8B, 0x48, 0x0C, 0x8B, 0x40, 0x08 };
// Wwise event posting, as used by the pause menu: post(name, 0) for SE buses, postBgm(name) for music.
static const uintptr_t VA_SND_POST      = 0x00E5E050;   // uint32 __cdecl (const char*, uint32)
static const uintptr_t VA_SND_POST_BGM  = 0x00E5E1B0;   // uint32 __cdecl (const char*)
static const uint8_t   kSndPostOrig[]   = { 0x83, 0xEC, 0x0C, 0x8B, 0x44, 0x24, 0x10, 0x8B, 0x4C, 0x24, 0x14 };
static const uint8_t   kSndPostBgmOrig[] = { 0x8B, 0x44, 0x24, 0x04, 0x56, 0x6A, 0x00, 0x50, 0xE8 };
// The game's DirectInput mouse poll 0xdd9710 ends in "MOV [0x1dd07f8], 1; RET" after GetDeviceState filled
// a DIMOUSESTATE at 0x1dd06d0 (non-exclusive, relative axes: lX/lY/lZ are this poll's deltas).
static const uintptr_t VA_MOUSE_POLL_END = 0x00DD97E7;
static const uintptr_t VA_MOUSE_STATE    = 0x01DD06D0;
static const uintptr_t VA_MOUSE_VALID    = 0x01DD07F8;
// The game's only IDirect3DDevice9::Reset call: "MOV EAX, [EDX+0x40]; CALL EAX" (device and
// parameters already pushed). Replaced by CALL pui::ResetHook.
static const uintptr_t VA_RESET_CALL     = 0x00F9D116;
static const uint8_t   kResetCallOrig[]  = { 0x8B, 0x42, 0x40, 0xFF, 0xD0 };
typedef uint32_t (__cdecl* SndPostFn)(const char*, uint32_t);
typedef uint32_t (__cdecl* SndPostBgmFn)(const char*);
static SndPostFn    g_sndPost = nullptr;
static SndPostBgmFn g_sndPostBgm = nullptr;
static int          g_photoMute = 1;
static bool         g_photoAudioPaused = false;

// Pause/resume the game's audio like its pause menu does (SE, voice and ambience buses), and the
// music the way the cutscene pause menu does. Always paired, so sounds the game paused stay paused.
static void PhotoAudio(bool pause)
{
    if (!g_photoMute || !g_sndPost || !g_sndPostBgm || pause == g_photoAudioPaused) return;
    g_sndPost(pause ? "core_se_sys_se_pause" : "core_se_sys_se_resume", 0);
    g_sndPostBgm(pause ? "bgm_Paused_Movie_Enter" : "bgm_Paused_Movie_Exit");
    g_photoAudioPaused = pause;
}

struct Vec3 { float x, y, z; };
static Vec3  V3(float x, float y, float z) { Vec3 v = { x, y, z }; return v; }
static Vec3  Add(Vec3 a, Vec3 b) { return V3(a.x + b.x, a.y + b.y, a.z + b.z); }
static Vec3  Mul(Vec3 a, float s) { return V3(a.x * s, a.y * s, a.z * s); }
static Vec3  Cross(Vec3 a, Vec3 b) { return V3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static Vec3  Norm(Vec3 a) { const float l = sqrtf(a.x * a.x + a.y * a.y + a.z * a.z); return l > 1e-6f ? Mul(a, 1 / l) : V3(0, 0, -1); }

struct PhotoCam { Vec3 eye, target, up; float fov; };
static SRWLOCK  g_photoLock = SRWLOCK_INIT;
static PhotoCam g_photoCam;                 // snapshot for the camera hook
static volatile LONG g_photoActive = 0;     // camera override on
static volatile LONG g_photoRestoreFov = 0; // write g_photoSavedFov once after exit
static float    g_photoSavedFov = 0;
static int      g_photoKey = VK_F10, g_photoEnabled = 1;
static float    g_photoSpeed = 4.0f;        // m/s
static bool     g_photoMouse = false;       // mouse poll hooked
static bool     g_photoUi = false;          // Reset call hooked: the on-screen menu can draw

extern "C" {
    uintptr_t g_viewBuildAddr = 0;
    volatile LONG g_photoBlockInput = 0;    // read by the pad gate (logic thread)
    volatile LONG g_photoHideUi = 0;        // read by the UI executor (render thread)
    uint32_t  g_uiLayerMask[4] = { 0, 0x40000000u, 0, 0x2C3u };   // layers 0x3e, 0x60, 0x61, 0x66 (map marker), 0x67, 0x69
    uint32_t  g_uiLayerSeen[4] = {};        // layers that queued draw items while the HUD was hidden
    uintptr_t g_uiExecCont = 0, g_uiExecSkip = 0;
    volatile LONG g_photoMouseOn = 0;       // collect mouse deltas (logic thread adds, main thread drains)
    volatile LONG g_photoMouseDx = 0, g_photoMouseDy = 0, g_photoMouseDz = 0;
    volatile LONG g_photoMouseBtn = 0;      // DIMOUSESTATE.rgbButtons of the last poll (0x80 per pressed button)
    uintptr_t g_mouseStateAddr = 0, g_mouseValidAddr = 0;
}

// Rising edge of a held key or button.
struct PhotoEdge {
    bool prev = false;
    bool Step(bool now) { const bool e = now && !prev; prev = now; return e; }
};
// Rising edge, then repeats while held (menu navigation, frame step).
struct PhotoRepeat {
    bool prev = false;
    float t = 0;
    bool Step(bool now, float dt, float first = 0.38f, float every = 0.07f)
    {
        if (!now) { prev = false; return false; }
        if (!prev) { prev = true; t = first; return true; }
        t -= dt;
        if (t <= 0) { t += every; return true; }
        return false;
    }
};
struct PhotoShot { Vec3 eye; float yaw, pitch, roll, fov; };

// Free-camera state (main thread only).
static struct {
    bool on = false, f10Down = false;
    bool menu = true, usingPad = false;
    Vec3 eye;
    float yaw = 0, pitch = 0, roll = 0, fov = 0;
    PhotoShot start;                        // where photo mode began
    PhotoShot slots[pui::kSlots];
    Vec3 pivot;                             // orbit centre: the game camera's target at entry
    float orbitDist = 3.0f;
    bool orbit = false;
    float stepLeft = 0;                     // frame step still to run, in 1/60 s units
    uint32_t savedWorldBit = 0;
    int releaseWait = 0;
    int huntLayer = -1;                     // N / M layer hunt: extra layer hidden for testing
    bool huntPrev = false, huntNext = false;
    PhotoEdge eTab, eBack, eH, eX, eG, eDpadL, eEnter, eA, eLB, eRB, eBrL, eBrR, eP, eO, eKey[pui::kSlots];
    PhotoRepeat rUp, rDown, rLeft, rRight, rStepKey, rStepPad;
} g_pm;

static pui::Model g_ui;                     // what the menu shows and edits
static pui::Input g_uiIn;                   // input for the next menu frame
static int        g_photoMenuOnEnter = 1;   // [PhotoMode] Menu
static float      g_multScaleSaved = 0;     // VA_MULT_SCALE before slow motion changed it
static bool       g_slowApplied = false;
static const float kPi = 3.14159265f;

typedef DWORD (WINAPI* XInputGetStateFn)(DWORD, void*);
static XInputGetStateFn g_xinputGet = nullptr;
struct XPad { DWORD packet; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; };

static float Stick(SHORT v)
{
    const float f = v / 32767.0f, dz = 0.18f;
    if (fabsf(f) < dz) return 0;
    return (f > 0 ? f - dz : f + dz) / (1 - dz);
}

static bool GameForeground()
{
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

static bool KeyDown(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

// Called by the game's pad copy instead of the disabled hook: non-zero = zero every pad.
extern "C" int __cdecl PhotoBlockInput(int) { return g_photoBlockInput ? 1 : 0; }

// Camera hook: runs on the logic thread right before the view is built (ECX = camera).
extern "C" void __cdecl PhotoCameraPre(uint8_t* cam)
{
    if (cam != reinterpret_cast<uint8_t*>(VA_MAIN_CAMERA + g_delta)) return;
    if (g_photoRestoreFov) {
        *reinterpret_cast<float*>(cam + 0x94) = g_photoSavedFov;
        g_photoRestoreFov = 0;
    }
    if (!g_photoActive) return;
    AcquireSRWLockShared(&g_photoLock);
    const PhotoCam pc = g_photoCam;
    ReleaseSRWLockShared(&g_photoLock);
    float* eye = reinterpret_cast<float*>(cam + 0x1B0);
    float* tgt = reinterpret_cast<float*>(cam + 0x1C0);
    float* up = reinterpret_cast<float*>(cam + 0x1D0);
    eye[0] = pc.eye.x; eye[1] = pc.eye.y; eye[2] = pc.eye.z;
    tgt[0] = pc.target.x; tgt[1] = pc.target.y; tgt[2] = pc.target.z;
    up[0] = pc.up.x; up[1] = pc.up.y; up[2] = pc.up.z;
    *reinterpret_cast<float*>(cam + 0x4F0) = 0.0f;   // the game's own roll; ours is in `up`
    *reinterpret_cast<float*>(cam + 0x94) = pc.fov;
}

// Replaces "CALL 0xdb7e00" (thiscall, ECX = camera): run our pre-step, then the original.
extern "C" __declspec(naked) void PhotoViewHook()
{
    __asm {
        push  ecx
        push  ecx
        call  PhotoCameraPre
        add   esp, 4
        pop   ecx
        jmp   dword ptr [g_viewBuildAddr]
    }
}

// Replaces "MOV ECX,[EAX+0xC]; MOV EAX,[EAX+8]" in the render-queue executor.
// EAX = command node ([eax] = key: layer bits 23..29, phase bits 20..22), EDX = layer.
extern "C" __declspec(naked) void PhotoUiExecHook()
{
    __asm {
        cmp   dword ptr [g_photoHideUi], 0
        je    orig
        mov   ecx, dword ptr [eax]
        shr   ecx, 20
        and   ecx, 7
        cmp   ecx, 1                 // only the draw items; begin/end callbacks still run
        jne   orig
        bts   dword ptr [g_uiLayerSeen], edx
        bt    dword ptr [g_uiLayerMask], edx
        jc    skip
    orig:
        cmp   dword ptr [g_logUiOrder], 0   // diagnostic (uidiag.inl)
        je    run
        pushad
        push  dword ptr [eax + 0x0C]
        call  UiRaceDraw
        add   esp, 4
        popad
    run:
        mov   ecx, dword ptr [eax + 0x0C]
        mov   eax, dword ptr [eax + 0x08]
        jmp   dword ptr [g_uiExecCont]
    skip:
        jmp   dword ptr [g_uiExecSkip]
    }
}

// Replaces "MOV [0x1dd07f8], 1; RET" at the end of the mouse poll: add this poll's deltas to our
// counters while photo mode is on, then do the original store and return.
extern "C" __declspec(naked) void PhotoMousePollHook()
{
    __asm {
        push  eax
        push  ecx
        cmp   dword ptr [g_photoMouseOn], 0
        je    done
        mov   eax, dword ptr [g_mouseStateAddr]
        mov   ecx, dword ptr [eax]
        lock add dword ptr [g_photoMouseDx], ecx
        mov   ecx, dword ptr [eax + 4]
        lock add dword ptr [g_photoMouseDy], ecx
        mov   ecx, dword ptr [eax + 8]
        lock add dword ptr [g_photoMouseDz], ecx
        mov   ecx, dword ptr [eax + 0x0C]
        mov   dword ptr [g_photoMouseBtn], ecx
        xor   ecx, ecx               // the game sees a still mouse with no buttons
        mov   dword ptr [eax], ecx
        mov   dword ptr [eax + 4], ecx
        mov   dword ptr [eax + 8], ecx
        mov   dword ptr [eax + 0x0C], ecx
    done:
        mov   eax, dword ptr [g_mouseValidAddr]
        mov   dword ptr [eax], 1
        pop   ecx
        pop   eax
        ret
    }
}

static void PhotoPublish()
{
    const float cp = cosf(g_pm.pitch);
    const Vec3 fwd = V3(-sinf(g_pm.yaw) * cp, sinf(g_pm.pitch), -cosf(g_pm.yaw) * cp);
    const Vec3 right = Norm(Cross(fwd, V3(0, 1, 0)));
    const Vec3 up0 = Cross(right, fwd);
    PhotoCam pc;
    pc.eye = g_pm.eye;
    pc.target = Add(g_pm.eye, fwd);
    pc.up = Add(Mul(up0, cosf(g_pm.roll)), Mul(right, sinf(g_pm.roll)));
    pc.fov = g_pm.fov;
    AcquireSRWLockExclusive(&g_photoLock);
    g_photoCam = pc;
    ReleaseSRWLockExclusive(&g_photoLock);
}

static Vec3 PhotoForward(float yaw, float pitch)
{
    const float cp = cosf(pitch);
    return V3(-sinf(yaw) * cp, sinf(pitch), -cosf(yaw) * cp);
}

static float PhotoBaseFov() { return g_photoSavedFov > 0.1f && g_photoSavedFov < 3.0f ? g_photoSavedFov : 0.8727f; }

static void PhotoLookAt(Vec3 from, Vec3 to)
{
    const Vec3 d = Norm(V3(to.x - from.x, to.y - from.y, to.z - from.z));
    g_pm.pitch = asinf(d.y < -1 ? -1 : d.y > 1 ? 1 : d.y);
    g_pm.yaw = atan2f(-d.x, -d.z);
}

static PhotoShot PhotoGetShot() { PhotoShot s = { g_pm.eye, g_pm.yaw, g_pm.pitch, g_pm.roll, g_pm.fov }; return s; }
static void PhotoSetShot(const PhotoShot& s)
{
    g_pm.eye = s.eye; g_pm.yaw = s.yaw; g_pm.pitch = s.pitch; g_pm.roll = s.roll; g_pm.fov = s.fov;
    g_pm.orbit = g_ui.orbit = false;
}

// Slow motion: the game turns frame time (ms) into its frame multiplier with VA_MULT_SCALE and clamps
// the result at g_minMult; both are scaled, so everything driven by the multiplier slows down evenly.
// Applied every frame because the F8 / F9 keys reset g_minMult.
static void PhotoSlowApply(float f)
{
    float* sc = At<float>(VA_MULT_SCALE);
    if (!g_slowApplied) { g_multScaleSaved = *sc; g_slowApplied = true; }
    *sc = g_multScaleSaved * f;
    ApplyMode();
    g_minMult *= f;
}
static void PhotoSlowRestore()
{
    if (!g_slowApplied) return;
    *At<float>(VA_MULT_SCALE) = g_multScaleSaved;
    ApplyMode();
    g_slowApplied = false;
}

// The menu's settings that outlive a session go back to hfblade.ini.
static void PhotoSaveSettings()
{
    struct { const char* key; int value; } items[] = {
        { "SpeedCmPerSec", g_ui.speedCm }, { "MouseSensitivity", g_ui.sensPct }, { "MouseInvertY", g_ui.invertY ? 1 : 0 },
        { "SlowMotionPercent", pui::kSlowPct[g_ui.slowIdx] }, { "Grid", g_ui.grid }, { "Letterbox", g_ui.box }, { "HintBar", g_ui.hints ? 1 : 0 } };
    for (auto& it : items) {
        if (int(GetPrivateProfileIntA("PhotoMode", it.key, -12345, g_ini)) == it.value) continue;
        char v[16];
        _snprintf_s(v, _TRUNCATE, "%d", it.value);
        WritePrivateProfileStringA("PhotoMode", it.key, v, g_ini);
    }
}

static void PhotoEnter()
{
    uint8_t* cam = reinterpret_cast<uint8_t*>(VA_MAIN_CAMERA + g_delta);
    const float* eye = reinterpret_cast<const float*>(cam + 0x1B0);
    const float* tgt = reinterpret_cast<const float*>(cam + 0x1C0);
    g_pm.eye = V3(eye[0], eye[1], eye[2]);
    g_pm.pivot = V3(tgt[0], tgt[1], tgt[2]);
    PhotoLookAt(g_pm.eye, g_pm.pivot);
    g_pm.roll = 0;
    g_photoSavedFov = *reinterpret_cast<const float*>(cam + 0x94);
    g_pm.fov = PhotoBaseFov();
    g_pm.start = PhotoGetShot();
    g_ui.fovDeg = g_pm.fov * 180.0f / kPi;   // the tick reads the menu's values first
    g_ui.rollDeg = 0;
    for (bool& u : g_ui.slotUsed) u = false;   // slots belong to this place in the game
    g_pm.orbit = g_ui.orbit = false;
    g_ui.slowMo = false;
    g_ui.gameHud = false;
    g_pm.stepLeft = 0;
    g_pm.menu = g_photoMenuOnEnter != 0;
    uint32_t* flags = At<uint32_t>(VA_WORLD_FLAGS);
    g_pm.savedWorldBit = *flags & 0x80000000u;
    *flags |= 0x80000000u;
    PhotoPublish();
    g_pm.on = true;
    g_photoBlockInput = 1;
    g_photoHideUi = 1;
    g_photoActive = 1;
    InterlockedExchange(&g_photoMouseDx, 0);
    InterlockedExchange(&g_photoMouseDy, 0);
    InterlockedExchange(&g_photoMouseDz, 0);
    g_photoMouseOn = g_photoMouse ? 1 : 0;
    PhotoAudio(true);
    memset(g_uiLayerSeen, 0, sizeof g_uiLayerSeen);
    Log("photo mode: on (eye %.2f %.2f %.2f, fov %.3f)", g_pm.eye.x, g_pm.eye.y, g_pm.eye.z, g_pm.fov);
}

static void PhotoExit()
{
    g_photoActive = 0;
    g_photoMouseOn = 0;
    g_photoRestoreFov = 1;
    g_photoHideUi = 0;
    if (g_pm.huntLayer >= 0) {   // undo the layer-hunt test bit
        g_uiLayerMask[g_pm.huntLayer >> 5] &= ~(1u << (g_pm.huntLayer & 31));
        g_pm.huntLayer = -1;
    }
    PhotoSlowRestore();
    uint32_t* flags = At<uint32_t>(VA_WORLD_FLAGS);
    *flags = (*flags & ~0x80000000u) | g_pm.savedWorldBit;
    g_pm.on = false;
    PhotoAudio(false);
    g_pm.releaseWait = 90;   // keep the pads blocked until the buttons are released (max ~0.75 s)
    PhotoSaveSettings();
    Log("photo mode: off");
}

// Just before Present (LimiterHook, main thread): the menu, hint bar, grid and letterbox.
static void PhotoDraw()
{
    if (!g_photoUi || !g_pm.on || (!g_uiIn.menu && g_ui.box == pui::kBoxOff)) return;
    pui::Draw(*At<void*>(kPresentOperand), g_uiIn, g_ui);
    g_uiIn.mouseDx = g_uiIn.mouseDy = 0;
}

// Once per frame from LimiterHook (main thread), after Present. dt in seconds.
static void PhotoTick(float dt)
{
    if (!g_photoEnabled || !g_viewBuildAddr) return;
    const bool fg = GameForeground();
    const bool f10 = fg && KeyDown(g_photoKey);
    if (f10 && !g_pm.f10Down) { if (g_pm.on) PhotoExit(); else PhotoEnter(); }
    g_pm.f10Down = f10;

    XPad pad = {};
    const bool padOk = g_xinputGet && g_xinputGet(0, &pad) == ERROR_SUCCESS;
    if (!g_pm.on) {
        if (g_pm.releaseWait > 0) {
            const bool held = padOk && (pad.buttons || pad.lt > 30 || pad.rt > 30 || Stick(pad.lx) || Stick(pad.ly));
            if (!held || --g_pm.releaseWait == 0) { g_pm.releaseWait = 0; g_photoBlockInput = 0; }
        }
        g_uiIn.menu = false;
        return;
    }
    if (dt > 0.1f) dt = 0.1f;
    const WORD b = padOk ? pad.buttons : 0;
    const auto K = [fg](int vk) { return fg && KeyDown(vk); };

    // Mouse: deltas and buttons come from the game's own DirectInput poll.
    const LONG mdx = InterlockedExchange(&g_photoMouseDx, 0);
    const LONG mdy = InterlockedExchange(&g_photoMouseDy, 0);
    const LONG mdz = InterlockedExchange(&g_photoMouseDz, 0);
    const LONG mbtn = g_photoMouseBtn;
    const bool lmb = fg && g_photoMouse && (mbtn & 0x80), rmb = fg && g_photoMouse && (mbtn & 0x8000);

    // Which device was used last decides the hint bar.
    if (b || Stick(pad.lx) || Stick(pad.ly) || Stick(pad.rx) || Stick(pad.ry)) g_pm.usingPad = true;
    if ((fg && (mdx || mdy || lmb || rmb)) || K('W') || K('A') || K('S') || K('D') || K(VK_TAB)) g_pm.usingPad = false;

    // Menu on / off: Tab or Back.
    const bool tabE = g_pm.eTab.Step(K(VK_TAB)), backE = g_pm.eBack.Step((b & 0x0020) != 0);
    if (tabE || backE) g_pm.menu = !g_pm.menu;
    const bool menu = g_pm.menu && g_photoUi;

    // Menu navigation (arrows / d-pad, Enter / A, [ ] / LB RB). The repeaters always run so a key
    // held while the menu opens does not fire at once.
    pui::Input& in = g_uiIn;
    const float mdxKeep = in.mouseDx, mdyKeep = in.mouseDy;   // not drawn yet (menu hidden): keep summing
    in = pui::Input();
    in.dt = dt;
    in.menu = menu;
    in.usingPad = g_pm.usingPad;
    in.cursor = menu && g_photoMouse && !rmb;
    in.lmb = lmb;
    if (in.cursor) { in.mouseDx = mdxKeep + float(mdx); in.mouseDy = mdyKeep + float(mdy); }
    const bool up = g_pm.rUp.Step(K(VK_UP) || (b & 0x0001), dt), down = g_pm.rDown.Step(K(VK_DOWN) || (b & 0x0002), dt);
    const bool left = g_pm.rLeft.Step(K(VK_LEFT) || (b & 0x0004), dt), right = g_pm.rRight.Step(K(VK_RIGHT) || (b & 0x0008), dt);
    const bool enter = g_pm.eEnter.Step(K(VK_RETURN)), aBtn = g_pm.eA.Step((b & 0x1000) != 0);
    const bool lbE = g_pm.eLB.Step((b & 0x0100) != 0), rbE = g_pm.eRB.Step((b & 0x0200) != 0);
    const bool brL = g_pm.eBrL.Step(K(VK_OEM_4)), brR = g_pm.eBrR.Step(K(VK_OEM_6));
    if (menu) {
        in.up = up; in.down = down; in.left = left; in.right = right;
        in.activate = enter || aBtn;
        in.tabPrev = lbE || brL; in.tabNext = rbE || brR;
    }

    // Requests the menu made while drawing the last frame.
    g_pm.fov = g_ui.fovDeg * kPi / 180.0f;
    g_pm.roll = g_ui.rollDeg * kPi / 180.0f;
    g_photoSpeed = g_ui.speedCm / 100.0f;
    if (g_ui.reqResetLens) { g_pm.roll = 0; g_pm.fov = PhotoBaseFov(); }
    if (g_ui.reqResetCam) PhotoSetShot(g_pm.start);
    if (g_ui.reqPortrait) g_pm.roll = fabsf(g_pm.roll - kPi * 0.5f) < 0.01f ? 0.0f : kPi * 0.5f;
    if (g_ui.reqSave >= 0 && g_ui.reqSave < pui::kSlots) { g_pm.slots[g_ui.reqSave] = PhotoGetShot(); g_ui.slotUsed[g_ui.reqSave] = true; }
    for (int i = 0; i < pui::kSlots; ++i)
        if ((g_pm.eKey[i].Step(K('1' + i)) || g_ui.reqLoad == i) && g_ui.slotUsed[i]) PhotoSetShot(g_pm.slots[i]);
    bool stepReq = g_ui.reqStep;
    g_ui.reqStep = g_ui.reqResetLens = g_ui.reqResetCam = g_ui.reqPortrait = false;
    g_ui.reqSave = g_ui.reqLoad = -1;

    // Hotkeys that work with the menu open or closed.
    if (g_pm.eH.Step(K('H')) | g_pm.eX.Step((b & 0x4000) != 0)) g_ui.gameHud = !g_ui.gameHud;
    if (g_pm.eG.Step(K('G')) | (g_pm.eDpadL.Step((b & 0x0004) != 0) && !menu)) g_ui.slowMo = !g_ui.slowMo;
    if (g_pm.rStepKey.Step(K('F'), dt, 0.35f, 0.1f)) stepReq = true;
    if (g_pm.rStepPad.Step((b & 0x0008) != 0 && !menu, dt, 0.35f, 0.1f)) stepReq = true;
    if (g_pm.eP.Step(K('P'))) g_pm.roll = fabsf(g_pm.roll - kPi * 0.5f) < 0.01f ? 0.0f : kPi * 0.5f;
    if (g_pm.eO.Step(K('O'))) g_ui.orbit = !g_ui.orbit;
    g_photoHideUi = g_ui.gameHud ? 0 : 1;

    // Layer hunt (N / M): hide one more of the layers seen drawing while the HUD is hidden, to find
    // the layer of a HUD element that stays visible. Each step is logged.
    const bool prevK = K('N'), nextK = K('M');
    if ((prevK && !g_pm.huntPrev) || (nextK && !g_pm.huntNext)) {
        if (g_pm.huntLayer >= 0) g_uiLayerMask[g_pm.huntLayer >> 5] &= ~(1u << (g_pm.huntLayer & 31));
        int l = g_pm.huntLayer;
        for (int i = 0; i < 128; i++) {
            l = nextK ? (l + 1) & 127 : (l + 127) & 127;
            const bool seen = (g_uiLayerSeen[l >> 5] >> (l & 31)) & 1;
            const bool hidden = (g_uiLayerMask[l >> 5] >> (l & 31)) & 1;
            if (seen && !hidden) break;
            if (i == 127) l = -1;
        }
        g_pm.huntLayer = l;
        if (l >= 0) g_uiLayerMask[l >> 5] |= 1u << (l & 31);
        Log("photo mode: layer hunt: also hiding layer 0x%02X", l < 0 ? 0 : l);
    }
    g_pm.huntPrev = prevK;
    g_pm.huntNext = nextK;

    // Time: frozen (with frame step) or slowed down.
    uint32_t* flags = At<uint32_t>(VA_WORLD_FLAGS);
    if (g_ui.slowMo) {
        g_pm.stepLeft = 0;
        *flags &= ~0x80000000u;
        PhotoSlowApply(pui::kSlowPct[g_ui.slowIdx] / 100.0f);
    } else {
        PhotoSlowRestore();
        if (stepReq && g_pm.stepLeft <= 0) g_pm.stepLeft = 1.0f;   // one 60 fps frame of game time
        if (g_pm.stepLeft > 0) {
            *flags &= ~0x80000000u;   // the next update runs; count the game time it will use
            g_pm.stepLeft -= *At<float>(VA_FRAME_MULT);
        } else {
            *flags |= 0x80000000u;    // also: scene init may rewrite the flags; keep the world stopped
        }
    }

    // Camera input.
    float mx = 0, mz = 0, my = 0, look_x = 0, look_y = 0, roll = 0, zoom = 0;
    bool fast = false, slow = false;
    if (padOk) {
        mx += Stick(pad.lx); mz += Stick(pad.ly);
        look_x += Stick(pad.rx); look_y += Stick(pad.ry);
        my += (pad.rt - pad.lt) / 255.0f;
        if (!menu) {
            if (b & 0x0100) roll -= 1;   // LB
            if (b & 0x0200) roll += 1;   // RB
            if (b & 0x0001) zoom -= 1;   // d-pad up: narrower FOV (zoom in)
            if (b & 0x0002) zoom += 1;   // d-pad down
        }
        if (b & 0x0040) fast = true;     // L3
        if (b & 0x8000) { g_pm.roll = 0; g_pm.fov = PhotoBaseFov(); }   // Y: reset
    }
    if (fg) {
        if (KeyDown('W')) mz += 1;
        if (KeyDown('S')) mz -= 1;
        if (KeyDown('D')) mx += 1;
        if (KeyDown('A')) mx -= 1;
        if (KeyDown(VK_SPACE)) my += 1;
        if (KeyDown(VK_CONTROL)) my -= 1;
        if (KeyDown('Q')) roll -= 1;
        if (KeyDown('E')) roll += 1;
        if (KeyDown('Z') || KeyDown(VK_PRIOR)) zoom -= 1;
        if (KeyDown('X') || KeyDown(VK_NEXT)) zoom += 1;
        if (!menu) {   // with the menu open the arrows select and change settings
            if (KeyDown(VK_LEFT)) look_x -= 1;
            if (KeyDown(VK_RIGHT)) look_x += 1;
            if (KeyDown(VK_UP)) look_y += 1;
            if (KeyDown(VK_DOWN)) look_y -= 1;
        }
        if (KeyDown(VK_SHIFT)) fast = true;
        if (KeyDown(VK_MENU)) slow = true;
        if (KeyDown('R')) { g_pm.roll = 0; g_pm.fov = PhotoBaseFov(); }
    }
    const float lookRate = 1.8f;   // rad/s at full stick
    g_pm.yaw -= look_x * lookRate * dt;
    g_pm.pitch += look_y * lookRate * dt;

    // Mouse look: always with the menu hidden, while RMB is held with it open. Wheel = FOV.
    if (fg && g_photoMouse) {
        if (!in.cursor) {
            // 0.12 degrees per count at the entry FOV; slower when zoomed in so aiming stays precise.
            const float perCount = 0.0021f * (g_ui.sensPct / 100.0f) * (g_pm.fov / PhotoBaseFov());
            g_pm.yaw -= mdx * perCount;
            g_pm.pitch -= (g_ui.invertY ? -mdy : mdy) * perCount;
        }
        g_pm.fov *= expf(-(mdz / 120.0f) * 0.08f);   // one notch: about 8% narrower (wheel up = zoom in)
    }
    if (g_pm.pitch > 1.55f) g_pm.pitch = 1.55f;
    if (g_pm.pitch < -1.55f) g_pm.pitch = -1.55f;
    g_pm.roll += roll * 1.2f * dt;
    if (g_pm.roll > kPi) g_pm.roll -= 2 * kPi;
    if (g_pm.roll < -kPi) g_pm.roll += 2 * kPi;
    g_pm.fov *= expf(zoom * 0.9f * dt);
    if (g_pm.fov < 0.09f) g_pm.fov = 0.09f;   // ~5 deg
    if (g_pm.fov > 2.1f) g_pm.fov = 2.1f;     // ~120 deg

    // Orbit: turn around the point the game camera aimed at when photo mode began (usually Raiden).
    if (g_ui.orbit != g_pm.orbit) {
        g_pm.orbit = g_ui.orbit;
        if (g_pm.orbit) {
            const Vec3 d = V3(g_pm.pivot.x - g_pm.eye.x, g_pm.pivot.y - g_pm.eye.y, g_pm.pivot.z - g_pm.eye.z);
            g_pm.orbitDist = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
            if (g_pm.orbitDist < 0.3f) g_pm.orbitDist = 0.3f;
            PhotoLookAt(g_pm.eye, g_pm.pivot);
        }
    }
    const float speed = g_photoSpeed * (fast ? 4.0f : 1.0f) * (slow ? 0.25f : 1.0f) * dt;
    if (g_pm.orbit) {
        // look turns around the centre, W / S change the distance, A / D circle, Space / Ctrl raise the centre
        g_pm.yaw -= mx * speed / g_pm.orbitDist;
        g_pm.orbitDist -= mz * speed;
        if (g_pm.orbitDist < 0.3f) g_pm.orbitDist = 0.3f;
        g_pm.pivot.y += my * speed;
        g_pm.eye = Add(g_pm.pivot, Mul(PhotoForward(g_pm.yaw, g_pm.pitch), -g_pm.orbitDist));
    } else {
        const Vec3 fwd = PhotoForward(g_pm.yaw, g_pm.pitch);
        const Vec3 rightV = Norm(Cross(fwd, V3(0, 1, 0)));
        g_pm.eye = Add(g_pm.eye, Add(Add(Mul(fwd, mz * speed), Mul(rightV, mx * speed)), V3(0, my * speed, 0)));
    }
    PhotoPublish();

    // Back to the menu.
    g_ui.fovDeg = g_pm.fov * 180.0f / kPi;
    g_ui.rollDeg = g_pm.roll * 180.0f / kPi;
    g_ui.mouse = g_photoMouse;
}

static void InstallPhotoMode(const char* ini)
{
    g_photoEnabled = GetPrivateProfileIntA("PhotoMode", "Enabled", cfg::kPhotoMode, ini);
    if (!g_photoEnabled) { Log("Photo mode: disabled."); return; }
    g_photoKey = GetPrivateProfileIntA("PhotoMode", "Key", cfg::kPhotoKey, ini);
    g_photoMute = GetPrivateProfileIntA("PhotoMode", "PauseAudio", 1, ini);
    g_photoMenuOnEnter = GetPrivateProfileIntA("PhotoMode", "Menu", cfg::kPhotoMenu, ini);
    {   // the menu's settings
        const auto clampi = [](int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; };
        g_ui.speedCm = clampi(GetPrivateProfileIntA("PhotoMode", "SpeedCmPerSec", cfg::kPhotoSpeed, ini), 25, 2000);
        g_ui.sensPct = clampi(GetPrivateProfileIntA("PhotoMode", "MouseSensitivity", cfg::kPhotoMouseSens, ini), 10, 400);
        g_ui.invertY = GetPrivateProfileIntA("PhotoMode", "MouseInvertY", cfg::kPhotoInvertY, ini) != 0;
        const int slow = GetPrivateProfileIntA("PhotoMode", "SlowMotionPercent", cfg::kPhotoSlowPct, ini);
        for (int i = 0; i < pui::kSlowCount; ++i) if (pui::kSlowPct[i] <= slow) g_ui.slowIdx = i;
        g_ui.grid = clampi(GetPrivateProfileIntA("PhotoMode", "Grid", 0, ini), 0, pui::kGridCount - 1);
        g_ui.box = clampi(GetPrivateProfileIntA("PhotoMode", "Letterbox", 0, ini), 0, pui::kBoxCount - 1);
        g_ui.hints = GetPrivateProfileIntA("PhotoMode", "HintBar", 1, ini) != 0;
        g_photoSpeed = g_ui.speedCm / 100.0f;
    }

    bool ok = Matches("UiExec", VA_UI_EXEC, kUiExecOrig, sizeof kUiExecOrig);
    const struct { uintptr_t site, target; const char* name; } calls[] = {
        { VA_VIEW_CALL, VA_VIEW_BUILD, "ViewCall" }, { VA_PAD_GATE_CALL, VA_PAD_GATE_FN, "PadGate" } };
    for (auto& c : calls) {
        const uint8_t* p = At<uint8_t>(c.site);
        if (p[0] != 0xE8 || c.site + g_delta + 5 + *reinterpret_cast<const int32_t*>(p + 1) != c.target + g_delta) {
            Log("Signature mismatch at %s (0x%08X).", c.name, (unsigned)(c.site + g_delta));
            ok = false;
        }
    }
    if (!ok) { Log("Photo mode: signatures do not match. Not applied."); g_photoEnabled = 0; return; }

    if (Matches("SndPost", VA_SND_POST, kSndPostOrig, sizeof kSndPostOrig) &&
        Matches("SndPostBgm", VA_SND_POST_BGM, kSndPostBgmOrig, sizeof kSndPostBgmOrig)) {
        g_sndPost = reinterpret_cast<SndPostFn>(VA_SND_POST + g_delta);
        g_sndPostBgm = reinterpret_cast<SndPostBgmFn>(VA_SND_POST_BGM + g_delta);
    } else Log("Photo mode: sound functions not matched; audio keeps playing.");
    {   // mouse look: "MOV [0x1dd07f8], 1; RET" with the relocated address
        uint8_t want[11] = { 0xC7, 0x05, 0, 0, 0, 0, 0x01, 0x00, 0x00, 0x00, 0xC3 };
        *reinterpret_cast<uint32_t*>(want + 2) = uint32_t(VA_MOUSE_VALID + g_delta);
        if (Matches("PhotoMouse", VA_MOUSE_POLL_END, want, sizeof want)) {
            g_mouseStateAddr = VA_MOUSE_STATE + g_delta;
            g_mouseValidAddr = VA_MOUSE_VALID + g_delta;
            WriteJmp(VA_MOUSE_POLL_END, &PhotoMousePollHook, 10);
            g_photoMouse = true;
        } else Log("Photo mode: mouse poll not matched; no mouse look.");
    }
    // On-screen menu: it needs the game's Reset call so it can free its buffers first. Without that
    // hook the menu stays off (Alt+Tab or a mode change would otherwise fail the Reset).
    if (Matches("PhotoReset", VA_RESET_CALL, kResetCallOrig, sizeof kResetCallOrig)) {
        WriteCall(VA_RESET_CALL, reinterpret_cast<const void*>(&pui::ResetHook), sizeof kResetCallOrig);
        g_photoUi = true;
    } else Log("Photo mode: Reset call not matched; no on-screen menu (hotkeys only).");
    if (HMODULE xi = GetModuleHandleA("XINPUT1_3.dll"))
        g_xinputGet = reinterpret_cast<XInputGetStateFn>(GetProcAddress(xi, "XInputGetState"));
    g_viewBuildAddr = VA_VIEW_BUILD + g_delta;
    g_uiExecCont = VA_UI_EXEC_CONT + g_delta;
    g_uiExecSkip = VA_UI_EXEC_SKIP + g_delta;
    WriteCall(VA_VIEW_CALL, &PhotoViewHook, 5);
    WriteCall(VA_PAD_GATE_CALL, &PhotoBlockInput, 5);
    WriteJmp(VA_UI_EXEC, &PhotoUiExecHook, sizeof kUiExecOrig);
    char extra[128];   // [PhotoMode] HideLayers: more UI layers to hide, hex, comma separated
    GetPrivateProfileStringA("PhotoMode", "HideLayers", "", extra, sizeof extra, ini);
    char* ctx = nullptr;
    for (char* t = strtok_s(extra, ", ", &ctx); t; t = strtok_s(nullptr, ", ", &ctx)) {
        const unsigned long l = strtoul(t, nullptr, 16);
        if (l < 128) { g_uiLayerMask[l >> 5] |= 1u << (l & 31); Log("Photo mode: also hiding UI layer 0x%02lX.", l); }
    }
    Log("Photo mode: ready (key 0x%02X, gamepad %s, mouse %s, menu %s).", g_photoKey, g_xinputGet ? "yes" : "no",
        g_photoMouse ? "yes" : "no", g_photoUi ? "yes" : "no");
}
