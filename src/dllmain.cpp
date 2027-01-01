// HF Blade: remaster-style enhancement mod for METAL GEAR RISING: REVENGEANCE (Steam, x86).
// Loaded as a dinput8.dll proxy. All patches are applied in memory; game files are untouched.
// Addresses and rationale: docs/RESEARCH.md. MIT licensed.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <intrin.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include "config.h"
#include "photoui.h"
#include "dualsense.h"

// ---------------------------------------------------------------------------
// Target build (SHA-256 7174741f46ab4c22...ad34). Addresses assume image base 0x400000
// and are rebased at runtime if the exe is relocated.
// ---------------------------------------------------------------------------
static const uintptr_t kPreferredBase = 0x00400000;
static const DWORD     kTimeDateStamp = 0x52E76F3A;

static const uintptr_t VA_LIMITER      = 0x00F98070; // Present + Sleep-based limiter (void(void))
static const uintptr_t VA_PRESENT      = 0x00F97F90; // Present wrapper (int(void))
static const uintptr_t VA_CLAMP_SITE   = 0x00E03A07; // FLD1 ; FCOM [ESI+0x7C]  (min clamp of frame multiplier)
static const uintptr_t VA_CLAMP_RESUME = 0x00E03A0C; // FNSTSW AX
static const uintptr_t VA_RATE_MODE    = 0x01F206D0; // int: 1 = 30 fps mode, else 60 fps
static const uintptr_t VA_FRAME_MULT   = 0x01BE942C; // float: frame multiplier in 60 fps units
static const uintptr_t VA_MULT_SCALE   = 0x01BE9438; // float: ms -> multiplier scale
static const uintptr_t VA_FIXED_SITE   = 0x00E039A9; // fixed-multiplier path: FSTP ST0; FSTP ST1; FLD [ESP+0x10]
static const uintptr_t VA_FIXED_RESUME = 0x00E039B1; // FSTP [ESI+0x7C]
// Frame-time delta in the multiplier update 0xE03970: "FLD ST0; FSUB [ESI+0x80]" = now - last, both float
// milliseconds since startup (0xDF81D0). A float holds ~7 digits, so after an hour of play the step is
// 0.25 ms and after four hours 1 ms: fine at 60 fps, but at 240-360 fps (2.8-4.2 ms frames) the
// multiplier jitters by 10-35 %. Replaced with a double-precision QPC delta.
static const uintptr_t VA_FRAME_DELTA  = 0x00E03999;
static const uintptr_t VA_FRAME_DELTA_RESUME = 0x00E039A1; // FST [ESI+0x8C]
static const uint8_t   kFrameDeltaOrig[] = { 0xD9, 0xC0, 0xD8, 0xA6, 0x80, 0x00, 0x00, 0x00 };
// Camera turn speed. 0xDB9880 (shared by 8 camera states) turns the right-stick value into a per-frame
// rotation "x*|x|*K*arg" and only its upper limit is scaled by the multiplier, so the camera turned
// faster the higher the frame rate. Both products (pitch, yaw): FMUL [ESP+0x4C]; FSTP [ESP].
static const uintptr_t VA_CAM_PITCH    = 0x00DB99CB, VA_CAM_PITCH_RESUME = 0x00DB99D2;
static const uintptr_t VA_CAM_YAW      = 0x00DB9A3D, VA_CAM_YAW_RESUME   = 0x00DB9A44;
static const uint8_t   kCamTurnOrig[]  = { 0xD8, 0x4C, 0x24, 0x4C, 0xD9, 0x1C, 0x24 };
static const uintptr_t VA_FLAGS_060    = 0x01BEA060; // main-loop state flags that select 30 fps / fixed timing
static const uintptr_t VA_FLAGS_064    = 0x01BEA064;
static const uintptr_t VA_FLAGS_084    = 0x01BEA084;

// Display (16:10) patch sites. See docs/RESEARCH.md section 11.
static const uintptr_t VA_RES_TABLE_H  = 0x016EBF1C; // .rdata float 1080.0: mode-table entry 0 height
static const uintptr_t VA_RES_IDX5_H   = 0x00A30EB9; // MOV EAX,0x438 (index 5 = "1920x1080" height)
static const uintptr_t VA_CAM_ASPECT   = 0x016C3078; // .rdata float 16/9 used by the engine camera
static const uintptr_t VA_LETTERBOX[]  = { 0x00A3A8CE, 0x00A3A868, 0x00F9B9FC, 0x00F9B9A9, 0x00F9D5C6, 0x00F9D56F };
static const uint8_t   kLetterboxOrig[][2] = { {0x2B,0xC7}, {0x2B,0xC7}, {0x2B,0xC6}, {0x2B,0xC6}, {0x2B,0xC6}, {0x2B,0xC6} };
static const uint8_t   kXorEaxEax[]    = { 0x31, 0xC0 };
static const uint8_t   kResTableHOrig[] = { 0x00, 0x00, 0x87, 0x44 };          // 1080.0f
static const uint8_t   kResIdx5Orig[]  = { 0xB8, 0x38, 0x04, 0x00, 0x00 };     // MOV EAX,1080
static const uintptr_t VA_RES_TABLE_W  = 0x016EBF20; // .rdata float 1920.0: mode-table entry 0 width
static const uintptr_t VA_RES_IDX5_W   = 0x00A30EAA; // MOV EAX,0x780 (index 5 = "1920x1080" width)
static const uint8_t   kResTableWOrig[] = { 0x00, 0x00, 0xF0, 0x44 };          // 1920.0f
static const uint8_t   kResIdx5WOrig[] = { 0xB8, 0x80, 0x07, 0x00, 0x00 };     // MOV EAX,1920
// The two perspective calls of the 3D UI layer (its eye distance assumes a 1080-tall screen).
static const uintptr_t VA_PROJ_UI_CALLS[4] = { 0x00CACB8D, 0x00CACC2D,    // UI start
                                                0x00D1E43E, 0x00D1E47C };  // rebuild (0x00d1e1e0)
static const uint8_t   kCamAspectOrig[] = { 0x39, 0x8E, 0xE3, 0x3F };          // 1.7777778f
// Perspective builder (cdecl: out, vertical fov rad, aspect, near, far, 0, 0) and its 9 call sites.
static const uintptr_t VA_PROJ         = 0x00DDCCC0;
static const uintptr_t VA_PROJ_CALLS[] = { 0x00985F6C, 0x00A28128, 0x00A460F6, 0x00CACB8D, 0x00CACC2D,
                                           0x00D1E43E, 0x00D1E47C, 0x00DE5B18, 0x00F43CFB };

// QTE fixes. See docs/RESEARCH.md section 12.
// Mash-speed gauges: "FSUB dword [0x0163CCE0]" (0.01 per update) -> FSUB [g_qteDecay] (0.01 * mult).
static const uintptr_t VA_QTE_FSUB[] = { 0x005AC120, 0x005AC5B3, 0x005AEEA5, 0x00840AC9, 0x008410FA };
static const uintptr_t VA_QTE_DECAY_CONST = 0x0163CCE0;
// Menu model viewers turn the model 5 degrees per frame while the stick is held: "FSUB/FADD dword [0x0163CF60]"
// (0.0872665 rad, shared with ~500 other users, so only these operands move) -> [g_viewerStep] (5 deg per original UI frame).
static const struct { uintptr_t va; uint8_t modrm; } VA_VIEWER_SPIN[] = {
    { 0x009BC305, 0x25 }, { 0x009BC338, 0x05 }, { 0x009C32C6, 0x05 }, { 0x009C3988, 0x25 },
};
static const uintptr_t VA_VIEWER_STEP_CONST = 0x0163CF60;
// Integer gauge / timeout counters: 6-byte DEC/INC [ESI+disp32] -> CALL cave; NOP.
static const uintptr_t VA_QTE_DEC948  = 0x006127B7; // DEC dword [ESI+0x948]
static const uintptr_t VA_QTE_INC94C[] = { 0x00612782, 0x00611BA4 }; // INC dword [ESI+0x94C]
static const uint8_t   kDec948Orig[] = { 0xFF, 0x8E, 0x48, 0x09, 0x00, 0x00 };
static const uint8_t   kInc94COrig[] = { 0xFF, 0x86, 0x4C, 0x09, 0x00, 0x00 };
// Sundowner (Em0310) shield tug-of-war: press frame g += dt*[esi+0x938], else g -= dt*[esi+0x93C].
// A press is one frame, so at 120 fps each press adds half as much. Press: /mult. Decay: *ease.
static const uintptr_t VA_TUG_PRESS = 0x00584C3D;   // FMUL dword [ESI+0x938]
static const uintptr_t VA_TUG_DECAY = 0x00584C4B;   // FMUL dword [ESI+0x93C]
static const uint8_t   kTugPressOrig[] = { 0xD8, 0x8E, 0x38, 0x09, 0x00, 0x00 };
static const uint8_t   kTugDecayOrig[] = { 0xD8, 0x8E, 0x3C, 0x09, 0x00, 0x00 };

// Blade Mode fixes. See docs/RESEARCH.md section 13.
// "X / getRate()" sites meant to cancel world slow-mo; getRate() includes the frame multiplier,
// so the division also cancelled it. Redirect the CALL to a stub returning getRate()/mult.
static const uintptr_t VA_GET_RATE = 0x00E049B0;   // thiscall, no stack args, returns float in ST0
static const uintptr_t VA_RATE_DIV_CALLS[] = {
    0x005CC9B8, 0x005CD009, 0x005CD063, 0x005CD1DE, 0x005CD35E, 0x005CD4DF, 0x005CD64E, 0x005CD7CE, 0x005CDDE8,
    0x005CDF77, 0x005CE193, 0x005CE67E, 0x005CE7FE, 0x005CE97D, 0x005CEBFD, 0x008CE295, 0x00AE44C7 };
// Blade Mode entry (Raiden, Sam, Wolf): world slow-down = getRate() * [player+0x4078]. The slow-rate cascade multiplies
// by the frame multiplier again, so the world ran at 1/4 of the intended speed at 240 fps. Same stub.
static const uintptr_t VA_BLADE_ENTRY_CALLS[] = { 0x00BE4E62, 0x0089B265, 0x008CCBA9 };
// Zandatsu spine (BehaviorDatsu): getRate() is passed as an animation speed, which is scaled by the multiplier again.
static const uintptr_t VA_DATSU_SPEED_CALLS[] = { 0x00AE41A3, 0x00AE44D9 };
// Armstrong's final QTE (player actions 0x126, 0x127, 0x129 and Armstrong's side) has the same mistake on a stored copy
// of the rate: animation speed = 1.0 / [ESI+0x910], set once per step. FDIV dword [ESI+0x910]; ST0 is 1.0 at every site.
static const uintptr_t VA_STEP_DIV[] = {
    0x005ACFC6, 0x005ACFE7, 0x005B3F49, 0x005B3F69, 0x005B41CD, 0x005B41ED, 0x005B48FF,                 // Raiden, weapon
    0x005BB10C, 0x005BB12B, 0x005BB427, 0x005BB446, 0x005BB954, 0x005BB973, 0x005BC0C4, 0x005BC106 };   // Armstrong
static const uint8_t   kStepDivOrig[] = { 0xD8, 0xB6, 0x10, 0x09, 0x00, 0x00 };
// The slow-down before each of its cuts, and the time to press Blade Mode, count frames: FSUB dword [0x0163B5E0] (1.0).
static const uintptr_t VA_QTE_WINDOW[] = { 0x005B403F, 0x005B42C3, 0x005B4A34 };
// The same window counter [player+0x40A4] in every other Blade Mode prompt (enemies, bosses, DLC characters).
static const uintptr_t VA_BLADE_WINDOW[] = {
    0x0041AE7E, 0x00449A23, 0x00467A45, 0x00467D7D, 0x0046F3E5, 0x0046F4A1, 0x00485B8E, 0x00485C21, 0x00485D74,
    0x00485E19, 0x004A5CBD, 0x004A6198, 0x004A671D, 0x004C8C2D, 0x00520803, 0x005210C0, 0x00548A52, 0x00565943,
    0x005A2E77, 0x005A8644, 0x005A8C4B, 0x00611EF2, 0x006122C1, 0x00612A5D, 0x0089DEF3, 0x008A01FC, 0x008CFBB8,
    0x008D4791, 0x00B319FB, 0x00B31E51, 0x00B6601E, 0x00B6644E, 0x00B669AF, 0x00BC787A, 0x00BF03F2, 0x00BF0ABB };
// One more takes its 1.0 from ST1: FLD [ESI+0x40A4]; FSUB ST, ST(1)
static const uintptr_t VA_BLADE_WINDOW_ST = 0x0050AA23;
static const uint8_t   kBladeWindowStOrig[] = { 0xD9, 0x86, 0xA4, 0x40, 0x00, 0x00, 0xD8, 0xE1 };
static const uintptr_t VA_QTE_WINDOW_CONST = 0x0163B5E0;
// Armstrong carrying the wreck at the player (Em0700 actions 0x20015, 0x20016): two branches move him by a fixed step per frame.
static const uintptr_t VA_CARRY_MOVE = 0x005B1FE8, VA_CARRY_MOVE_RESUME = 0x005B2018;   // position += [ESI+0x1720..0x172C]
static const uint8_t   kCarryMoveOrig[] = {
    0xD9, 0x46, 0x50, 0xD8, 0x86, 0x20, 0x17, 0x00, 0x00, 0xD9, 0x5E, 0x50, 0xD9, 0x86, 0x24, 0x17, 0x00, 0x00, 0xD8, 0x46, 0x54, 0xD9, 0x5E, 0x54,
    0xD9, 0x86, 0x28, 0x17, 0x00, 0x00, 0xD8, 0x46, 0x58, 0xD9, 0x5E, 0x58, 0xD9, 0x86, 0x2C, 0x17, 0x00, 0x00, 0xD8, 0x46, 0x5C, 0xD9, 0x5E, 0x5C };
static const uintptr_t VA_CARRY_SLOW = 0x005B2779, VA_CARRY_SLOW_CONST = 0x01643120;    // Blade Mode: FLD dword [0.024]
// Slow-mo ramp lerps "inter += (target - inter) * k" applied per frame: FMUL dword [ESI+0x3430].
static const uintptr_t VA_LERP_WORLD = 0x00BC285A, VA_LERP_WORLD_RESUME = 0x00BC2860;
static const uintptr_t VA_LERP_PLAYER = 0x00BC287C, VA_LERP_PLAYER_RESUME = 0x00BC2882;
static const uint8_t   kLerpOrig[] = { 0xD8, 0x8E, 0x30, 0x34, 0x00, 0x00 };
// Blade Mode energy drain: every Blade Mode frame the player subtracts "coef() * [ESI+0x338C]" from the
// fuel cells (0xbc3000) without any time step, so the energy bar empties twice as fast at 120 fps.
// Raiden 0xbf256e, plus the same code for the two DLC characters (Sam, Blade Wolf).
static const uintptr_t VA_BLADE_DRAIN[] = { 0x00BF256E, 0x00877147, 0x008B8457 }; // FMUL dword [ESI+0x338C]
static const uint8_t   kBladeDrainOrig[] = { 0xD8, 0x8E, 0x8C, 0x33, 0x00, 0x00 };

static const uint8_t kLimiterOrig[] = { 0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8 };
static const uint8_t kClampOrig[]   = { 0xD9, 0xE8, 0xD8, 0x56, 0x7C };
static const uint8_t kFixedOrig[]   = { 0xDD, 0xD8, 0xDD, 0xD9, 0xD9, 0x44, 0x24, 0x10 };
// Present wrapper starts with "MOV EAX, [0x01F206D4]". The exe is ASLR-enabled, so the
// absolute operand is relocated at load time and is checked as (0x01F206D4 + delta).
static const uint8_t   kPresentOpcode  = 0xA1;
static const uintptr_t kPresentOperand = 0x01F206D4;

// ---------------------------------------------------------------------------
// Config / state
// ---------------------------------------------------------------------------
static uintptr_t g_delta = 0;
static int       g_targetFps = 120;
static int       g_menuFps = 120;
static int       g_toggleKey = VK_F9;
static int       g_presetKey = cfg::kPresetKey;
static bool      g_menuFollows = true;   // MenuFPS=0: menus use TargetFPS
static char      g_ini[MAX_PATH];
static int       g_logStats = 1;
static bool      g_hfrOn = true;
static char      g_dir[MAX_PATH];

extern "C" {
    float     g_minMult = 1.0f;     // read by the naked clamp hook
    float     g_multCap = 1.0f;     // per-frame fixes scale by min(mult, this): 1 = 60 fps and below as in the game, 2.01 with a target below 60
    uintptr_t g_clampResume = 0;
    uintptr_t g_fixedResume = 0;
    float     g_qteDecay = 0.01f;   // 0.01 per 60 fps frame, scaled by the frame multiplier (and ease)
    float     g_viewerStep = 0.0872665f;   // menu model viewer turn per frame: 5 degrees per original frame
    int32_t   g_p610Skips = 0;      // InstallCrashGuards: P610 objects skipped because their part was gone
    int32_t   g_padListFull = 0;    // padguard.inl: more than four game controllers
    int32_t   g_ticks60 = 1;        // whole 60 Hz ticks elapsed this frame (0/1 at 120 fps)
    int32_t   g_ticksDecay = 1;     // same, scaled by g_qteEase (mash-gauge decrement)
    int32_t   g_ticksSlow = 1;      // g_ticks60 above 60 fps, else 1 per frame as in vanilla (slow-mo counters)
    float     g_easeNow = 1.0f;     // g_qteEase while HFR is on, else 1
}
static float g_qteEase = 1.0f;      // [Fixes] QteEase / 100: fraction of the original gauge decay kept in HFR

// Precise frame delta for 0xE03970 (see VA_FRAME_DELTA). Falls back to the game's own float delta on the
// first call and for implausible values.
extern "C" {
    float     g_fdNow = 0.0f;
    uintptr_t g_frameDeltaResume = 0;
}
extern "C" double __cdecl PreciseFrameDelta(float nowMs, float lastMs)
{
    static LARGE_INTEGER freq = {}, last = {};
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    const double fallback = double(nowMs) - double(lastMs);
    if (!last.QuadPart) { last = c; return fallback; }
    const double ms = double(c.QuadPart - last.QuadPart) * 1000.0 / double(freq.QuadPart);
    last = c;
    if (!(ms > 0.0) || ms > 1000.0) return fallback;
    return ms;
}

// Replaces "FLD ST0; FSUB [ESI+0x80]". In: ST0 = now (float ms). Out: ST0 = delta, ST1 = now.
extern "C" __declspec(naked) void FrameDeltaHook()
{
    __asm {
        pushfd                                  // the caller tests flags (CMP at 0xE03994) after this
        pushad
        sub   esp, 8
        fst   dword ptr [esp]                   // nowMs
        fld   dword ptr [esi + 0x80]
        fstp  dword ptr [esp + 4]               // lastMs
        fstp  dword ptr [g_fdNow]               // FPU stack now empty, as the C ABI expects
        call  PreciseFrameDelta                 // ST0 = delta
        add   esp, 8
        fld   dword ptr [g_fdNow]               // ST0 = now, ST1 = delta
        fxch  st(1)                             // ST0 = delta, ST1 = now
        popad
        popfd
        jmp   dword ptr [g_frameDeltaResume]
    }
}

extern "C" {
    float     g_carrySlow = 0.024f;     // 0.024 * g_camScale: Armstrong's step in Blade Mode (VA_CARRY_SLOW)
    uintptr_t g_carryMoveResume = 0;
    float     g_camScale = 1.0f;        // min(mult, g_multCap) while HFR is on, else 1
    uintptr_t g_camPitchResume = 0, g_camYawResume = 0;
}
extern "C" __declspec(naked) void CamPitchHook()
{
    __asm {
        fmul  dword ptr [esp + 0x4C]
        fmul  dword ptr [g_camScale]
        fstp  dword ptr [esp]
        jmp   dword ptr [g_camPitchResume]
    }
}
extern "C" __declspec(naked) void CamYawHook()
{
    __asm {
        fmul  dword ptr [esp + 0x4C]
        fmul  dword ptr [g_camScale]
        fstp  dword ptr [esp]
        jmp   dword ptr [g_camYawResume]
    }
}

extern "C" { uintptr_t g_multPtr = 0; }   // the game's frame multiplier (relocated), or a fixed 1.0 with F9 off

// Called once per frame. The game computes the multiplier at the start of the next frame;
// using the latest value is accurate to within one frame.
static void UpdateCounterStep(float mult);   // framecounter.inl
static void UpdateCamEase();                 // camfollow.inl
static void UpdateTimeSteps();               // timesteps.inl
static void UpdateRushBlock();               // rushblock.inl
static void UpdateMoreTimers();              // moretimers.inl
static void UpdateMoreSteps();               // moresteps.inl
static void UpdateStepSpeed();               // stepspeed.inl
static void UpdateMoveSpeed();               // movespeed.inl
static void UpdateTurnSpeed();               // turnspeed.inl
static void UpdateGroundSnap();              // groundcontact.inl
static void UpdateFrameScalars()
{
    static double acc = 0.0, accDecay = 0.0, accSlow = 0.0;
    const float mult = *reinterpret_cast<float*>(0x01BE942C + g_delta);
    const float ease = g_hfrOn ? g_qteEase : 1.0f;
    g_easeNow = ease;
    // With a target below 60 the per-frame fixes also have to speed things up (mult 2 at 30 fps). Not in the
    // game's own 30 fps mode (menus, cutscenes): its per-frame values are made for 30.
    g_multCap = (g_hfrOn && g_targetFps < 60 && *reinterpret_cast<const int*>(VA_RATE_MODE + g_delta) != 1) ? 2.01f : 1.0f;
    const bool scale = g_hfrOn && mult > 0.0f && mult < g_multCap;
    g_camScale = scale ? mult : 1.0f;
    g_carrySlow = 0.024f * g_camScale;
    UpdateCamEase();
    // F9 off: every hook sees 1.0 and the counters step by 1 per frame, as in the game.
    static float one = 1.0f;
    const uintptr_t multAt = g_hfrOn ? 0x01BE942C + g_delta : reinterpret_cast<uintptr_t>(&one);
    if (g_multPtr) g_multPtr = multAt;
    const float stepMult = g_hfrOn ? mult : 1.0f;
    g_qteDecay = 0.01f * stepMult * ease;
    acc += stepMult;
    const int ticks = int(acc);
    acc -= ticks;
    g_ticks60 = ticks;
    accDecay += double(stepMult) * ease;
    const int decayTicks = int(accDecay);
    accDecay -= decayTicks;
    g_ticksDecay = decayTicks;
    // Slow-motion counters: whole 60 Hz ticks of the multiplier, but never more per frame than the game's own one (or two
    // below 60 fps). Its own sum: with the fps around 60 the multiplier crosses 1.0 often, and taking 1 on those frames
    // while the shared sum also counted them lost every other tick (timers ran up to twice as long).
    if (g_hfrOn && mult > 0.0f) {
        accSlow += mult < g_multCap ? mult : (g_multCap > 1.5f ? 2.0f : 1.0f);
        g_ticksSlow = int(accSlow);
        accSlow -= g_ticksSlow;
    } else { g_ticksSlow = 1; accSlow = 0.0; }
    UpdateCounterStep(mult);
    UpdateTimeSteps();   // after g_camScale and g_uiScale
    UpdateRushBlock();
    UpdateMoreTimers();   // after g_uiScale
    UpdateMoreSteps();
    UpdateStepSpeed();
    UpdateMoveSpeed();
    UpdateTurnSpeed();
    UpdateGroundSnap();
}

extern "C" {
    uintptr_t g_getRateAddr = 0;
    uintptr_t g_lerpWorldResume = 0, g_lerpPlayerResume = 0;
}

// Same contract as getRate (ECX = handle, result in ST0, EAX clobbered) but returns rate / mult.
extern "C" __declspec(naked) void GetRateNoMult()
{
    __asm {
        call  dword ptr [g_getRateAddr]
        mov   eax, dword ptr [g_multPtr]
        cmp   dword ptr [eax], 0        // multiplier not initialised yet (first frame): leave as is
        je    done
        fdiv  dword ptr [eax]
    done:
        ret
    }
}

// Replaces "FDIV dword [ESI+0x910]" (CALL + NOP): ST0 * mult / step, so only the slow-down is cancelled.
// Keeps every register and the flags; uses no extra x87 slot.
extern "C" __declspec(naked) void StepDivNoMult()
{
    __asm {
        pushfd
        push  eax
        mov   eax, dword ptr [g_multPtr]
        cmp   dword ptr [eax], 0        // multiplier not initialised yet: as the game
        je    plain
        fmul  dword ptr [eax]
    plain:
        fdiv  dword ptr [esi + 0x910]
        pop   eax
        popfd
        ret
    }
}

#include "slowramp.inl"

// Replaces "FMUL dword [ESI+0x338C]" (CALL + NOP). Scales the per-frame drain by min(mult, g_multCap):
// real-time above 60 fps and with a target below 60, otherwise unchanged.
extern "C" __declspec(naked) void BladeDrainHook()
{
    __asm {
        fmul    dword ptr [esi + 0x338C]
        push    eax
        mov     eax, dword ptr [g_multPtr]
        fld     dword ptr [eax]         // st0 = mult, st1 = drain
        fld     dword ptr [g_multCap]   // st0 = cap, st1 = mult
        fcomi   st, st(1)
        fcmovnb st, st(1)               // cap >= mult -> use mult
        fstp    st(1)                   // st0 = min(mult, cap), st1 = drain
        fmulp   st(1), st
        pop     eax
        ret
    }
}

extern "C" __declspec(naked) void CaveDec948()
{
    __asm {
        push  eax
        mov   eax, dword ptr [g_ticksDecay]
        sub   dword ptr [esi + 0x948], eax
        pop   eax
        ret
    }
}

extern "C" __declspec(naked) void CaveInc94C()
{
    __asm {
        push  eax
        mov   eax, dword ptr [g_ticks60]
        add   dword ptr [esi + 0x94C], eax
        pop   eax
        ret
    }
}

// Aspect-correct FOV. The engine keeps the vertical FOV, which is already right for wider screens
// (Hor+), but a taller screen such as 16:10 loses width (Hor-). For projections whose aspect is our
// patched one:
//  - world cameras: if aspect < 16:9, widen the vertical FOV so the horizontal FOV equals 16:9's;
//  - the 3D UI layer: its eye distance assumes a 1080-tall screen, so scale tan(fov/2) by H/1080.
extern "C" {
    uintptr_t g_projAddr = 0;
    float     g_fovAspect = 0.0f;   // patched camera aspect (0 = hook inactive)
    float     g_fovK = 1.0f;        // world cameras: (16/9) / aspect when narrower than 16:9, else 1
    float     g_fovKUi = 1.0f;      // 3D UI layer: height / 1080
    uintptr_t g_projUiRet[4] = {};  // relocated return addresses of the UI calls
}

extern "C" void __cdecl AdjustFov(float* fovAspect, uintptr_t ret)
{
    if (g_fovAspect == 0.0f || fabsf(fovAspect[1] - g_fovAspect) >= 1e-3f) return;
    float k = g_fovK;
    for (uintptr_t ui : g_projUiRet) if (ret == ui) k = g_fovKUi;
    if (k != 1.0f) fovAspect[0] = 2.0f * atanf(tanf(fovAspect[0] * 0.5f) * k);
}

// Replaces "CALL perspective"; on entry [ESP]=ret, [ESP+4]=out, [ESP+8]=fov, [ESP+12]=aspect.
extern "C" __declspec(naked) void FovStub()
{
    __asm {
        push  eax
        push  ecx
        push  edx
        mov   eax, dword ptr [esp + 12]   // return address (identifies the call site)
        push  eax
        lea   eax, [esp + 24]             // &fov
        push  eax
        call  AdjustFov
        add   esp, 8
        pop   edx
        pop   ecx
        pop   eax
        jmp   dword ptr [g_projAddr]
    }
}

extern "C" {
    uintptr_t g_tugPressResume = 0, g_tugDecayResume = 0;
}

extern "C" __declspec(naked) void TugPressHook()
{
    __asm {
        fmul  dword ptr [esi + 0x938]
        push  eax
        mov   eax, dword ptr [g_multPtr]
        cmp   dword ptr [eax], 0
        je    skip
        fdiv  dword ptr [eax]
    skip:
        pop   eax
        jmp   dword ptr [g_tugPressResume]
    }
}

// Sundowner's side counts the frames with a full gauge and needs more than 5. One press fills it for one frame, and the
// game adds the step of that frame, so at 240 fps it took 4 times the presses. FADD [ESI+0x910] -> FADD [ESI+0x910] / mult.
static const uintptr_t VA_TUG_FULL = 0x0058F859;
static const uint8_t   kTugFullOrig[] = { 0xD8, 0x86, 0x10, 0x09, 0x00, 0x00 };
extern "C" __declspec(naked) void TugFullHook()
{
    __asm {
        fld   dword ptr [esi + 0x910]
        push  eax
        mov   eax, dword ptr [g_multPtr]
        cmp   dword ptr [eax], 0
        je    skip
        fdiv  dword ptr [eax]
    skip:
        pop   eax
        faddp st(1), st
        ret
    }
}

extern "C" __declspec(naked) void TugDecayHook()
{
    __asm {
        fmul  dword ptr [esi + 0x93C]
        fmul  dword ptr [g_easeNow]
        jmp   dword ptr [g_tugDecayResume]
    }
}

static void ApplyMode()
{
    // HFR on : the variable path may go down to 60 / the fastest rate in use. The menus take this path too,
    //          so a target below MenuFPS must not raise the limit (they would run too fast).
    // HFR off: original game behaviour (60/30 fps, clamp 1.0).
    const int top = g_targetFps > g_menuFps ? g_targetFps : g_menuFps;
    g_minMult = g_hfrOn && top > 60 ? 60.0f / float(top) : 1.0f;
}

template <typename T> static T* At(uintptr_t va) { return reinterpret_cast<T*>(va + g_delta); }

// ---------------------------------------------------------------------------
// Logging
// ---------------------------------------------------------------------------
static SRWLOCK g_logLock = SRWLOCK_INIT;   // hooks run on several game threads

static void Log(const char* fmt, ...)
{
    AcquireSRWLockExclusive(&g_logLock);
    struct Unlock { ~Unlock() { ReleaseSRWLockExclusive(&g_logLock); } } unlock;
    char path[MAX_PATH];
    _snprintf_s(path, _TRUNCATE, "%s%s", g_dir, cfg::kLogName);
    FILE* f = nullptr;
    if (fopen_s(&f, path, "a") != 0 || !f) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(f, "[%02d:%02d:%02d.%03d] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
    fputc('\n', f);
    fclose(f);
}

// ---------------------------------------------------------------------------
// Patching helpers
// ---------------------------------------------------------------------------
static bool Matches(const char* name, uintptr_t va, const uint8_t* bytes, size_t n)
{
    const uint8_t* p = At<uint8_t>(va);
    if (memcmp(p, bytes, n) == 0) return true;
    char got[64] = {};
    for (size_t i = 0; i < n && i < 16; ++i) _snprintf_s(got + i * 3, sizeof got - i * 3, _TRUNCATE, "%02X ", p[i]);
    Log("Signature mismatch at %s (0x%08X): %s", name, (unsigned)(va + g_delta), got);
    return false;
}

static bool PresentMatches()
{
    const uint8_t* p = At<uint8_t>(VA_PRESENT);
    const uint32_t operand = *reinterpret_cast<const uint32_t*>(p + 1);
    if (p[0] == kPresentOpcode && operand == kPresentOperand + g_delta) return true;
    Log("Signature mismatch at Present (0x%08X): %02X %08X", (unsigned)(VA_PRESENT + g_delta), p[0], operand);
    return false;
}

static void WriteJmp(uintptr_t va, const void* target, size_t len)
{
    uint8_t* p = At<uint8_t>(va);
    DWORD old;
    VirtualProtect(p, len, PAGE_EXECUTE_READWRITE, &old);
    p[0] = 0xE9;
    *reinterpret_cast<int32_t*>(p + 1) =
        static_cast<int32_t>(reinterpret_cast<uintptr_t>(target) - (reinterpret_cast<uintptr_t>(p) + 5));
    for (size_t i = 5; i < len; ++i) p[i] = 0x90;
    VirtualProtect(p, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, len);
}

static void WriteBytes(uintptr_t va, const void* data, size_t len)
{
    uint8_t* p = At<uint8_t>(va);
    DWORD old;
    VirtualProtect(p, len, PAGE_EXECUTE_READWRITE, &old);
    memcpy(p, data, len);
    VirtualProtect(p, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, len);
}

// ---------------------------------------------------------------------------
// Display: render the in-game "1920x1080" option at Width x Height (16:10, ultrawide, ...) without
// letterboxing. Independent of the frame-rate patches; all-or-nothing on its own signatures.
// ---------------------------------------------------------------------------
// At startup the game takes the first of its six sizes that the screen lists as a mode and that is not wider
// than the desktop. A supersampled or otherwise unlisted Width x Height fails that and the game silently
// renders at 1366x768 or less. The hook accepts our size (entry 0); the back buffer stays at desktop size.
static const uintptr_t VA_MODE_PICK = 0x00F9B776, VA_MODE_PICK_FOUND = 0x00F9B7DC;
static const uintptr_t VA_MODE_FLAGS = 0x01F20668;   // int available[6], int refresh[6]
static int g_screenHz = 60;
static bool g_displayOn = false;   // our render size is active
static int  g_renderW = 0, g_renderH = 0;
extern "C" { uintptr_t g_modeFound = 0; }

extern "C" void __cdecl ModePick(float* refresh)
{
    int* flags = At<int>(VA_MODE_FLAGS);
    if (flags[0]) return;
    flags[0] = 1;
    flags[6] = g_screenHz;
    *refresh = float(g_screenHz);
    Log("Display: the screen does not list this size; using it as the internal resolution anyway.");
}

extern "C" __declspec(naked) void ModePickHook()   // ECX = 0, EDX = &entry0.refresh
{
    __asm {
        pushad
        push  edx
        call  ModePick
        add   esp, 4
        popad
        jmp   dword ptr [g_modeFound]
    }
}

static void InstallModePick()
{
    const uint8_t* p = At<uint8_t>(VA_MODE_PICK);   // CMP [ECX*4 + flags], EBX; JE next
    if (p[0] != 0x39 || p[1] != 0x1C || p[2] != 0x8D || p[7] != 0x74 || p[8] != 0x4F ||
        *reinterpret_cast<const uint32_t*>(p + 3) != uint32_t(VA_MODE_FLAGS + g_delta)) {
        Log("Display: mode selection not recognised; sizes the screen does not list will not work.");
        return;
    }
    DEVMODEA dm = {};
    dm.dmSize = sizeof dm;
    if (EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1) g_screenHz = int(dm.dmDisplayFrequency);
    g_modeFound = VA_MODE_PICK_FOUND + g_delta;
    WriteJmp(VA_MODE_PICK, &ModePickHook, 7);
}

static void InstallDisplay(const char* ini)
{
    // [Display] Width/Height; older configs only have Height1920 (width 1920).
    const int legacyH = GetPrivateProfileIntA("Display", "Height1920", 0, ini);
    int height = GetPrivateProfileIntA("Display", "Height", legacyH, ini);
    int width = GetPrivateProfileIntA("Display", "Width", 1920, ini);
    if (width <= 0) width = 1920;   // the shipped ini has Width=0 next to Height=-1; a Height set by hand means 1920 wide
    if (height < 0) {   // auto: render the "1920x1080" option at the primary screen's resolution
        DEVMODEA dm = {};
        dm.dmSize = sizeof dm;
        if (!EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &dm)) { Log("Display: auto, screen size unknown; unchanged."); return; }
        width = int(dm.dmPelsWidth);
        height = int(dm.dmPelsHeight);
        if (width == 1920 && height == 1080) { Log("Display: auto, the screen is 1920x1080; unchanged."); return; }
        Log("Display: auto, using the screen's %dx%d.", width, height);
    }
    if (height == 0) { Log("Display: unchanged (Height=0)."); return; }
    if (height < 720 || height > 4320 || width < 1280 || width > 7680) {
        Log("Display: %dx%d out of range, ignored.", width, height);
        return;
    }

    bool ok = Matches("ResTableH", VA_RES_TABLE_H, kResTableHOrig, sizeof kResTableHOrig);
    ok &= Matches("ResIdx5H", VA_RES_IDX5_H, kResIdx5Orig, sizeof kResIdx5Orig);
    ok &= Matches("ResTableW", VA_RES_TABLE_W, kResTableWOrig, sizeof kResTableWOrig);
    ok &= Matches("ResIdx5W", VA_RES_IDX5_W, kResIdx5WOrig, sizeof kResIdx5WOrig);
    ok &= Matches("CamAspect", VA_CAM_ASPECT, kCamAspectOrig, sizeof kCamAspectOrig);
    for (size_t i = 0; i < _countof(VA_LETTERBOX); ++i)
        ok &= Matches("Letterbox", VA_LETTERBOX[i], kLetterboxOrig[i], 2);
    if (!ok) { Log("Display: signatures do not match. No display patches applied."); return; }

    const float heightF = float(height), widthF = float(width);
    const float aspect = widthF / heightF;
    uint8_t movEax[5] = { 0xB8 }, movEaxW[5] = { 0xB8 };
    *reinterpret_cast<int32_t*>(movEax + 1) = height;
    *reinterpret_cast<int32_t*>(movEaxW + 1) = width;

    WriteBytes(VA_RES_TABLE_H, &heightF, sizeof heightF);
    WriteBytes(VA_RES_IDX5_H, movEax, sizeof movEax);
    WriteBytes(VA_RES_TABLE_W, &widthF, sizeof widthF);
    WriteBytes(VA_RES_IDX5_W, movEaxW, sizeof movEaxW);
    WriteBytes(VA_CAM_ASPECT, &aspect, sizeof aspect);
    for (size_t i = 0; i < _countof(VA_LETTERBOX); ++i)
        WriteBytes(VA_LETTERBOX[i], kXorEaxEax, sizeof kXorEaxEax);
    Log("Display: 1920x1080 option -> %dx%d, camera aspect %.4f, letterbox off.", width, height, aspect);
    InstallModePick();
    g_displayOn = true;
    g_renderW = width; g_renderH = height;
    if (GetPrivateProfileIntA("Display", "VertPlusFov", 1, ini)) {
        g_fovAspect = aspect;
        g_fovK = aspect < 16.0f / 9.0f ? (16.0f / 9.0f) / aspect : 1.0f;
        g_fovKUi = heightF / 1080.0f;
    }
}

// ---------------------------------------------------------------------------
// Fullscreen refresh rate. The game keeps two D3DPRESENT_PARAMETERS: windowed (0x1F20620) presents with
// D3DPRESENT_INTERVAL_IMMEDIATE, fullscreen (0x1F205E8) with FullScreen_RefreshRateInHz = 60 and
// D3DPRESENT_INTERVAL_ONE. Both CreateDevice and Reset read them as they are, so in fullscreen the screen
// is switched to 60 Hz (or DXVK caps presents to the requested 60 Hz) and vsync holds the game at 60 fps
// whatever TargetFPS is. The fullscreen back buffer is always the desktop size, so the desktop's own
// refresh rate is a valid mode for it.
// ---------------------------------------------------------------------------
static const uintptr_t VA_FS_REFRESH_INIT  = 0x00F982C8; // MOV [pp.FullScreen_RefreshRateInHz], 60
static const uintptr_t VA_FS_INTERVAL_INIT = 0x00F982D2; // MOV [pp.PresentationInterval], 1
static const uintptr_t VA_FS_REFRESH_PICK1 = 0x00F9B7C5; // MOV [pp.FullScreen_RefreshRateInHz], EAX (mode table)
static const uintptr_t VA_FS_REFRESH_PICK2 = 0x00F9B876; // MOV [pp.FullScreen_RefreshRateInHz], ECX (mode table)
static const uintptr_t VA_FS_PARAMS        = 0x01F205E8; // fullscreen D3DPRESENT_PARAMETERS

// The back buffer is the size Windows reports to the game, which display scaling can make smaller than the
// real mode. A size and rate the screen does not have would stop the game from starting.
static bool ScreenHasMode(const DEVMODEA& current)
{
    const DWORD w = DWORD(GetSystemMetrics(SM_CXSCREEN)), h = DWORD(GetSystemMetrics(SM_CYSCREEN));
    if (current.dmPelsWidth == w && current.dmPelsHeight == h) return true;
    DEVMODEA dm = {};
    dm.dmSize = sizeof dm;
    for (DWORD i = 0; EnumDisplaySettingsA(nullptr, i, &dm); ++i)
        if (dm.dmPelsWidth == w && dm.dmPelsHeight == h && dm.dmDisplayFrequency == current.dmDisplayFrequency) return true;
    return false;
}

static void InstallFullscreenRate(const char* ini)
{
    const uint32_t refreshVa = uint32_t(VA_FS_PARAMS + 0x30 + g_delta), intervalVa = uint32_t(VA_FS_PARAMS + 0x34 + g_delta);
    uint8_t refreshInit[10] = { 0xC7, 0x05 }, intervalInit[10] = { 0xC7, 0x05 };
    uint8_t pick1[5] = { 0xA3 }, pick2[6] = { 0x89, 0x0D };
    memcpy(refreshInit + 2, &refreshVa, 4);
    refreshInit[6] = 60;
    memcpy(intervalInit + 2, &intervalVa, 4);
    intervalInit[6] = 1;
    memcpy(pick1 + 1, &refreshVa, 4);
    memcpy(pick2 + 2, &refreshVa, 4);
    bool ok = Matches("FsRefreshInit", VA_FS_REFRESH_INIT, refreshInit, sizeof refreshInit);
    ok &= Matches("FsIntervalInit", VA_FS_INTERVAL_INIT, intervalInit, sizeof intervalInit);
    ok &= Matches("FsRefreshPick1", VA_FS_REFRESH_PICK1, pick1, sizeof pick1);
    ok &= Matches("FsRefreshPick2", VA_FS_REFRESH_PICK2, pick2, sizeof pick2);
    if (!ok) { Log("Fullscreen: signatures do not match; fullscreen stays at 60 Hz with vsync."); return; }

    DEVMODEA dm = {};
    dm.dmSize = sizeof dm;
    if (!EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &dm) || dm.dmDisplayFrequency <= 1) {
        Log("Fullscreen: screen refresh rate unknown; fullscreen stays at 60 Hz with vsync.");
        return;
    }
    const uint32_t hz = dm.dmDisplayFrequency;
    const bool vsync = GetPrivateProfileIntA("Display", "FullscreenVSync", cfg::kFullscreenVSync, ini) != 0;
    const uint32_t interval = vsync ? 1u : 0x80000000u;   // D3DPRESENT_INTERVAL_ONE / _IMMEDIATE
    uint32_t* pp = At<uint32_t>(VA_FS_PARAMS);
    memcpy(intervalInit + 6, &interval, 4);
    WriteBytes(VA_FS_INTERVAL_INIT, intervalInit, sizeof intervalInit);
    if (!ScreenHasMode(dm)) {
        if (pp[12]) pp[13] = interval;
        Log("Fullscreen: the screen does not list the game's size at %u Hz; refresh rate unchanged, vsync %s.", hz, vsync ? "on" : "off");
        return;
    }
    memcpy(refreshInit + 6, &hz, 4);
    WriteBytes(VA_FS_REFRESH_INIT, refreshInit, sizeof refreshInit);
    memset(pick1, 0x90, sizeof pick1);
    memset(pick2, 0x90, sizeof pick2);
    WriteBytes(VA_FS_REFRESH_PICK1, pick1, sizeof pick1);
    WriteBytes(VA_FS_REFRESH_PICK2, pick2, sizeof pick2);
    // The struct may already be filled if this runs late; set it too.
    if (pp[12]) { pp[12] = hz; pp[13] = interval; }
    Log("Fullscreen: %u Hz, %s.", hz, vsync ? "vsync on (frame rate capped at the refresh rate)" : "vsync off (the frame limiter paces, as in windowed mode)");
}

// ---------------------------------------------------------------------------
// Hook 1: frame-multiplier lower clamp (1.0 -> 60 / TargetFPS)
// Replaces "FLD1; FCOM [ESI+0x7C]" with "FLD [g_minMult]; FCOM [ESI+0x7C]".
// Stack depth and flags are identical, so the original compare/branch logic continues unchanged.
// ---------------------------------------------------------------------------
extern "C" __declspec(naked) void ClampHook()
{
    __asm {
        fld   dword ptr [g_minMult]
        fcom  dword ptr [esi + 0x7C]
        jmp   dword ptr [g_clampResume]
    }
}

// ---------------------------------------------------------------------------
// Hook 1b: fixed-multiplier path (variable timing disabled, game runs its 30 fps mode)
// Original: FSTP ST0; FSTP ST1; FLD [ESP+0x10] (the constant 1.0 passed by the main loop)
// New:      the real frame time [ESI+0x8C] in 30 fps frames instead of the constant, so these scenes keep
//           their speed at any rate, also when something outside the mod (SteamOS, a driver) limits it.
// ---------------------------------------------------------------------------
extern "C" volatile int32_t g_fixedPathUsed;   // framecounter.inl: this frame used the fixed (30 Hz) path
extern "C" float __cdecl FixedStep(float frameMs)
{
    g_fixedPathUsed = 1;
    if (!g_hfrOn) return 1.0f;
    const float step = frameMs * 0.03f;              // 33.3 ms = 1.0
    const float least = 30.0f / float(cfg::kMaxFps); // never 0: the game divides by the multiplier
    return step >= 1.0f ? 1.0f : step > least ? step : least;
}

extern "C" __declspec(naked) void FixedHook()
{
    __asm {
        fstp  st(0)
        fstp  st(1)                             // ST0 = now
        pushad
        push  dword ptr [esi + 0x8C]
        call  FixedStep                         // ST0 = step, ST1 = now
        add   esp, 4
        popad
        jmp   dword ptr [g_fixedResume]
    }
}

// ---------------------------------------------------------------------------
// Hook 2: frame limiter replacement
// Same contract as the original: present, then wait for the frame budget.
// Uses QPC with absolute deadlines (no drift) and spins for the final ~1.5 ms.
// ---------------------------------------------------------------------------
typedef int (__cdecl* PresentFn)();
static PresentFn g_present = nullptr;

// The original limiter calls Present with CALL 0xF97F90 at 0xF9807A. Other mods hook that call (Frouk's Mod Loader
// draws its ImGui menu there and creates its ImGui context on the first call; without it its input code asserts,
// GitHub issue 5). Our hook replaces the whole limiter, so call through that CALL's current target, read every frame
// because .asi plugins hook it after our DllMain.
static const uintptr_t VA_LIMITER_PRESENT_CALL = 0x00F9807A;

static PresentFn PresentTarget()
{
    const uint8_t* p = At<uint8_t>(VA_LIMITER_PRESENT_CALL);
    if (p[0] != 0xE8) return g_present;
    int32_t rel;
    memcpy(&rel, p + 1, sizeof rel);
    const PresentFn f = reinterpret_cast<PresentFn>(reinterpret_cast<uintptr_t>(p) + 5 + rel);
    static PresentFn logged = nullptr;
    if (f != g_present && f != logged) {
        logged = f;
        HMODULE mod = nullptr;
        char name[MAX_PATH] = "?";
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCSTR>(f), &mod) && mod) {
            char path[MAX_PATH];
            if (GetModuleFileNameA(mod, path, MAX_PATH)) {
                const char* s = strrchr(path, '\\');
                lstrcpynA(name, s ? s + 1 : path, MAX_PATH);
            }
        }
        Log("Present: another mod (%s) hooks the game's present call; calling through it.", name);
    }
    return f;
}
static LARGE_INTEGER g_freq;
static int64_t g_deadline = 0;

static int64_t Now() { LARGE_INTEGER c; QueryPerformanceCounter(&c); return c.QuadPart; }

static void Pace(int fps)
{
    const int64_t period = g_freq.QuadPart / fps;
    int64_t now = Now();
    if (g_deadline == 0 || now - g_deadline > period) {
        // first frame, or we fell behind by more than a frame: resync instead of bursting
        g_deadline = now + period;
        return;
    }
    // Sleep(1) can overshoot by ~1 ms, so only sleep while more than 2 ms remain, then spin.
    // At 240-360 fps (2.8-4.2 ms frames) this is mostly spinning.
    const int64_t spinWindow = g_freq.QuadPart * 2 / 1000;   // 2 ms
    while (g_deadline - now > spinWindow) {
        Sleep(1);                                            // game already called timeBeginPeriod(1)
        now = Now();
    }
    while (Now() < g_deadline) _mm_pause();
    g_deadline += period;
}

// Frame times, from the moment each frame is handed to Present (when it reaches the screen is not known).
static const int kStatFrames = 600;
static float g_ftMs[kStatFrames], g_workMs[kStatFrames];   // present to present; end of the wait to present
static int   g_ftCount = 0, g_ftLate = 0;
static int64_t g_paceEnd = 0;   // when the last wait ended
static int   g_paceFps = 0;     // the rate it waited for
// LogStats=2: separate counts for QTEs (a prompt is on screen) and slow motion (Blade Mode, hit-stop).
static int   g_statScene = 0;   // 0 = play, 1 = slow motion, 2 = QTE
static int   StatScene();       // below, after the code it asks
static int   KeptPieces();
static void  LogCounterSites();  // framecounter.inl
static void  LogLumaStats();

static void FrameTimeSample(int64_t now)   // just before Present
{
    static int64_t last = 0;
    if (g_logStats && last && g_paceEnd && g_paceFps && g_ftCount < kStatFrames) {
        const double toMs = 1000.0 / double(g_freq.QuadPart);
        const float ms = float(double(now - last) * toMs);
        g_ftMs[g_ftCount] = ms;
        g_workMs[g_ftCount] = float(double(now - g_paceEnd) * toMs);
        if (ms > 1250.0f / float(g_paceFps)) ++g_ftLate;
        ++g_ftCount;
    }
    last = now;
}

static int CompareFloat(const void* a, const void* b)
{
    const float x = *static_cast<const float*>(a), y = *static_cast<const float*>(b);
    return x < y ? -1 : x > y ? 1 : 0;
}

static void LogDice();   // moresteps.inl
static void LogFrameTimes()
{
    const int n = g_ftCount;
    if (n >= (g_logStats >= 2 ? 20 : 100)) {
        double sum = 0;
        for (int i = 0; i < n; ++i) sum += g_ftMs[i];
        qsort(g_ftMs, n, sizeof g_ftMs[0], CompareFloat);
        qsort(g_workMs, n, sizeof g_workMs[0], CompareFloat);
        const int hi = n * 99 / 100;
        Log("frame times: target %.1f ms, avg %.1f, 1%% low %.1f, 1%% high %.1f, worst %.1f, late %d of %d; work median %.1f, 1%% high %.1f ms",
            1000.0f / float(g_paceFps), sum / n, g_ftMs[n / 100], g_ftMs[hi], g_ftMs[n - 1], g_ftLate, n, g_workMs[n / 2], g_workMs[hi]);
        if (g_logStats >= 2) {
            static const char* const kScene[] = { "play", "slow motion", "QTE" };
            Log("  that was: %s, %.1f fps, %d kept pieces", kScene[g_statScene], 1000.0 * n / sum, KeptPieces());
            LogLumaStats();
        }
    }
    g_ftCount = g_ftLate = 0;
}

static void Stats()
{
    static int frames = 0;
    static int64_t windowStart = 0;
    if (!g_logStats) return;
    int64_t now = Now();
    if (windowStart == 0) windowStart = now;
    if (++frames < kStatFrames) return;
    double secs = double(now - windowStart) / double(g_freq.QuadPart);
    Log("fps=%.1f hfr=%d mode=%d mult=%.3f scale=%.5f minMult=%.3f",
        frames / secs, g_hfrOn, *At<int>(VA_RATE_MODE), *At<float>(VA_FRAME_MULT), *At<float>(VA_MULT_SCALE), g_minMult);
    LogFrameTimes();
    LogDice();
    frames = 0;
    windowStart = now;
}

// Diagnostic ([General] LogInput=1): once per second while buttons are pressed, compares the
// game's pad-0 trigger (rising-edge) bits with rising edges computed here from the hold mask.
// If both match the presses made, the input layer is not losing presses.
static int g_logInput = 0;
static void TraceInput()
{
    static uint32_t lastHold = 0;
    static int trig = 0, edges = 0, frames = 0;
    static int64_t windowStart = 0;
    if (!g_logInput) return;
    const uint32_t hold = *At<uint32_t>(0x01B7B910), trigger = *At<uint32_t>(0x01B7B914);
    trig += __popcnt(trigger);
    edges += __popcnt(hold & ~lastHold);
    lastHold = hold;
    ++frames;
    const int64_t now = Now();
    if (windowStart == 0) windowStart = now;
    if (now - windowStart < g_freq.QuadPart) return;
    if (trig || edges) Log("input: %d frames, game triggers=%d, own edges=%d, hold=%08X", frames, trig, edges, hold);
    trig = edges = frames = 0;
    windowStart = now;
}

// Logs whenever the game's timing state changes, to identify menus / QTEs / cutscenes.
static void TraceState()
{
    static int lastMsaa = -1;   // the game's MSAA sample count (0x1f20708, set by 0xf9bc30), so fps logs can be told apart
    const int msaa = *At<int>(0x01F20708);
    if (msaa != lastMsaa) { lastMsaa = msaa; Log("MSAA: %dx", msaa); }
    static uint32_t last = 0xFFFFFFFF;
    const uint32_t f060 = *At<uint32_t>(VA_FLAGS_060), f064 = *At<uint32_t>(VA_FLAGS_064), f084 = *At<uint32_t>(VA_FLAGS_084);
    const bool fixed = (f064 & 0x4000) && (f060 & 0x40000000);
    const uint32_t key = (uint32_t)*At<int>(VA_RATE_MODE) | (fixed ? 2u : 0u) | ((f084 & 0x200000) ? 4u : 0u);
    if (key == last) return;
    last = key;
    Log("state: mode=%d timing=%s f060=%08X f064=%08X f084=%08X",
        *At<int>(VA_RATE_MODE), fixed ? "fixed" : "variable", f060, f064, f084);
}

static void PollToggle()
{
    static bool wasDown = false;
    if (!g_toggleKey) return;
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    const bool down = pid == GetCurrentProcessId() && (GetAsyncKeyState(g_toggleKey) & 0x8000);
    if (down && !wasDown) {
        g_hfrOn = !g_hfrOn;
        ApplyMode();
        Log("toggle: HFR %s", g_hfrOn ? "ON" : "OFF (original 60/30 fps)");
    }
    wasDown = down;
}

// PresetKey (default F8): cycle TargetFPS through cfg::kPresets and save it to the ini.
static void PollPreset()
{
    static bool wasDown = false;
    if (!g_presetKey) return;
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    const bool down = pid == GetCurrentProcessId() && (GetAsyncKeyState(g_presetKey) & 0x8000);
    if (down && !wasDown) {
        g_targetFps = cfg::NextPreset(g_targetFps);
        if (g_menuFollows) g_menuFps = g_targetFps;
        ApplyMode();
        char v[16];
        _snprintf_s(v, _TRUNCATE, "%d", g_targetFps);
        WritePrivateProfileStringA("General", "TargetFPS", v, g_ini);
        MessageBeep(MB_OK);
        Log("fps preset -> %d (menus %d, minMult %.3f)", g_targetFps, g_menuFps, g_minMult);
    }
    wasDown = down;
}

static void PhotoTick(float dt);   // photomode.inl
static void PhotoDraw();           // photomode.inl
static void WeaponSwitchTick();    // weaponswitch.inl
static void UiDiagTick();          // uidiag.inl
static void PrimTick();            // primheap.inl
static void LockOnTick();          // lockon.inl
static void CheatTick();           // cheats.inl
static void TracePads();           // after the .inl includes
static void PadInputTick();        // padinput.inl
static bool PadNativeActive();

// Title screen ("press start"): its alpha movie (movie_ui/Title_Alpha.usm, Raiden's eye glow) only plays
// correctly at the original frame rate. cTitleStart's update (vtable slot 5) marks the frame unless its
// state [+0x38] is 5 (main menu; 3 = "press start", 4/6 = fades); while marked, the limiter runs at
// TitleFPS (0 = off by default; 30 = as in the original game).
static const uintptr_t VA_TITLE_START_UPDATE_SLOT = 0x01656CA0;   // cTitleStart vtable +0x14
static const uintptr_t VA_TITLE_START_UPDATE      = 0x009A7220;
extern "C" {
    uint32_t          g_frameNo = 0;
    volatile uint32_t g_titleFrame = 0x80000000u;
    uintptr_t         g_titleOrig = 0;
}
static int g_titleFps = 30;

extern "C" __declspec(naked) void TitleStartHook()
{
    __asm {
        cmp   dword ptr [ecx + 0x38], 5       // state 5 = main menu: keep MenuFPS there
        je    orig
        mov   eax, dword ptr [g_frameNo]
        mov   dword ptr [g_titleFrame], eax
    orig:
        jmp   dword ptr [g_titleOrig]
    }
}

static void InstallTitleFps(const char* ini)
{
    g_titleFps = GetPrivateProfileIntA("General", "TitleFPS", 0, ini);
    if (g_titleFps <= 0) { Log("Title screen: TitleFPS=0, title runs at MenuFPS."); return; }
    if (g_titleFps < 30) g_titleFps = 30;
    if (g_titleFps > cfg::kMaxFps) g_titleFps = cfg::kMaxFps;
    uint32_t* slot = At<uint32_t>(VA_TITLE_START_UPDATE_SLOT);
    if (*slot != uint32_t(VA_TITLE_START_UPDATE + g_delta)) {
        Log("Title screen: cTitleStart vtable slot mismatch (0x%08X), TitleFPS not applied.", *slot);
        g_titleFps = 0;
        return;
    }
    g_titleOrig = VA_TITLE_START_UPDATE + g_delta;
    const uint32_t hook = uint32_t(reinterpret_cast<uintptr_t>(&TitleStartHook));
    WriteBytes(VA_TITLE_START_UPDATE_SLOT, &hook, sizeof hook);
    Log("Title screen: runs at %d fps (TitleFPS).", g_titleFps);
}

// Menu auto-repeat: the input devices count frames while a button or stick direction is held
// (pad 0xddaac0, keyboard 0xdda1xx), against a delay [0x1dd05bc] and an interval [0x1dd05b8]. Above
// the original rate a short tap outlasts the delay and one press moves 2-3 steps. The counters now
// advance only on the original-rate tick: 30 Hz in the 30 fps (menu) mode, else 60 Hz.
static const uintptr_t VA_REPEAT_PAD     = 0x00DDAE35;   // INC [ECX+0x2C]; MOV EAX,[ECX+0x2C]
static const uintptr_t VA_REPEAT_PAD_SKIP = 0x00DDAE5B;  // epilogue (repeat mask stays = trigger)
static const uintptr_t VA_REPEAT_KB      = 0x00DDA23F;   // INC [EAX+0x2C]; MOV ECX,[EAX+0x2C]
static const uintptr_t VA_REPEAT_KB_SKIP = 0x00DDA267;   // POP EDI; POP ESI; RET (EBX not pushed yet)
// The DirectInput keyboard (0xdda710 builds the key mask, 0xdda500 the trigger/repeat masks) has its own
// counter [EAX+0x78] against a delay [0x18cd830] = 10 and an interval [0x18cd834] = 3 frames.
static const uintptr_t VA_REPEAT_DIKB      = 0x00DDA5FB;   // INC [EAX+0x78]; MOV ECX,[EAX+0x78]
static const uintptr_t VA_REPEAT_DIKB_SKIP = 0x00DDA63F;   // POP EDI; POP ESI; POP EBX; RET (repeat = trigger)
static const uint8_t kRepeatDiKbOrig[] = { 0xFF, 0x40, 0x78, 0x8B, 0x48, 0x78 };
static const uint8_t kRepeatPadOrig[] = { 0xFF, 0x41, 0x2C, 0x8B, 0x41, 0x2C };
static const uint8_t kRepeatKbOrig[]  = { 0xFF, 0x40, 0x2C, 0x8B, 0x48, 0x2C };
extern "C" {
    volatile LONG g_repeatTick = 1;
    uintptr_t g_repPadCont = 0, g_repPadSkip = 0, g_repKbCont = 0, g_repKbSkip = 0;
    uintptr_t g_repDiKbCont = 0, g_repDiKbSkip = 0;
}
extern "C" __declspec(naked) void RepeatDiKbHook()
{
    __asm {
        cmp   dword ptr [g_repeatTick], 0
        je    skip
        inc   dword ptr [eax + 0x78]
        mov   ecx, dword ptr [eax + 0x78]
        jmp   dword ptr [g_repDiKbCont]
    skip:
        jmp   dword ptr [g_repDiKbSkip]
    }
}
extern "C" __declspec(naked) void RepeatPadHook()
{
    __asm {
        cmp   dword ptr [g_repeatTick], 0
        je    skip
        inc   dword ptr [ecx + 0x2C]
        mov   eax, dword ptr [ecx + 0x2C]
        jmp   dword ptr [g_repPadCont]
    skip:
        jmp   dword ptr [g_repPadSkip]
    }
}
extern "C" __declspec(naked) void RepeatKbHook()
{
    __asm {
        cmp   dword ptr [g_repeatTick], 0
        je    skip
        inc   dword ptr [eax + 0x2C]
        mov   ecx, dword ptr [eax + 0x2C]
        jmp   dword ptr [g_repKbCont]
    skip:
        jmp   dword ptr [g_repKbSkip]
    }
}
// Some menus repeat a held direction on their own: 0xca8620(count, limit) counts 10 or
// 20 calls, one per frame. These two calls count original-rate ticks as well.
static const uintptr_t VA_MENU_COUNT = 0x00CA8620;                          // cdecl (int* count, int limit)
static const uintptr_t VA_MENU_HOLD[2] = { 0x0099495C, 0x009BCAB2 };        // CALL 0xca8620
static const uint8_t kMenuHoldOrig[2][5] = { { 0xE8, 0xBF, 0x3C, 0x31, 0x00 }, { 0xE8, 0x69, 0xBB, 0x2E, 0x00 } };
static int __cdecl MenuHoldCount(int* count, int limit)
{
    if (!g_repeatTick) return 0;
    if (++*count > limit) { *count = 0; return 1; }   // the game's 0x00CA8620, done here: the frame counter hook must not count it again
    return 0;
}
static void WriteCall(uintptr_t va, const void* target, size_t len);
static void UpdateRepeatTick(bool mode30)
{
    static int64_t last = 0;
    static double acc = 0;
    const int64_t now = Now();
    const double dt = last ? double(now - last) / double(g_freq.QuadPart) : 0.0;
    last = now;
    if (!g_hfrOn) { g_repeatTick = 1; acc = 0; return; }
    const double period = mode30 ? 1.0 / 30.0 : 1.0 / 60.0;
    acc += dt;
    if (acc >= period) {
        g_repeatTick = 1;
        acc -= period;
        if (acc > period) acc = period;   // below the original rate: one tick per frame, as in vanilla
    } else g_repeatTick = 0;
}
static void InstallInputRepeat()
{
    if (!Matches("RepeatPad", VA_REPEAT_PAD, kRepeatPadOrig, sizeof kRepeatPadOrig) ||
        !Matches("RepeatKb", VA_REPEAT_KB, kRepeatKbOrig, sizeof kRepeatKbOrig)) {
        Log("Input repeat: signatures do not match. Not applied.");
        return;
    }
    g_repPadCont = VA_REPEAT_PAD + g_delta + sizeof kRepeatPadOrig;
    g_repPadSkip = VA_REPEAT_PAD_SKIP + g_delta;
    g_repKbCont  = VA_REPEAT_KB + g_delta + sizeof kRepeatKbOrig;
    g_repKbSkip  = VA_REPEAT_KB_SKIP + g_delta;
    WriteJmp(VA_REPEAT_PAD, &RepeatPadHook, sizeof kRepeatPadOrig);
    WriteJmp(VA_REPEAT_KB, &RepeatKbHook, sizeof kRepeatKbOrig);
    if (Matches("RepeatDiKb", VA_REPEAT_DIKB, kRepeatDiKbOrig, sizeof kRepeatDiKbOrig)) {
        g_repDiKbCont = VA_REPEAT_DIKB + g_delta + sizeof kRepeatDiKbOrig;
        g_repDiKbSkip = VA_REPEAT_DIKB_SKIP + g_delta;
        WriteJmp(VA_REPEAT_DIKB, &RepeatDiKbHook, sizeof kRepeatDiKbOrig);
    } else Log("Input repeat: keyboard repeat not recognised; held keys repeat faster above the original rate.");
    Log("Input repeat: menu auto-repeat runs at the original rate.");
    if (!Matches("MenuHold0", VA_MENU_HOLD[0], kMenuHoldOrig[0], 5) ||
        !Matches("MenuHold1", VA_MENU_HOLD[1], kMenuHoldOrig[1], 5)) {
        Log("Menu hold: signatures do not match. Not applied.");
        return;
    }
    for (uintptr_t va : VA_MENU_HOLD) WriteCall(va, &MenuHoldCount, 5);
}

// Once per frame on the main thread: from LimiterHook, or with HighFrameRate=0 from PadPollHook (padinput.inl).
static bool g_limiterOn = false;
static void FrameTicks()
{
    WeaponSwitchTick();
    CheatTick();
    TracePads();
    PadInputTick();
    // InstallCrashGuards: say when the guard caught something (it would have been a crash)
    static int32_t seen = 0;
    if (g_p610Skips != seen) { seen = g_p610Skips; Log("Crash guard: P610 object without parts skipped (%d so far).", seen); }
    static bool told = false;
    if (g_padListFull && !told) { told = true; Log("Crash guard: Windows lists more than four game controllers; the game got the first four."); }
}

extern "C" void __cdecl LimiterHook()
{
    ++g_frameNo;
    PhotoDraw();   // photo-mode menu into the back buffer, before the frame is shown
    FrameTimeSample(Now());
    PresentTarget()();
    PollToggle();
    PollPreset();
    {   // photo mode input/state, with real-time dt
        static int64_t last = 0;
        const int64_t now = Now();
        const float dt = last ? float(double(now - last) / double(g_freq.QuadPart)) : 0.0f;
        last = now;
        PhotoTick(dt);
    }
    FrameTicks();
    TraceState();
    TraceInput();
    UiDiagTick();
    PrimTick();
    LockOnTick();
    UpdateFrameScalars();
    const bool mode30 = *At<int>(VA_RATE_MODE) == 1;
    UpdateRepeatTick(mode30);
    int fps = g_hfrOn ? (mode30 ? g_menuFps : g_targetFps) : (mode30 ? 30 : 60);
    {   // title screen at TitleFPS
        static bool wasTitle = false;
        const bool title = g_hfrOn && g_titleFps > 0 && (g_frameNo - g_titleFrame) < 4;
        if (title) fps = mode30 ? g_titleFps : (g_titleFps < 60 ? 60 : g_titleFps);
        if (title != wasTitle) {
            Log("Title screen %s (%d fps).", title ? "entered" : "left", fps);
            wasTitle = title;
        }
    }
    if (g_paceFps && g_paceFps != fps) LogFrameTimes();   // the rate changed (menu, movie, F8): start a new count
    if (g_logStats >= 2) {
        const int scene = StatScene();
        if (scene != g_statScene) { LogFrameTimes(); g_statScene = scene; }
    }
    LogCounterSites();
    Pace(fps);
    g_paceFps = fps;
    Stats();
    g_paceEnd = Now();   // after the log line, so writing it is not counted as work
}

// ---------------------------------------------------------------------------
// Install
// ---------------------------------------------------------------------------
static void WriteCall(uintptr_t va, const void* target, size_t len)
{
    uint8_t buf[16];
    uint8_t* p = At<uint8_t>(va);
    buf[0] = 0xE8;
    *reinterpret_cast<int32_t*>(buf + 1) =
        static_cast<int32_t>(reinterpret_cast<uintptr_t>(target) - (reinterpret_cast<uintptr_t>(p) + 5));
    for (size_t i = 5; i < len; ++i) buf[i] = 0x90;
    WriteBytes(va, buf, len);
}

// Vert+ FOV hook on every perspective-builder call (only acts on our patched aspect).
static void InstallVertPlus()
{
    if (g_fovAspect == 0.0f || (g_fovK == 1.0f && g_fovKUi == 1.0f)) return;
    for (uintptr_t va : VA_PROJ_CALLS) {
        const uint8_t* p = At<uint8_t>(va);
        const uintptr_t target = va + g_delta + 5 + *reinterpret_cast<const int32_t*>(p + 1);
        if (p[0] != 0xE8 || target != VA_PROJ + g_delta) {
            Log("Signature mismatch at ProjCall (0x%08X). Vert+ FOV not applied.", (unsigned)(va + g_delta));
            g_fovAspect = 0.0f;
            return;
        }
    }
    g_projAddr = VA_PROJ + g_delta;
    for (int i = 0; i < 4; ++i) g_projUiRet[i] = VA_PROJ_UI_CALLS[i] + g_delta + 5;
    for (uintptr_t va : VA_PROJ_CALLS) WriteCall(va, &FovStub, 5);
    Log("Aspect FOV applied: %u projection calls, world x%.3f, 3D UI x%.3f (tan).",
        (unsigned)_countof(VA_PROJ_CALLS), g_fovK, g_fovKUi);
}

#include "hudaspect.inl"

// ---------------------------------------------------------------------------
// Timed slow motion and hit-stop ([Fixes] SlowMoFix). See docs/RESEARCH.md section 13.
// The slow-rate units (0x00e087f0 and a copy at 0x00e061b6) and the world slow/hit-stop timer
// 0x00c238e0 count whole frames, so above 60 fps these slow-downs (e.g. when Armstrong throws debris
// and Raiden has a moment to enter Blade Mode) ended twice as early. Each DEC now subtracts the whole
// 60 Hz ticks of this frame (g_ticksSlow: 0 or 1 at 120 fps, 1 at 60 fps and in the 30 fps mode).
// ---------------------------------------------------------------------------
static const uintptr_t VA_SLOW_A = 0x00E0896C;   // unit EDX, counter EAX
static const uintptr_t VA_SLOW_B = 0x00E061B6;   // unit EAX, counter ECX
static const uintptr_t VA_HITSTOP_DELAY = 0x00C238ED;
static const uintptr_t VA_HITSTOP_TIME  = 0x00C23957;
static const uint8_t kSlowAOrig[] = { 0x8B, 0x42, 0x24, 0x3B, 0xC3, 0x7E, 0x09, 0x48, 0xD9, 0x52, 0x10, 0x89, 0x42, 0x24,
                                      0xEB, 0x17, 0xFF, 0x4A, 0x20, 0x39, 0x5A, 0x20, 0x7F, 0x09 };
static const uint8_t kSlowBOrig[] = { 0x8B, 0x48, 0x24, 0x3B, 0xCB, 0x7E, 0x09, 0x49, 0xD9, 0x50, 0x10, 0x89, 0x48, 0x24,
                                      0xEB, 0x17, 0xFF, 0x48, 0x20, 0x39, 0x58, 0x20, 0x7F, 0x09 };
static const uint8_t kHitDelayOrig[] = { 0x48, 0x89, 0x86, 0xA0, 0x00, 0x00, 0x00, 0x85, 0xC0 };
static const uint8_t kHitTimeOrig[]  = { 0x48, 0x89, 0x86, 0x9C, 0x00, 0x00, 0x00, 0x85, 0xC0 };
extern "C" {
    uintptr_t g_slowAHoldRet = 0, g_slowATimeRet = 0, g_slowBHoldRet = 0, g_slowBTimeRet = 0;
    uintptr_t g_hitDelayRet = 0, g_hitTimeRet = 0;
}
extern "C" __declspec(naked) void SlowAHold()   // was: DEC EAX; FST [EDX+10]; MOV [EDX+24],EAX
{
    __asm {
        sub   eax, dword ptr [g_ticksSlow]
        fst   dword ptr [edx + 0x10]
        mov   dword ptr [edx + 0x24], eax
        jmp   dword ptr [g_slowAHoldRet]
    }
}
extern "C" __declspec(naked) void SlowATime()   // was: DEC [EDX+20]; CMP [EDX+20],EBX
{
    __asm {
        push  eax
        mov   eax, dword ptr [g_ticksSlow]
        sub   dword ptr [edx + 0x20], eax
        pop   eax
        cmp   dword ptr [edx + 0x20], ebx
        jmp   dword ptr [g_slowATimeRet]
    }
}
extern "C" __declspec(naked) void SlowBHold()   // was: DEC ECX; FST [EAX+10]; MOV [EAX+24],ECX
{
    __asm {
        sub   ecx, dword ptr [g_ticksSlow]
        fst   dword ptr [eax + 0x10]
        mov   dword ptr [eax + 0x24], ecx
        jmp   dword ptr [g_slowBHoldRet]
    }
}
extern "C" __declspec(naked) void SlowBTime()   // was: DEC [EAX+20]; CMP [EAX+20],EBX
{
    __asm {
        push  ecx
        mov   ecx, dword ptr [g_ticksSlow]
        sub   dword ptr [eax + 0x20], ecx
        pop   ecx
        cmp   dword ptr [eax + 0x20], ebx
        jmp   dword ptr [g_slowBTimeRet]
    }
}
extern "C" __declspec(naked) void HitDelay()    // was: DEC EAX; MOV [ESI+A0],EAX
{
    __asm {
        sub   eax, dword ptr [g_ticksSlow]
        mov   dword ptr [esi + 0xA0], eax
        jmp   dword ptr [g_hitDelayRet]
    }
}
extern "C" __declspec(naked) void HitTime()     // was: DEC EAX; MOV [ESI+9C],EAX
{
    __asm {
        sub   eax, dword ptr [g_ticksSlow]
        mov   dword ptr [esi + 0x9C], eax
        jmp   dword ptr [g_hitTimeRet]
    }
}

// Depends on LimiterHook updating g_ticksSlow every frame (installed with the frame-rate patches).
static void InstallSlowMo(const char* ini)
{
    if (!GetPrivateProfileIntA("Fixes", "SlowMoFix", cfg::kSlowMoFix, ini)) { Log("Slow-motion fix disabled (SlowMoFix=0)."); return; }
    if (!Matches("SlowA", VA_SLOW_A, kSlowAOrig, sizeof kSlowAOrig) || !Matches("SlowB", VA_SLOW_B, kSlowBOrig, sizeof kSlowBOrig) ||
        !Matches("HitDelay", VA_HITSTOP_DELAY, kHitDelayOrig, sizeof kHitDelayOrig) ||
        !Matches("HitTime", VA_HITSTOP_TIME, kHitTimeOrig, sizeof kHitTimeOrig)) {
        Log("Slow-motion fix: signatures do not match. Not applied.");
        return;
    }
    g_slowAHoldRet = VA_SLOW_A + g_delta + 14;   // the JMP +17 after MOV [EDX+24],EAX
    g_slowATimeRet = VA_SLOW_A + g_delta + 22;   // the JG after CMP [EDX+20],EBX
    g_slowBHoldRet = VA_SLOW_B + g_delta + 14;
    g_slowBTimeRet = VA_SLOW_B + g_delta + 22;
    g_hitDelayRet = VA_HITSTOP_DELAY + g_delta + 7;
    g_hitTimeRet = VA_HITSTOP_TIME + g_delta + 7;
    WriteJmp(VA_SLOW_A + 7, &SlowAHold, 7);
    WriteJmp(VA_SLOW_A + 16, &SlowATime, 6);
    WriteJmp(VA_SLOW_B + 7, &SlowBHold, 7);
    WriteJmp(VA_SLOW_B + 16, &SlowBTime, 6);
    WriteJmp(VA_HITSTOP_DELAY, &HitDelay, 7);
    WriteJmp(VA_HITSTOP_TIME, &HitTime, 7);
    Log("Slow-motion fix applied: timed slow-downs and hit-stop last as long as at 60 fps (6 counters).");
}

// ---------------------------------------------------------------------------
// Jump height and air steering ([Fixes] JumpFix). See docs/RESEARCH.md section 25.
// A jump starts with the upward speed 0.03 * step, so above 60 fps it starts slower and ends lower. The
// rest of the jump (thrust, gravity) is frame-rate correct. The start speed that gives the 60 fps height
// with the game's integrator is close to 0.03 * (2 + mult) / 3. Air steering keeps 0.9 or 0.93 of the
// horizontal speed per frame; that becomes k^mult.
// ---------------------------------------------------------------------------
static const uintptr_t VA_JUMP_IMPULSE[] = { 0x00BBF8E6, 0x0086A5B8, 0x0086ACC5, 0x008AC812 };  // Raiden, then the DLC characters
static const uint8_t   kJumpImpulseOrig[] = { 0xD9, 0x86, 0x10, 0x09, 0x00, 0x00,   // FLD [ESI+0x910] (replaced)
                                              0xDE, 0xCA, 0xD9, 0xC9, 0xD9, 0x9E, 0x94, 0x08, 0x00, 0x00 };
static const uintptr_t VA_AIR_BLEND = 0x00BBFD11, VA_AIR_BLEND_RESUME = 0x00BBFD16;
static const uint8_t   kAirBlendOrig[] = { 0xD9, 0xE8, 0x5F, 0xD8, 0xE1 };          // FLD1; POP EDI; FSUB ST,ST(1)

extern "C" {
    float     g_jumpTwo = 2.0f, g_jumpThree = 3.0f;
    uintptr_t g_airBlendResume = 0;
}

// Replaces "FLD [ESI+0x910]" (CALL + NOP): the step, times (2 + mult) / (3 * mult) while mult < g_multCap. The step
// already contains mult, so this leaves the slow-motion rate times (2 + mult) / 3.
extern "C" __declspec(naked) void JumpImpulseHook()
{
    __asm {
        push    eax
        mov     eax, dword ptr [g_multPtr]
        fld     dword ptr [esi + 0x910]
        fld     dword ptr [g_multCap]
        fld     dword ptr [eax]         // st0 = mult, st1 = cap, st2 = step
        fldz
        fcomip  st, st(1)               // 0 >= mult, or mult is NaN: keep the step as it is
        jae     plain
        jp      plain
        fcomi   st, st(1)
        jae     plain
        fstp    st(1)                   // st0 = mult, st1 = step
        fld     st(0)
        fadd    dword ptr [g_jumpTwo]
        fdivrp  st(1), st               // st0 = (2 + mult) / mult, st1 = step
        fdiv    dword ptr [g_jumpThree]
        fmulp   st(1), st
        pop     eax
        ret
    plain:
        fstp    st(0)
        fstp    st(0)
        pop     eax
        ret
    }
}

extern "C" float __cdecl AirKeep(float k)
{
    const float m = *reinterpret_cast<const float*>(g_multPtr);
    return (m > 0.0f && m < g_multCap) ? powf(k, m) : k;
}

extern "C" __declspec(naked) void AirBlendHook()   // st0 = k; EAX, ECX and EDX are dead here
{
    __asm {
        sub     esp, 4
        fstp    dword ptr [esp]
        call    AirKeep
        add     esp, 4
        fld1
        pop     edi
        fsub    st, st(1)
        jmp     dword ptr [g_airBlendResume]
    }
}

static void InstallJump(const char* ini)
{
    if (!GetPrivateProfileIntA("Fixes", "JumpFix", cfg::kJumpFix, ini)) { Log("Jump fix disabled (JumpFix=0)."); return; }
    g_multPtr = VA_FRAME_MULT + g_delta;
    unsigned n = 0;
    for (uintptr_t va : VA_JUMP_IMPULSE)
        if (Matches("JumpImpulse", va, kJumpImpulseOrig, sizeof kJumpImpulseOrig)) { WriteCall(va, &JumpImpulseHook, 6); ++n; }
    const bool blend = Matches("AirBlend", VA_AIR_BLEND, kAirBlendOrig, sizeof kAirBlendOrig);
    if (blend) {
        g_airBlendResume = VA_AIR_BLEND_RESUME + g_delta;
        WriteJmp(VA_AIR_BLEND, &AirBlendHook, sizeof kAirBlendOrig);
    }
    Log("Jump fix applied: %u of %u jump starts, air steering %s.", n, (unsigned)_countof(VA_JUMP_IMPULSE), blend ? "yes" : "no");
}

// Scales frame-counted button-mash QTE logic by the frame multiplier.
static void InstallQte(const char* ini)
{
    if (!GetPrivateProfileIntA("Fixes", "QteFix", 1, ini)) { Log("QTE fix disabled (QteFix=0)."); return; }
    int ease = GetPrivateProfileIntA("Fixes", "QteEase", cfg::kQteEase, ini);
    if (ease < 10) ease = 10;
    if (ease > 100) ease = 100;
    g_qteEase = ease / 100.0f;

    bool ok = true;
    const uint32_t constAddr = uint32_t(VA_QTE_DECAY_CONST + g_delta);
    for (uintptr_t va : VA_QTE_FSUB) {
        const uint8_t* p = At<uint8_t>(va);
        if (!(p[0] == 0xD8 && p[1] == 0x25 && *reinterpret_cast<const uint32_t*>(p + 2) == constAddr)) {
            Log("Signature mismatch at QteFsub (0x%08X): %02X %02X %08X", (unsigned)(va + g_delta), p[0], p[1],
                *reinterpret_cast<const uint32_t*>(p + 2));
            ok = false;
        }
    }
    ok &= Matches("QteDec948", VA_QTE_DEC948, kDec948Orig, sizeof kDec948Orig);
    for (uintptr_t va : VA_QTE_INC94C) ok &= Matches("QteInc94C", va, kInc94COrig, sizeof kInc94COrig);
    if (!ok) { Log("QTE fix: signatures do not match. Not applied."); return; }

    const uint32_t decayAddr = uint32_t(reinterpret_cast<uintptr_t>(&g_qteDecay));
    for (uintptr_t va : VA_QTE_FSUB) WriteBytes(va + 2, &decayAddr, sizeof decayAddr);
    WriteCall(VA_QTE_DEC948, &CaveDec948, sizeof kDec948Orig);
    for (uintptr_t va : VA_QTE_INC94C) WriteCall(va, &CaveInc94C, sizeof kInc94COrig);
    g_multPtr = VA_FRAME_MULT + g_delta;
    if (Matches("TugPress", VA_TUG_PRESS, kTugPressOrig, sizeof kTugPressOrig) &&
        Matches("TugDecay", VA_TUG_DECAY, kTugDecayOrig, sizeof kTugDecayOrig)) {
        g_tugPressResume = VA_TUG_PRESS + g_delta + sizeof kTugPressOrig;
        g_tugDecayResume = VA_TUG_DECAY + g_delta + sizeof kTugDecayOrig;
        WriteJmp(VA_TUG_PRESS, &TugPressHook, sizeof kTugPressOrig);
        WriteJmp(VA_TUG_DECAY, &TugDecayHook, sizeof kTugDecayOrig);
        Log("QTE fix: Sundowner shield tug-of-war patched (press /mult, decay x ease).");
    } else Log("QTE fix: Sundowner tug-of-war signature mismatch, skipped.");
    if (Matches("TugFull", VA_TUG_FULL, kTugFullOrig, sizeof kTugFullOrig)) {
        WriteCall(VA_TUG_FULL, &TugFullHook, sizeof kTugFullOrig);
        Log("QTE fix: Sundowner's full-gauge count is per press, not per frame time.");
    }
    Log("QTE fix applied: %u gauge decays, %u frame counters, ease %d%% of original decay at high fps.",
        (unsigned)_countof(VA_QTE_FSUB), (unsigned)(1 + _countof(VA_QTE_INC94C)), ease);
}

// Armstrong's final QTE in real time: 15 animation speeds and 3 frame-counted windows, all or nothing.
// See docs/RESEARCH.md section 13, cause 5. g_multPtr must be set.
static void InstallArmstrongQte()
{
    bool ok = true;
    for (uintptr_t va : VA_STEP_DIV) ok &= Matches("StepDiv", va, kStepDivOrig, sizeof kStepDivOrig);
    const uint32_t one = uint32_t(VA_QTE_WINDOW_CONST + g_delta);
    for (uintptr_t va : VA_QTE_WINDOW) {
        const uint8_t* p = At<uint8_t>(va);
        const uint32_t operand = *reinterpret_cast<const uint32_t*>(p + 2);
        if (p[0] == 0xD8 && p[1] == 0x25 && operand == one) continue;
        Log("Signature mismatch at QteWindow (0x%08X): %02X %02X %08X", (unsigned)(va + g_delta), p[0], p[1], operand);
        ok = false;
    }
    if (!ok) { Log("Armstrong final QTE: signatures do not match. Not applied."); return; }
    for (uintptr_t va : VA_STEP_DIV) WriteCall(va, &StepDivNoMult, sizeof kStepDivOrig);
    const uint32_t step = uint32_t(reinterpret_cast<uintptr_t>(&g_camScale));   // 60 Hz ticks per frame, 1 with F9
    for (uintptr_t va : VA_QTE_WINDOW) WriteBytes(va + 2, &step, sizeof step);
    Log("Armstrong final QTE: %u animation speeds and %u windows in real time.",
        (unsigned)_countof(VA_STEP_DIV), (unsigned)_countof(VA_QTE_WINDOW));
}

// Replaces the four "position += velocity" of 0x005b1fe8: velocity is per 60 Hz frame. Touches no register.
extern "C" __declspec(naked) void CarryMoveHook()
{
    __asm {
        fld   dword ptr [esi + 0x1720]
        fmul  dword ptr [g_camScale]
        fadd  dword ptr [esi + 0x50]
        fstp  dword ptr [esi + 0x50]
        fld   dword ptr [esi + 0x1724]
        fmul  dword ptr [g_camScale]
        fadd  dword ptr [esi + 0x54]
        fstp  dword ptr [esi + 0x54]
        fld   dword ptr [esi + 0x1728]
        fmul  dword ptr [g_camScale]
        fadd  dword ptr [esi + 0x58]
        fstp  dword ptr [esi + 0x58]
        fld   dword ptr [esi + 0x172C]
        fmul  dword ptr [g_camScale]
        fadd  dword ptr [esi + 0x5C]
        fstp  dword ptr [esi + 0x5C]
        jmp   dword ptr [g_carryMoveResume]
    }
}

// Armstrong's approach with the wreck in real time. See docs/RESEARCH.md section 13, cause 6.
static void InstallArmstrongCarry()
{
    const uint8_t* p = At<uint8_t>(VA_CARRY_SLOW);
    const uint32_t operand = *reinterpret_cast<const uint32_t*>(p + 2);
    const bool slow = p[0] == 0xD9 && p[1] == 0x05 && operand == uint32_t(VA_CARRY_SLOW_CONST + g_delta);
    if (!slow) Log("Signature mismatch at CarrySlow (0x%08X): %02X %02X %08X", (unsigned)(VA_CARRY_SLOW + g_delta), p[0], p[1], operand);
    if (!Matches("CarryMove", VA_CARRY_MOVE, kCarryMoveOrig, sizeof kCarryMoveOrig) || !slow) {
        Log("Armstrong wreck attack: signatures do not match. Not applied.");
        return;
    }
    g_carryMoveResume = VA_CARRY_MOVE_RESUME + g_delta;
    WriteJmp(VA_CARRY_MOVE, &CarryMoveHook, 9);   // the first two instructions; the rest is skipped
    const uint32_t addr = uint32_t(reinterpret_cast<uintptr_t>(&g_carrySlow));
    WriteBytes(VA_CARRY_SLOW + 2, &addr, sizeof addr);
    Log("Armstrong wreck attack: approach in real time.");
}

// FLD [ESI+0x40A4]; FSUB 60 Hz ticks of this frame. ST0 (1.0) stays below the result, as after the original.
extern "C" __declspec(naked) void BladeWindowStHook()
{
    __asm {
        fld   dword ptr [esi + 0x40A4]
        fsub  dword ptr [g_camScale]
        ret
    }
}

// Blade Mode prompts: the time the slow-down is held and the button is taken, counted in frames by the game.
static void InstallBladeWindows()
{
    const uint32_t one = uint32_t(VA_QTE_WINDOW_CONST + g_delta);
    const uint32_t step = uint32_t(reinterpret_cast<uintptr_t>(&g_camScale));
    unsigned n = 0;
    for (uintptr_t va : VA_BLADE_WINDOW) {
        const uint8_t* p = At<uint8_t>(va);
        const uint32_t operand = *reinterpret_cast<const uint32_t*>(p + 2);
        if (p[0] == 0xD8 && p[1] == 0x25 && operand == one) { WriteBytes(va + 2, &step, sizeof step); ++n; }
        else Log("Signature mismatch at BladeWindow (0x%08X): %02X %02X %08X", (unsigned)(va + g_delta), p[0], p[1], operand);
    }
    if (Matches("BladeWindowSt", VA_BLADE_WINDOW_ST, kBladeWindowStOrig, sizeof kBladeWindowStOrig)) {
        WriteCall(VA_BLADE_WINDOW_ST, &BladeWindowStHook, sizeof kBladeWindowStOrig);
        ++n;
    }
    Log("Blade Mode prompts: %u of %u windows in real time.", n, (unsigned)_countof(VA_BLADE_WINDOW) + 1);
}

// Blade Mode cut angle: the plane eases toward the stick by k = [EDI+0x80] per frame, and the smoothed stick length
// [EDI+0x78] by k * k. Replaces FLD [EDI+0x80]; FMUL ST, ST: leaves the scaled k * k in ST0 and the scaled k in the field.
static const uintptr_t VA_CUT_EASE[] = { 0x00BB608D, 0x008719B0, 0x008B3E40 };   // Raiden, Sam, Blade Wolf
static const uint8_t   kCutEaseOrig[] = { 0xD9, 0x87, 0x80, 0x00, 0x00, 0x00, 0xDC, 0xC8 };
extern "C" float __cdecl CutEase(float* k)
{
    const auto ease = [](float x) { return g_camScale == 1.0f || x <= 0.0f || x >= 1.0f ? x : 1.0f - powf(1.0f - x, g_camScale); };
    const float square = ease(*k * *k);
    *k = ease(*k);
    return square;
}
extern "C" __declspec(naked) void CutEaseHook()
{
    __asm {
        pushad
        lea   eax, [edi + 0x80]
        push  eax
        call  CutEase
        add   esp, 4
        popad
        ret
    }
}

// Makes Blade Mode / synced "unslowed" animations and the slow-mo ramp frame-rate independent.
static void InstallBlade(const char* ini)
{
    if (!GetPrivateProfileIntA("Fixes", "BladeModeFix", 1, ini)) { Log("Blade Mode fix disabled (BladeModeFix=0)."); return; }

    bool ok = true;
    const auto callsGetRate = [](const char* name, uintptr_t va) {
        const uint8_t* p = At<uint8_t>(va);
        const uintptr_t target = va + g_delta + 5 + *reinterpret_cast<const int32_t*>(p + 1);
        if (p[0] == 0xE8 && target == VA_GET_RATE + g_delta) return true;
        Log("Signature mismatch at %s (0x%08X): %02X -> 0x%08X", name, (unsigned)(va + g_delta), p[0], (unsigned)target);
        return false;
    };
    for (uintptr_t va : VA_RATE_DIV_CALLS) ok &= callsGetRate("RateDiv", va);
    for (uintptr_t va : VA_BLADE_ENTRY_CALLS) ok &= callsGetRate("BladeEntry", va);
    for (uintptr_t va : VA_DATSU_SPEED_CALLS) ok &= callsGetRate("DatsuSpeed", va);
    ok &= Matches("LerpWorld", VA_LERP_WORLD, kLerpOrig, sizeof kLerpOrig);
    ok &= Matches("LerpPlayer", VA_LERP_PLAYER, kLerpOrig, sizeof kLerpOrig);
    if (!ok) { Log("Blade Mode fix: signatures do not match. Not applied."); return; }

    g_multPtr = VA_FRAME_MULT + g_delta;
    g_getRateAddr = VA_GET_RATE + g_delta;
    g_lerpWorldResume = VA_LERP_WORLD_RESUME + g_delta;
    g_lerpPlayerResume = VA_LERP_PLAYER_RESUME + g_delta;
    for (uintptr_t va : VA_RATE_DIV_CALLS) WriteCall(va, &GetRateNoMult, 5);
    for (uintptr_t va : VA_BLADE_ENTRY_CALLS) WriteCall(va, &GetRateNoMult, 5);
    for (uintptr_t va : VA_DATSU_SPEED_CALLS) WriteCall(va, &GetRateNoMult, 5);
    WriteJmp(VA_LERP_WORLD, &LerpWorldHook, sizeof kLerpOrig);
    WriteJmp(VA_LERP_PLAYER, &LerpPlayerHook, sizeof kLerpOrig);
    Log("Blade Mode fix applied: %u rate-division sites, %u entry slow-downs, 2 slow-mo ramps.",
        (unsigned)_countof(VA_RATE_DIV_CALLS), (unsigned)_countof(VA_BLADE_ENTRY_CALLS));
    InstallArmstrongQte();
    InstallArmstrongCarry();
    InstallBladeWindows();
    unsigned eases = 0;
    for (uintptr_t va : VA_CUT_EASE)
        if (Matches("CutEase", va, kCutEaseOrig, sizeof kCutEaseOrig)) { WriteCall(va, &CutEaseHook, sizeof kCutEaseOrig); ++eases; }
    Log("Blade Mode: the cut angle follows the stick in real time (%u of %u characters).", eases, (unsigned)_countof(VA_CUT_EASE));

    unsigned drains = 0;
    for (uintptr_t va : VA_BLADE_DRAIN)
        if (Matches("BladeDrain", va, kBladeDrainOrig, sizeof kBladeDrainOrig)) {
            WriteCall(va, &BladeDrainHook, sizeof kBladeDrainOrig);
            ++drains;
        }
    Log("Blade Mode energy drain: %u of %u sites scaled to real time.", drains, (unsigned)_countof(VA_BLADE_DRAIN));
}

// ---------------------------------------------------------------------------
// Effect timing. See docs/RESEARCH.md section 17.
// The effect system (EspListThread) updates every effect once per frame. Most effect code scales by
// the per-effect time step that 0xedfc20 writes into the update context (+0x1C rate, +0x24 mult),
// but some particle types count update calls, so above 60 fps they die early: blood on the floor
// lasted 1-2 s at 120 fps instead of several seconds. Fix: above 60 fps the effect updates run at
// most once per 60 Hz tick, with the time step of all the frames since the last update.
// Off by default since 0.1.3: at 120 fps every effect then advances only every other frame, so sword
// trails and attack telegraphs trail behind the motion (RESEARCH.md section 17).
// ---------------------------------------------------------------------------
static const uintptr_t VA_ESP_KICK = 0x00F43A20, VA_ESP_KICK_RESUME = 0x00F43A26;  // EspListThread per-frame start
static const uint8_t   kEspKickOrig[] = { 0x83, 0xEC, 0x0C, 0x53, 0x33, 0xDB };  // SUB ESP,0xC; PUSH EBX; XOR EBX,EBX
// Per-effect update dispatch "MOV r,[vtable+8]; MOV ECX,ESI; CALL r" (3 job loops).
static const uintptr_t VA_ESP_CALL_A = 0x00F41412, VA_ESP_CALL_B = 0x00F41470, VA_ESP_CALL_C = 0x00F41513;
static const uint8_t   kEspCallEdxOrig[] = { 0x8B, 0x42, 0x08, 0x8B, 0xCE };  // MOV EAX,[EDX+8]; MOV ECX,ESI
static const uint8_t   kEspCallEaxOrig[] = { 0x8B, 0x50, 0x08, 0x8B, 0xCE };  // MOV EDX,[EAX+8]; MOV ECX,ESI
// End of the step-context fill: FSTP [ESI+0x24]; MOV ECX,[EDI+0x84]
static const uintptr_t VA_ESP_CTX = 0x00EDFCA5, VA_ESP_CTX_RESUME = 0x00EDFCAE;
static const uint8_t   kEspCtxOrig[] = { 0xD9, 0x5E, 0x24, 0x8B, 0x8F, 0x84, 0x00, 0x00, 0x00 };

extern "C" {
    volatile LONG g_espSkip = 0;      // 1 = skip effect updates this frame
    float     g_espFactor = 1.0f;     // time-step multiplier on update frames
    uintptr_t g_espKickResume = 0, g_espResA = 0, g_espResB = 0, g_espResC = 0, g_espCtxResume = 0;
}
static float g_espAcc = 0.0f;

// Main thread, once per frame, before the effect jobs start.
extern "C" void __cdecl EspFrameTick()
{
    const float m = *reinterpret_cast<const float*>(g_multPtr);
    // Only in gameplay. In the 30 fps mode (menus, title screen) leave every effect update alone:
    // skipping there broke the title screen's eye glow.
    if (!(m > 0.0f) || *At<int>(VA_RATE_MODE) == 1) { g_espSkip = 0; g_espFactor = 1.0f; g_espAcc = 0.0f; return; }
    g_espAcc += m;
    if (m >= 0.95f || g_espAcc >= 0.999f) {
        g_espFactor = g_espAcc / m;
        if (g_espFactor > 8.0f) g_espFactor = 8.0f;   // 360 fps updates every 6th frame
        g_espAcc = 0.0f;
        g_espSkip = 0;
    } else {
        g_espFactor = 1.0f;
        g_espSkip = 1;
    }
}

extern "C" __declspec(naked) void EspNoop() { __asm { ret } }

extern "C" __declspec(naked) void EspKickHook()
{
    __asm {
        pushad
        pushfd
        call  EspFrameTick
        popfd
        popad
        sub   esp, 0x0C
        push  ebx
        xor   ebx, ebx
        jmp   dword ptr [g_espKickResume]
    }
}

extern "C" __declspec(naked) void EspCallHookA()   // vtable in EDX, target in EAX
{
    __asm {
        cmp   dword ptr [g_espSkip], 0
        je    run
        test  byte ptr [esi + 0x6C], 0x10   // timeline-driven effect: never skip
        jz    skip
    run:
        mov   eax, dword ptr [edx + 8]
        mov   ecx, esi
        jmp   dword ptr [g_espResA]
    skip:
        mov   eax, offset EspNoop
        mov   ecx, esi
        jmp   dword ptr [g_espResA]
    }
}

extern "C" __declspec(naked) void EspCallHookB()
{
    __asm {
        cmp   dword ptr [g_espSkip], 0
        je    run
        test  byte ptr [esi + 0x6C], 0x10   // timeline-driven effect: never skip
        jz    skip
    run:
        mov   eax, dword ptr [edx + 8]
        mov   ecx, esi
        jmp   dword ptr [g_espResB]
    skip:
        mov   eax, offset EspNoop
        mov   ecx, esi
        jmp   dword ptr [g_espResB]
    }
}

extern "C" __declspec(naked) void EspCallHookC()   // vtable in EAX, target in EDX
{
    __asm {
        cmp   dword ptr [g_espSkip], 0
        je    run
        test  byte ptr [esi + 0x6C], 0x10   // timeline-driven effect: never skip
        jz    skip
    run:
        mov   edx, dword ptr [eax + 8]
        mov   ecx, esi
        jmp   dword ptr [g_espResC]
    skip:
        mov   edx, offset EspNoop
        mov   ecx, esi
        jmp   dword ptr [g_espResC]
    }
}

extern "C" __declspec(naked) void EspCtxHook()     // ST0 = frame mult for ctx+0x24; ESI = ctx, EDI = effect
{
    __asm {
        test  byte ptr [edi + 0x6C], 0x10   // timeline-driven effect: leave its step alone
        jnz   plain
        fmul  dword ptr [g_espFactor]
        fstp  dword ptr [esi + 0x24]
        fld   dword ptr [esi + 0x1C]
        fmul  dword ptr [g_espFactor]
        fstp  dword ptr [esi + 0x1C]
        mov   ecx, dword ptr [edi + 0x84]
        jmp   dword ptr [g_espCtxResume]
    plain:
        fstp  dword ptr [esi + 0x24]
        mov   ecx, dword ptr [edi + 0x84]
        jmp   dword ptr [g_espCtxResume]
    }
}

static void InstallEffects(const char* ini)
{
    if (!GetPrivateProfileIntA("Fixes", "EffectTimingFix", 0, ini)) { Log("Effect timing fix disabled (EffectTimingFix=0)."); return; }
    bool ok = Matches("EspKick", VA_ESP_KICK, kEspKickOrig, sizeof kEspKickOrig);
    ok &= Matches("EspCallA", VA_ESP_CALL_A, kEspCallEdxOrig, sizeof kEspCallEdxOrig);
    ok &= Matches("EspCallB", VA_ESP_CALL_B, kEspCallEdxOrig, sizeof kEspCallEdxOrig);
    ok &= Matches("EspCallC", VA_ESP_CALL_C, kEspCallEaxOrig, sizeof kEspCallEaxOrig);
    ok &= Matches("EspCtx", VA_ESP_CTX, kEspCtxOrig, sizeof kEspCtxOrig);
    if (!ok) { Log("Effect timing fix: signatures do not match. Not applied."); return; }
    g_multPtr = VA_FRAME_MULT + g_delta;
    g_espKickResume = VA_ESP_KICK_RESUME + g_delta;
    g_espResA = VA_ESP_CALL_A + 5 + g_delta;
    g_espResB = VA_ESP_CALL_B + 5 + g_delta;
    g_espResC = VA_ESP_CALL_C + 5 + g_delta;
    g_espCtxResume = VA_ESP_CTX_RESUME + g_delta;
    // Order: the context hook first (harmless at factor 1), the skips, then the tick that drives them.
    WriteJmp(VA_ESP_CTX, &EspCtxHook, sizeof kEspCtxOrig);
    WriteJmp(VA_ESP_CALL_A, &EspCallHookA, sizeof kEspCallEdxOrig);
    WriteJmp(VA_ESP_CALL_B, &EspCallHookB, sizeof kEspCallEdxOrig);
    WriteJmp(VA_ESP_CALL_C, &EspCallHookC, sizeof kEspCallEaxOrig);
    WriteJmp(VA_ESP_KICK, &EspKickHook, sizeof kEspKickOrig);
    Log("Effect timing fix applied: effects update at <= 60 Hz with the accumulated time step.");
}

// ---------------------------------------------------------------------------
// Persistent debris: keep the pieces of the last N cuts. See docs/RESEARCH.md section 14.
// Pieces normally vanish through (1) their own lifetime (BehaviorDebrisBase update), (2) the
// per-group explosion of DebrisExplodeManager and (3) the DebrisManager reducer.
// A "cut event" = new pieces appearing within 0.3 s of each other. Stored piece pointers are only
// compared, never dereferenced, so pieces deleted by other paths (level change) are harmless.
// ---------------------------------------------------------------------------
static const uintptr_t VA_DEBRIS_PIECE   = 0x005DDA84; // CMP [ESI+0x928],EBX; JNE 0x5DDE02 (ST0 = 1.0 live)
static const uintptr_t VA_DEBRIS_CONT    = 0x005DDA90; // lifetime block
static const uintptr_t VA_DEBRIS_SKIP    = 0x005DDE02; // epilogue: pop esi; fstp st0; pop ebx; ret
static const uintptr_t VA_DEBRIS_GROUP   = 0x00942DCA; // LEA EAX,[ESP+0x10]; PUSH EAX (before group explode)
static const uintptr_t VA_DEBRIS_GRP_CONT = 0x00942DCF;
static const uintptr_t VA_DEBRIS_GRP_SKIP = 0x00942DEF; // next slot
static const uintptr_t VA_DEBRIS_REDUCE  = 0x005D9560; // force-fade one piece (thiscall, plain RET)
static const uintptr_t VA_DEBRIS_RED_CONT = 0x005D956A;
static const uint8_t kDebrisPieceOrig[]  = { 0x39, 0x9E, 0x28, 0x09, 0x00, 0x00, 0x0F, 0x85, 0x72, 0x03, 0x00, 0x00 };
static const uint8_t kDebrisGroupOrig[]  = { 0x8D, 0x44, 0x24, 0x10, 0x50 };
static const uint8_t kDebrisReduceOrig[] = { 0x56, 0x8B, 0xF1, 0x83, 0xBE, 0x80, 0x08, 0x00, 0x00, 0x00 };

struct DebrisEvent {
    int      id;
    int      n;
    void*    pieces[128];
    int      ng;
    uint32_t groups[8];
};
static DebrisEvent g_events[16];    // ring; g_evCount used, newest at g_evNewest
static int     g_keepCuts = 0, g_evCount = 0, g_evNewest = -1, g_evNextId = 1, g_logDebris = 0;
static int64_t g_lastNewPiece = 0;
static void*   g_released[512];     // pointers of evicted pieces: never treat them as new again
static int     g_releasedPos = 0;

static bool Contains(void* const* arr, int n, const void* p)
{
    for (int i = 0; i < n; ++i) if (arr[i] == p) return true;
    return false;
}

static void EvictOldest()
{
    const int oldest = (g_evNewest - (g_evCount - 1) + _countof(g_events)) % _countof(g_events);
    DebrisEvent& e = g_events[oldest];
    for (int i = 0; i < e.n; ++i) { g_released[g_releasedPos] = e.pieces[i]; g_releasedPos = (g_releasedPos + 1) % _countof(g_released); }
    if (g_logDebris) Log("debris: release cut #%d (%d pieces, %d groups)", e.id, e.n, e.ng);
    --g_evCount;
}

// Piece updates run on several game worker threads, so all event state is behind one lock.
static SRWLOCK g_debrisLock = SRWLOCK_INIT;
struct DebrisGuard {
    DebrisGuard() { AcquireSRWLockExclusive(&g_debrisLock); }
    ~DebrisGuard() { ReleaseSRWLockExclusive(&g_debrisLock); }
};

static void AddGroup(DebrisEvent& e, uint32_t group)
{
    if (group == 0 || e.ng >= (int)_countof(e.groups)) return;
    for (int i = 0; i < e.ng; ++i) if (e.groups[i] == group) return;
    e.groups[e.ng++] = group;
    if (g_logDebris) Log("debris: cut #%d group 0x%08X", e.id, group);
}

static void NoteThread()
{
    static DWORD seen[16];
    static int nSeen = 0;
    const DWORD tid = GetCurrentThreadId();
    for (int i = 0; i < nSeen; ++i) if (seen[i] == tid) return;
    if (nSeen < (int)_countof(seen)) seen[nSeen++] = tid;
    Log("debris: piece update on thread %lu (%d thread(s) so far)", tid, nSeen);
}

// Zandatsu: on entering a cut-and-grab, the player state registers the target's debris group with
// DebrisExplodeManager 0x941450 (thiscall, [esp+4] = group). In vanilla those pieces are deleted when
// the grab ends (via the enemy's vanish -> 0x940450); kept, they would hang in the air. Such groups
// are excluded from both persistent features.
static const uintptr_t VA_ZAN_REGISTER = 0x00941450;   // PUSH ECX/EBX/EBP/ESI/EDI; LEA EBP,[ECX+0x50]
static const uint8_t   kZanRegisterOrig[] = { 0x51, 0x53, 0x55, 0x56, 0x57, 0x8D, 0x69, 0x50 };
static uint32_t g_zanGroups[16];
static int      g_zanPos = 0;
extern "C" { uintptr_t g_zanResume = 0; }

static bool IsZanGroupLocked(uint32_t group)
{
    if (group == 0 || group == 0xFFFFFFFFu) return false;
    for (uint32_t z : g_zanGroups) if (z == group) return true;
    return false;
}

static void DropPieceLocked(const void* piece)
{
    for (int k = 0; k < g_evCount; ++k) {
        DebrisEvent& e = g_events[(g_evNewest - k + _countof(g_events)) % _countof(g_events)];
        for (int i = 0; i < e.n; ++i)
            if (e.pieces[i] == piece) { e.pieces[i] = e.pieces[--e.n]; return; }
    }
}

extern "C" void __cdecl DebrisNoteZandatsu(uint32_t group)
{
    if (group == 0 || group == 0xFFFFFFFFu) return;
    DebrisGuard guard;
    if (!IsZanGroupLocked(group)) { g_zanGroups[g_zanPos] = group; g_zanPos = (g_zanPos + 1) % (int)_countof(g_zanGroups); }
    for (int k = 0; k < g_evCount; ++k) {   // stop protecting that group
        DebrisEvent& e = g_events[(g_evNewest - k + _countof(g_events)) % _countof(g_events)];
        for (int i = 0; i < e.ng; ++i)
            if (e.groups[i] == group) { e.groups[i] = e.groups[--e.ng]; break; }
    }
    if (g_logDebris) Log("debris: zandatsu group 0x%08X excluded", group);
}

extern "C" bool __cdecl DebrisIsZandatsuGroup(uint32_t group)
{
    DebrisGuard guard;
    return IsZanGroupLocked(group);
}

// Entry detour of 0x941450 (thiscall: ECX = manager, [ESP+4] = group, [ESP+8] = collision group).
extern "C" __declspec(naked) void ZanRegisterHook()
{
    __asm {
        push  ecx
        push  edx
        mov   eax, dword ptr [esp + 12]
        push  eax
        call  DebrisNoteZandatsu
        add   esp, 4
        pop   edx
        pop   ecx
        push  ecx
        push  ebx
        push  ebp
        push  esi
        push  edi
        lea   ebp, [ecx + 0x50]
        jmp   dword ptr [g_zanResume]
    }
}

// EXCELSUS (Em0600): its fight cuts very large pieces, so new pieces are not kept while it exists
// (they explode and vanish as in the original game). Its constructor at 0x00aac310 writes the vtable;
// the stub records the object. While that object still has the Em0600 vtable it is alive (after
// destruction the base destructors overwrite the vtable). The read is guarded.
static const uintptr_t VA_EM0600_VTSET  = 0x00AAC310;   // C7 06 <Em0600 vtable>: MOV [ESI], vtable
static const uintptr_t VA_EM0600_VTABLE = 0x0167793C;
extern "C" {
    uintptr_t g_em0600Vt = 0, g_em0600Cont = 0;
    volatile uintptr_t g_em0600Obj = 0;
}
extern "C" __declspec(naked) void Em0600CtorHook()
{
    __asm {
        push  eax
        mov   eax, dword ptr [g_em0600Vt]
        mov   dword ptr [esi], eax
        mov   dword ptr [g_em0600Obj], esi
        pop   eax
        jmp   dword ptr [g_em0600Cont]
    }
}

static bool ExcelsusActive()
{
    const uintptr_t obj = g_em0600Obj;
    if (!obj) return false;
    __try { return *reinterpret_cast<volatile uintptr_t*>(obj) == g_em0600Vt; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

#include "cutmarks.inl"

// Called for every live piece each frame. Returns 1 if the piece belongs to one of the last N cuts.
extern "C" int __cdecl DebrisOnPiece(uint8_t* piece)
{
    DebrisGuard guard;
    if (g_logDebris) NoteThread();
    const uint32_t group = *reinterpret_cast<uint32_t*>(piece + 0x83C);
    if (IsZanGroupLocked(group)) { DropPieceLocked(piece); return 0; }   // zandatsu pieces vanish as usual
    for (int k = 0; k < g_evCount; ++k) {
        DebrisEvent& e = g_events[(g_evNewest - k + _countof(g_events)) % _countof(g_events)];
        if (Contains(e.pieces, e.n, piece)) { AddGroup(e, group); PieceCutMarks(piece); return 1; }   // group may be assigned later
    }
    // A new piece: age (seconds) just started and we have not released it before.
    if (*reinterpret_cast<float*>(piece + 0x884) >= 0.05f) return 0;
    if (Contains(g_released, _countof(g_released), piece)) return 0;
    if (ExcelsusActive()) return 0;   // EXCELSUS fight: pieces vanish as in the original game

    const int64_t now = Now();
    if (!(g_evCount > 0 && now - g_lastNewPiece < g_freq.QuadPart * 3 / 10)) {
        if (g_evCount == g_keepCuts) EvictOldest();
        g_evNewest = (g_evNewest + 1) % _countof(g_events);
        DebrisEvent& fresh = g_events[g_evNewest];
        fresh.id = g_evNextId++;
        fresh.n = fresh.ng = 0;
        ++g_evCount;
        if (g_logDebris) Log("debris: new cut #%d", fresh.id);
    }
    g_lastNewPiece = now;
    DebrisEvent& e = g_events[g_evNewest];
    if (e.n == _countof(e.pieces)) return 0;
    e.pieces[e.n++] = piece;
    AddGroup(e, group);
    return 1;
}

static bool GroupInEvents(uint32_t group)
{
    DebrisGuard guard;
    for (int k = 0; k < g_evCount; ++k) {
        const DebrisEvent& e = g_events[(g_evNewest - k + _countof(g_events)) % _countof(g_events)];
        for (int i = 0; i < e.ng; ++i) if (e.groups[i] == group) return true;
    }
    return false;
}

// A group is about to explode. Returns 1 if it belongs to one of the last N cuts.
extern "C" int __cdecl DebrisGroupProtected(uint8_t* slot)
{
    const uint32_t group = *reinterpret_cast<uint32_t*>(slot + 0x14);
    return group != 0 && GroupInEvents(group);
}

extern "C" int __cdecl DebrisIsProtected(void* piece)
{
    DebrisGuard guard;
    for (int k = 0; k < g_evCount; ++k) {
        const DebrisEvent& e = g_events[(g_evNewest - k + _countof(g_events)) % _countof(g_events)];
        if (Contains(e.pieces, e.n, piece)) return 1;
    }
    return 0;
}

// Enemy body-part debris (BehaviorDebrisActor / EmActor / Em0010DebrisActor) has its own update:
// age +0x884 grows and the piece fades at [+0x8F0]. Protected pieces get their age held at 0.
static const uintptr_t VA_DEBRIS_PRE_FN = 0x00A8B7F0;  // common call at the top of each update
static const uintptr_t VA_DEBRIS_ACTOR_CALLS[] = { 0x005DDFBE, 0x005DE4EE, 0x005E662E };

extern "C" void __cdecl DebrisOnActor(uint8_t* piece)
{
    if (DebrisOnPiece(piece)) *reinterpret_cast<float*>(piece + 0x884) = 0.0f;
}

extern "C" {
    uintptr_t g_debrisCont = 0, g_debrisSkip = 0, g_grpCont = 0, g_grpSkip = 0, g_redCont = 0;
    uintptr_t g_debrisPreFn = 0;
}

// Replaces "CALL 0xA8B7F0" at the top of an actor-debris update (ECX = ESI = piece).
extern "C" __declspec(naked) void DebrisActorHook()
{
    __asm {
        call  dword ptr [g_debrisPreFn]
        push  eax
        push  esi
        call  DebrisOnActor
        add   esp, 4
        pop   eax
        ret
    }
}

// Replaces "CMP [ESI+0x928],EBX; JNE skip". ESI = piece, EBX = 0, ST0 = 1.0 (left untouched).
extern "C" __declspec(naked) void DebrisPieceHook()
{
    __asm {
        push  ecx
        push  edx
        push  esi
        call  DebrisOnPiece
        add   esp, 4
        pop   edx
        pop   ecx
        test  eax, eax
        jz    orig
        // Kept: the update (physics, transform) still runs; only the lifetime clock is held at 0,
        // so it never fades, is deleted or (explosive pieces) explodes.
        mov   dword ptr [esi + 0x524], 0xBF800000   // priority -1: the reducer skips it
        mov   dword ptr [esi + 0x884], 0            // age
    orig:
        cmp   dword ptr [esi + 0x928], ebx
        jne   frozen
        jmp   dword ptr [g_debrisCont]
    frozen:
        jmp   dword ptr [g_debrisSkip]
    }
}

// Replaces "LEA EAX,[ESP+0x10]; PUSH EAX" before a group explodes. ESI = slot + 0xC.
extern "C" __declspec(naked) void DebrisGroupHook()
{
    __asm {
        push  ecx
        push  edx
        lea   eax, [esi - 0xC]
        push  eax
        call  DebrisGroupProtected
        add   esp, 4
        pop   edx
        pop   ecx
        test  eax, eax
        jnz   skip
        lea   eax, [esp + 0x10]
        push  eax
        jmp   dword ptr [g_grpCont]
    skip:
        jmp   dword ptr [g_grpSkip]
    }
}

// Replaces "PUSH ESI; MOV ESI,ECX; CMP [ESI+0x880],0" at the start of the force-fade (ECX = piece).
extern "C" __declspec(naked) void DebrisReduceHook()
{
    __asm {
        push  ecx
        push  edx
        push  ecx
        call  DebrisIsProtected
        add   esp, 4
        pop   edx
        pop   ecx
        test  eax, eax
        jnz   skip
        push  esi
        mov   esi, ecx
        cmp   dword ptr [esi + 0x880], 0
        jmp   dword ptr [g_redCont]
    skip:
        ret
    }
}

// What else deletes pieces, kept ones too. All are calls with ECX = piece; kept pieces are skipped.
//  - Out of view: Blade Mode clears every grouped piece the camera does not see (0x9403a0), and the pieces'
//    own updates delete them when no view shows them.
//  - The manager clears a group with a cut-off enemy part after 60 frames (0x93ed00).
static const uintptr_t VA_OBJ_DELETE   = 0x009FDDE0;   // thiscall (), also behind the JMP at 0x5d8210
static const uintptr_t VA_DEBRIS_KILL  = 0x005D8210;
static const struct { uintptr_t va, target; } kDebrisDeletes[] = {
    { 0x00940417, VA_DEBRIS_KILL }, { 0x005DDD26, VA_OBJ_DELETE }, { 0x005DE049, VA_OBJ_DELETE },
    { 0x005DE6F2, VA_OBJ_DELETE }, { 0x005E6831, VA_OBJ_DELETE }, { 0x0093EE1C, VA_OBJ_DELETE },
};
extern "C" { uintptr_t g_objDelete = 0; }
// DebrisManager +0x898: the game wants every piece gone in this update, because a heap of the cutting system is nearly
// full (0xd8c1d0) or a scene needs it. Kept pieces go too, as in the original game.
static const uintptr_t VA_DEBRIS_CLEAR_ALL = 0x01B372F8;
extern "C" int __cdecl DebrisKeepPiece(uint8_t* piece)
{
    static int skipped = 0;
    static int64_t lastLog = 0;
    DebrisGuard guard;
    if (*At<volatile int32_t>(VA_DEBRIS_CLEAR_ALL)) return 0;
    if (IsZanGroupLocked(*reinterpret_cast<uint32_t*>(piece + 0x83C))) return 0;
    bool kept = false;
    for (int k = 0; k < g_evCount && !kept; ++k) {
        const DebrisEvent& e = g_events[(g_evNewest - k + _countof(g_events)) % _countof(g_events)];
        kept = Contains(e.pieces, e.n, piece);
    }
    if (!kept) return 0;
    ++skipped;
    const int64_t now = Now();
    if (g_logDebris && now - lastLog > g_freq.QuadPart) {
        Log("debris: %d deletion(s) of kept pieces skipped", skipped);
        lastLog = now;
        skipped = 0;
    }
    return 1;
}
extern "C" __declspec(naked) void DebrisDeleteHook()
{
    __asm {
        push  ecx
        push  ecx
        call  DebrisKeepPiece
        add   esp, 4
        pop   ecx
        test  eax, eax
        jnz   keep
        jmp   dword ptr [g_objDelete]
    keep:
        ret
    }
}

// When a cyborg's (Em0010) body vanishes it deletes its whole group, so kept pieces would go with it.
static const uintptr_t VA_VANISH_DEBRIS = 0x00940450;   // thiscall (mgr; group)
static const uintptr_t VA_VANISH_CALL   = 0x00B3479F;
static void __fastcall VanishDebrisHook(void* mgr, void*, uint32_t group)
{
    if (group != 0 && !DebrisIsZandatsuGroup(group) && GroupInEvents(group)) {
        if (g_logDebris) Log("debris: group 0x%08X kept, its body vanished", group);
        return;
    }
    typedef void(__thiscall* Fn)(void*, uint32_t);
    reinterpret_cast<Fn>(VA_VANISH_DEBRIS + g_delta)(mgr, group);
}

// The manager has 12 group slots, and a kept group holds its slot. With all 12 taken, newly cut enemies get none,
// and the zandatsu code looks its target up there. With more than 8 in use, the slot of the oldest kept group is
// emptied (one per frame, before the manager's update). Its pieces stay.
static const uintptr_t VA_DEBRIS_MGR_UPDATE = 0x00943660;   // thiscall (mgr), slots at mgr+0x40, 0xB0 bytes each
static const uintptr_t VA_DEBRIS_MGR_CALL   = 0x00A54607;
static const uintptr_t VA_DEBRIS_SLOT_RESET = 0x00941D30;   // thiscall (slot)
static const uint8_t   kDebrisSlotResetOrig[] = { 0x83, 0xEC, 0x0C, 0x53, 0x55, 0x56, 0x8B, 0xF1 };
// Diagnostics (LogDebris=1), main thread: phase changes, free memory of the cutting system's heaps, forced clears.
static void LogDebrisMemory(const uint8_t* mgr)
{
    typedef int(__thiscall* Free)(void*);
    const auto freeKb = [](uintptr_t fn, uintptr_t heap) { return reinterpret_cast<Free>(fn + g_delta)(At<void>(heap)) / 1024; };
    static int32_t phase = -1;
    static int64_t lastLog = 0, lastClear = 0;
    static int clears = 0;
    const int32_t nowPhase = *At<int32_t>(0x018B9174);
    const int64_t now = Now();
    const bool clear = *reinterpret_cast<const int32_t*>(mgr + 0x898) != 0;
    clears += clear;
    const bool changed = nowPhase != phase, tell = clear && now - lastClear > g_freq.QuadPart;
    if (!changed && !tell && now - lastLog < 5 * g_freq.QuadPart) return;
    if (changed) Log("phase: 0x%X -> 0x%X", (unsigned)phase, (unsigned)nowPhase);
    if (tell) { Log("debris: the game clears all pieces (%d request(s))", clears); lastClear = now; clears = 0; }
    Log("debris: free KB: Havok %d, cut data %d, scene work %d, cut work %d; kept cuts %d", freeKb(0x00DD32C0, 0x01B7C218),
        freeKb(0x00DD3100, 0x01B7F860), freeKb(0x00DD32C0, 0x01B7BD48), freeKb(0x00DD32C0, 0x01B7C060), g_evCount);
    phase = nowPhase;
    lastLog = now;
}

static void __fastcall DebrisManagerHook(uint8_t* mgr, void*)   // slot +0x10: list { vtable, data, count }
{
    if (g_logDebris) LogDebrisMemory(mgr);
    typedef void(__thiscall* Fn)(void*);
    const auto count = [](uint8_t* slot) {
        uint8_t* list = *reinterpret_cast<uint8_t**>(slot + 0x10);
        return list ? reinterpret_cast<uint32_t*>(list + 8) : nullptr;
    };
    int used = 0;
    for (int i = 0; i < 12; ++i) if (uint32_t* n = count(mgr + 0x40 + i * 0xB0)) used += *n != 0;
    uint8_t* victim = nullptr;
    if (used > 8) {
        DebrisGuard guard;
        for (int k = g_evCount - 1; k >= 0 && !victim; --k) {   // oldest cut first
            const DebrisEvent& e = g_events[(g_evNewest - k + _countof(g_events)) % _countof(g_events)];
            for (int g = 0; g < e.ng && !victim; ++g)
                for (int i = 0; i < 12 && !victim; ++i) {
                    uint8_t* slot = mgr + 0x40 + i * 0xB0;
                    uint32_t* n = count(slot);
                    if (n && *n && *reinterpret_cast<uint32_t*>(slot + 0x14) == e.groups[g]) victim = slot;
                }
        }
    }
    if (victim) {
        CRITICAL_SECTION* lock = *reinterpret_cast<uint32_t*>(victim + 0xA0) ? reinterpret_cast<CRITICAL_SECTION*>(victim + 0x88) : nullptr;
        if (lock) EnterCriticalSection(lock);
        if (g_logDebris) Log("debris: slot of group 0x%08X freed (%d in use)", *reinterpret_cast<uint32_t*>(victim + 0x14), used);
        *count(victim) = 0;
        reinterpret_cast<Fn>(VA_DEBRIS_SLOT_RESET + g_delta)(victim);
        if (lock) LeaveCriticalSection(lock);
    }
    reinterpret_cast<Fn>(VA_DEBRIS_MGR_UPDATE + g_delta)(mgr);
    BodyCutMarks();
}

static bool DebrisCallsTo(uintptr_t va, uintptr_t target)
{
    const uint8_t* p = At<uint8_t>(va);
    if (p[0] == 0xE8 && va + 5 + *reinterpret_cast<const int32_t*>(p + 1) == target) return true;
    Log("Signature mismatch at the debris call 0x%08X.", (unsigned)(va + g_delta));
    return false;
}
// Area loading waits for kept pieces and bodies (GitHub issue 4 follow-up, RESEARCH 37). Every object pins its model file
// ([file+0x44] in FileReadManager) until it is deleted. When an enemy group is unloaded, 0x00ca5a30 reports "still unloading"
// as long as such a file cannot go, and the room scheduler 0x00a4fb40 then starts no new room: the next area stayed missing
// until a death cleared the scene. If that wait lasts half a second while we keep anything, everything kept is let go.
static const uintptr_t VA_ROOM_GATE      = 0x00A4FCDA;   // CALL 0x00ca5a30 (ECX = 0x01dbe5d8) in the room scheduler
static const uintptr_t VA_UNLOAD_PENDING = 0x00CA5A30;
extern "C" { uintptr_t g_unloadPending = 0; }
static int ReleaseKeptBodies();   // below, with the kept bodies
static bool AnyKeptBody();
static void ReleaseAllKept(const char* why)
{
    int cuts = 0, bodies = 0;
    {
        DebrisGuard guard;
        cuts = g_evCount;
        while (g_evCount > 0) EvictOldest();
    }
    bodies = ReleaseKeptBodies();
    Log("%s: released %d kept cut(s) and %d kept body(ies).", why, cuts, bodies);
}
extern "C" int __cdecl RoomGateCheck(int pending)
{
    static int64_t since = 0;
    if (!pending) { since = 0; return 0; }
    const int64_t now = Now();
    if (!since) since = now;
    else if (now - since > g_freq.QuadPart / 2 && (g_evCount > 0 || AnyKeptBody())) {
        ReleaseAllKept("Area load was waiting for kept pieces or bodies");
        since = now;
    }
    return pending;
}
extern "C" __declspec(naked) void RoomGateHook()
{
    __asm {
        call  dword ptr [g_unloadPending]
        push  eax
        call  RoomGateCheck
        add   esp, 4
        ret
    }
}

static void InstallDebrisDeletes()
{
    g_unloadPending = VA_UNLOAD_PENDING + g_delta;
    if (DebrisCallsTo(VA_ROOM_GATE, VA_UNLOAD_PENDING)) WriteCall(VA_ROOM_GATE, &RoomGateHook, 5);
    g_objDelete = VA_OBJ_DELETE + g_delta;
    int n = 0;
    for (const auto& c : kDebrisDeletes)
        if (DebrisCallsTo(c.va, c.target)) { WriteCall(c.va, &DebrisDeleteHook, 5); ++n; }
    if (DebrisCallsTo(VA_VANISH_CALL, VA_VANISH_DEBRIS)) WriteCall(VA_VANISH_CALL, &VanishDebrisHook, 5);
    if (Matches("DebrisSlotReset", VA_DEBRIS_SLOT_RESET, kDebrisSlotResetOrig, sizeof kDebrisSlotResetOrig) &&
        DebrisCallsTo(VA_DEBRIS_MGR_CALL, VA_DEBRIS_MGR_UPDATE))
        WriteCall(VA_DEBRIS_MGR_CALL, &DebrisManagerHook, 5);
    Log("Debris: kept pieces stay when out of view (%d calls).", n);
}

// "Kill all enemies (and let their pieces finish)" objectives: the EmSet update 0xca7b20 sets a group's
// done flag G+0x654 only when no slot still owns a debris group (counted at [esp+0x14]). Kept pieces and
// kept bodies never release theirs, so those objectives would never complete. 0xca7bff "JNE skip" is
// removed so the group completes as soon as all its waves are done (vanilla waits a few seconds for
// the pieces to explode first).
static const uintptr_t VA_EMSET_DEBRIS_GATE = 0x00CA7BFB;   // CMP [ESP+0x14],EBX; JNE +0x0F
static const uint8_t   kEmSetGateOrig[] = { 0x39, 0x5C, 0x24, 0x14, 0x75, 0x0F };
static void UnblockDebrisObjectives()
{
    static bool done = false;
    if (done) return;
    done = true;
    // Zandatsu exclusion (shared by kept pieces and kept bodies).
    if (Matches("ZanRegister", VA_ZAN_REGISTER, kZanRegisterOrig, sizeof kZanRegisterOrig)) {
        g_zanResume = VA_ZAN_REGISTER + g_delta + sizeof kZanRegisterOrig;
        WriteJmp(VA_ZAN_REGISTER, &ZanRegisterHook, sizeof kZanRegisterOrig);
        Log("Debris: zandatsu targets are excluded from kept pieces/bodies.");
    } else Log("Debris: zandatsu register not matched; grabbed pieces may hang in the air.");
    if (!Matches("EmSetDebrisGate", VA_EMSET_DEBRIS_GATE, kEmSetGateOrig, sizeof kEmSetGateOrig)) {
        Log("Debris: objective gate not matched; 'finish debris' objectives may wait for kept pieces.");
        return;
    }
    const uint8_t nops[2] = { 0x90, 0x90 };
    WriteBytes(VA_EMSET_DEBRIS_GATE + 4, nops, sizeof nops);
    Log("Debris: kill-all objectives no longer wait for kept pieces/bodies.");
}

static void InstallDebris(const char* ini)
{
    g_keepCuts = GetPrivateProfileIntA("Debris", "KeepLastCuts", cfg::kKeepLastCuts, ini);
    if (g_keepCuts <= 0) { Log("Debris: unchanged (KeepLastCuts=0)."); return; }
    if (g_keepCuts > (int)_countof(g_events)) g_keepCuts = (int)_countof(g_events);
    g_logDebris = GetPrivateProfileIntA("Debris", "LogDebris", cfg::kLogDebris, ini);

    bool ok = Matches("DebrisPiece", VA_DEBRIS_PIECE, kDebrisPieceOrig, sizeof kDebrisPieceOrig);
    ok &= Matches("DebrisGroup", VA_DEBRIS_GROUP, kDebrisGroupOrig, sizeof kDebrisGroupOrig);
    ok &= Matches("DebrisReduce", VA_DEBRIS_REDUCE, kDebrisReduceOrig, sizeof kDebrisReduceOrig);
    for (uintptr_t va : VA_DEBRIS_ACTOR_CALLS) {
        const uint8_t* p = At<uint8_t>(va);
        if (p[0] != 0xE8 || va + g_delta + 5 + *reinterpret_cast<const int32_t*>(p + 1) != VA_DEBRIS_PRE_FN + g_delta) {
            Log("Signature mismatch at DebrisActor (0x%08X).", (unsigned)(va + g_delta));
            ok = false;
        }
    }
    if (!ok) { Log("Debris: signatures do not match. Not applied."); return; }

    QueryPerformanceFrequency(&g_freq);
    g_debrisCont = VA_DEBRIS_CONT + g_delta;
    g_debrisSkip = VA_DEBRIS_SKIP + g_delta;
    g_grpCont = VA_DEBRIS_GRP_CONT + g_delta;
    g_grpSkip = VA_DEBRIS_GRP_SKIP + g_delta;
    g_redCont = VA_DEBRIS_RED_CONT + g_delta;
    WriteJmp(VA_DEBRIS_PIECE, &DebrisPieceHook, sizeof kDebrisPieceOrig);
    WriteJmp(VA_DEBRIS_GROUP, &DebrisGroupHook, sizeof kDebrisGroupOrig);
    WriteJmp(VA_DEBRIS_REDUCE, &DebrisReduceHook, sizeof kDebrisReduceOrig);
    g_debrisPreFn = VA_DEBRIS_PRE_FN + g_delta;
    for (uintptr_t va : VA_DEBRIS_ACTOR_CALLS) WriteCall(va, &DebrisActorHook, 5);
    Log("Debris: keeping the pieces of the last %d cut(s) (objects + 3 enemy-part types).", g_keepCuts);
    InstallDebrisDeletes();
    const uint8_t* vs = At<uint8_t>(VA_EM0600_VTSET);
    if (vs[0] == 0xC7 && vs[1] == 0x06 && *reinterpret_cast<const uint32_t*>(vs + 2) == VA_EM0600_VTABLE + g_delta) {
        g_em0600Vt = VA_EM0600_VTABLE + g_delta;
        g_em0600Cont = VA_EM0600_VTSET + g_delta + 6;
        WriteJmp(VA_EM0600_VTSET, &Em0600CtorHook, 6);
        Log("Debris: pieces are not kept during the EXCELSUS fight.");
    } else {
        Log("Signature mismatch at Em0600Ctor (0x%08X). Pieces are kept during the EXCELSUS fight too.", (unsigned)(VA_EM0600_VTSET + g_delta));
    }
    UnblockDebrisObjectives();
}


// ---------------------------------------------------------------------------
// Persistent corpses: keep the bodies of the last N killed enemies. See docs/RESEARCH.md section 15.
// After the death animation each enemy type calls its "vanish" function (explosion effect + sound +
// hide), then deletes the object 180 frames later. We skip vanish for the last N bodies and rewind
// the death state step so the same code (and our check) runs again next frame. When a body is pushed
// out of the ring, its next vanish call goes through and it disappears as usual.
// Stored pointers are only compared, never dereferenced.
// ---------------------------------------------------------------------------
static const uintptr_t VA_VANISH_0010 = 0x00B346D0; // Em0010 (cyborg soldier): thiscall(int), RET 4
static const uintptr_t VA_VANISH_0030 = 0x00B67710; // Em0030: thiscall(), RET
struct CorpseSite { uintptr_t va; int kind; int mode; };
// kind 0 = Em0010, 1 = Em0030. mode: 1 = step := 2, 2 = step := 0, 3 = step -= 1 (an INC follows),
// 4 = step -= EBX (an ADD [step],EBX follows).
static const CorpseSite kCorpseSites[] = {
    { 0x00B3F668, 0, 1 },
    { 0x00B3F8C7, 0, 1 },
    { 0x00B3F9B8, 0, 2 },
    { 0x00B35ABA, 0, 3 },
    { 0x00B6D1EF, 1, 3 },
    { 0x00B6D3EE, 1, 4 },
    { 0x00B6DBA6, 1, 3 },
};

static void*   g_corpses[8];
static void*   g_corpseOwner[8];     // [body+0x4F0] when it was kept: another one there = a new enemy at an old address
static int     g_keepCorpses = 0, g_corpseCount = 0, g_corpseNewest = -1, g_logCorpses = 0;
static void*   g_corpseReleased[32];
static int     g_corpseRelCount = 0;
static SRWLOCK g_corpseLock = SRWLOCK_INIT;
// Bodies that a scene change took away never ask to vanish, so they stay in this list. When it is full, the oldest goes.
static void CorpseReleased(void* obj)
{
    const int cap = int(_countof(g_corpseReleased));
    if (g_corpseRelCount == cap) memmove(g_corpseReleased, g_corpseReleased + 1, --g_corpseRelCount * sizeof g_corpseReleased[0]);
    g_corpseReleased[g_corpseRelCount++] = obj;
}

extern "C" {
    uintptr_t g_vanish0010 = 0, g_vanish0030 = 0;
}

static int g_keepGekko = 0;   // [Debris] KeepGekko: 0 = GEKKOs (Em0030) explode and vanish as in vanilla

// Em0010's vanish also takes the enemy out of the combat bookkeeping before deleting it:
// 0x00c4d1a0 (ECX = 0x01beb908, handle [+0x4F0], 0) marks it inactive in the combat manager's list,
// and 0x00b2e550 (ECX = enemy) makes the player drop it as a target. Skipping vanish skipped these, so
// kept bodies still counted as fighting enemies: the alert never ended and scripted waves (the rising
// platform in R-01) never came. They are done once when a body starts being kept.
static const uintptr_t VA_COMBAT_MGR   = 0x01BEB908;
static const uintptr_t VA_COMBAT_SET   = 0x00C4D1A0;   // thiscall(handle, value), RET 8
static const uintptr_t VA_DROP_TARGET  = 0x00B2E550;   // thiscall(), RET
static const uintptr_t VA_VANISH_REG   = 0x00B347C6;   // MOV ECX,[ESI+4F0]; PUSH 0; PUSH ECX; MOV ECX,mgr; CALL
static const uint8_t   kCombatSetOrig[]  = { 0x83, 0x7C, 0x24, 0x04, 0x00, 0x56, 0x8B, 0xF1 };
static const uint8_t   kDropTargetOrig[] = { 0x56, 0x57, 0x8B, 0xF9, 0x8D, 0x8F, 0x94, 0x10, 0x00, 0x00 };
typedef void (__thiscall* CombatSetFn)(void*, uint32_t, int);
typedef void (__thiscall* DropTargetFn)(void*);
static CombatSetFn  g_combatSet = nullptr;
static DropTargetFn g_dropTarget = nullptr;

// Lets every kept body go: its next vanish call runs (RoomGateCheck). Returns how many there were.
static int ReleaseKeptBodies()
{
    AcquireSRWLockExclusive(&g_corpseLock);
    const int n = g_corpseCount;
    for (int k = 0; k < n; ++k) {
        CorpseReleased(g_corpses[(g_corpseNewest - k + _countof(g_corpses)) % _countof(g_corpses)]);
    }
    g_corpseCount = 0;
    ReleaseSRWLockExclusive(&g_corpseLock);
    return n;
}
static bool AnyKeptBody() { return g_corpseCount > 0; }

static void CorpseUnregister(uint8_t* obj)
{
    if (!g_combatSet || !g_dropTarget) return;
    g_combatSet(At<void>(VA_COMBAT_MGR), *reinterpret_cast<uint32_t*>(obj + 0x4F0), 0);
    g_dropTarget(obj);
}

// Returns 1 to skip the vanish call (body is kept), 0 to let it run.
extern "C" int __cdecl CorpseKeep(uint8_t* obj, int site, int ebxValue)
{
    const CorpseSite& cs = kCorpseSites[site];
    if (cs.kind == 1 && !g_keepGekko) return 0;                                          // GEKKO: explode
    if (cs.kind == 0 && (*reinterpret_cast<uint32_t*>(obj + 0xDD4) & 0x100)) return 0;  // special death
    if (cs.kind == 1 && *reinterpret_cast<uint32_t*>(obj + 0xA50) == 0) return 0;        // instant vanish
    if (DebrisIsZandatsuGroup(*reinterpret_cast<uint32_t*>(obj + 0x83C))) return 0;      // zandatsu target

    AcquireSRWLockExclusive(&g_corpseLock);
    struct Unlock { ~Unlock() { ReleaseSRWLockExclusive(&g_corpseLock); } } unlock;

    for (int i = 0; i < g_corpseRelCount; ++i)
        if (g_corpseReleased[i] == obj) {           // pushed out earlier: vanish now, forget it
            memmove(g_corpseReleased + i, g_corpseReleased + i + 1, (--g_corpseRelCount - i) * sizeof g_corpseReleased[0]);   // in order
            return 0;
        }
    bool kept = false;
    void* const owner = *reinterpret_cast<void**>(obj + 0x4F0);
    for (int k = 0; k < g_corpseCount && !kept; ++k) {
        const int at = (g_corpseNewest - k + _countof(g_corpses)) % _countof(g_corpses);
        if (g_corpses[at] != obj) continue;
        kept = true;
        if (g_corpseOwner[at] != owner) {           // the old body went with its scene; this one has to leave the fight as well
            g_corpseOwner[at] = owner;
            if (g_logCorpses) Log("corpse: %p is a new enemy at an old address", obj);
            if (cs.kind == 0) CorpseUnregister(obj);
        }
    }
    if (!kept) {
        if (g_corpseCount == g_keepCorpses) {       // release the oldest
            void* old = g_corpses[(g_corpseNewest - (g_corpseCount - 1) + _countof(g_corpses)) % _countof(g_corpses)];
            --g_corpseCount;
            CorpseReleased(old);
            if (g_logCorpses) Log("corpse: release %p", old);
        }
        g_corpseNewest = (g_corpseNewest + 1) % _countof(g_corpses);
        g_corpses[g_corpseNewest] = obj;
        g_corpseOwner[g_corpseNewest] = owner;
        ++g_corpseCount;
        if (g_logCorpses) Log("corpse: keep %p (%s, site %d)", obj, cs.kind == 0 ? "Em0010" : "Em0030", site);
        if (cs.kind == 0) CorpseUnregister(obj);
    }
    int32_t& step = *reinterpret_cast<int32_t*>(obj + 0x61C);
    switch (cs.mode) {
    case 1: step = 2; break;
    case 2: step = 0; break;
    case 3: step -= 1; break;
    case 4: step -= ebxValue; break;
    }
    *reinterpret_cast<int32_t*>(obj + 0x6BC) = 1;     // EmSet: not counted as alive (waves continue)
    return 1;
}

extern "C" __declspec(naked) void CorpseStub0()
{
    __asm {
        push  ecx
        push  edx
        push  ebx
        push  0
        push  esi
        call  CorpseKeep
        add   esp, 12
        pop   edx
        pop   ecx
        test  eax, eax
        jnz   skip
        jmp   dword ptr [g_vanish0010]
    skip:
        ret   4
    }
}

extern "C" __declspec(naked) void CorpseStub1()
{
    __asm {
        push  ecx
        push  edx
        push  ebx
        push  1
        push  esi
        call  CorpseKeep
        add   esp, 12
        pop   edx
        pop   ecx
        test  eax, eax
        jnz   skip
        jmp   dword ptr [g_vanish0010]
    skip:
        ret   4
    }
}

extern "C" __declspec(naked) void CorpseStub2()
{
    __asm {
        push  ecx
        push  edx
        push  ebx
        push  2
        push  esi
        call  CorpseKeep
        add   esp, 12
        pop   edx
        pop   ecx
        test  eax, eax
        jnz   skip
        jmp   dword ptr [g_vanish0010]
    skip:
        ret   4
    }
}

extern "C" __declspec(naked) void CorpseStub3()
{
    __asm {
        push  ecx
        push  edx
        push  ebx
        push  3
        push  esi
        call  CorpseKeep
        add   esp, 12
        pop   edx
        pop   ecx
        test  eax, eax
        jnz   skip
        jmp   dword ptr [g_vanish0010]
    skip:
        ret   4
    }
}

extern "C" __declspec(naked) void CorpseStub4()
{
    __asm {
        push  ecx
        push  edx
        push  ebx
        push  4
        push  esi
        call  CorpseKeep
        add   esp, 12
        pop   edx
        pop   ecx
        test  eax, eax
        jnz   skip
        jmp   dword ptr [g_vanish0030]
    skip:
        ret
    }
}

extern "C" __declspec(naked) void CorpseStub5()
{
    __asm {
        push  ecx
        push  edx
        push  ebx
        push  5
        push  esi
        call  CorpseKeep
        add   esp, 12
        pop   edx
        pop   ecx
        test  eax, eax
        jnz   skip
        jmp   dword ptr [g_vanish0030]
    skip:
        ret
    }
}

extern "C" __declspec(naked) void CorpseStub6()
{
    __asm {
        push  ecx
        push  edx
        push  ebx
        push  6
        push  esi
        call  CorpseKeep
        add   esp, 12
        pop   edx
        pop   ecx
        test  eax, eax
        jnz   skip
        jmp   dword ptr [g_vanish0030]
    skip:
        ret
    }
}

static void (*const kCorpseStubs[])() = { CorpseStub0, CorpseStub1, CorpseStub2, CorpseStub3, CorpseStub4, CorpseStub5, CorpseStub6 };

static void InstallCorpses(const char* ini)
{
    g_keepCorpses = GetPrivateProfileIntA("Debris", "KeepCorpses", cfg::kKeepCorpses, ini);
    if (g_keepCorpses <= 0) { Log("Corpses: unchanged (KeepCorpses=0)."); return; }
    if (g_keepCorpses > (int)_countof(g_corpses)) g_keepCorpses = (int)_countof(g_corpses);
    g_logCorpses = GetPrivateProfileIntA("Debris", "LogDebris", cfg::kLogDebris, ini);
    for (const CorpseSite& cs : kCorpseSites) {
        const uint8_t* p = At<uint8_t>(cs.va);
        const uintptr_t want = (cs.kind == 0 ? VA_VANISH_0010 : VA_VANISH_0030) + g_delta;
        if (p[0] != 0xE8 || cs.va + g_delta + 5 + *reinterpret_cast<const int32_t*>(p + 1) != want) {
            Log("Signature mismatch at Corpse call (0x%08X). Corpses not applied.", (unsigned)(cs.va + g_delta));
            return;
        }
    }
    g_vanish0010 = VA_VANISH_0010 + g_delta;
    g_vanish0030 = VA_VANISH_0030 + g_delta;
    const uint8_t* reg = At<uint8_t>(VA_VANISH_REG);
    if (Matches("CombatSet", VA_COMBAT_SET, kCombatSetOrig, sizeof kCombatSetOrig) &&
        Matches("DropTarget", VA_DROP_TARGET, kDropTargetOrig, sizeof kDropTargetOrig) &&
        reg[9] == 0xB9 && *reinterpret_cast<const uint32_t*>(reg + 10) == VA_COMBAT_MGR + g_delta) {
        g_combatSet = reinterpret_cast<CombatSetFn>(VA_COMBAT_SET + g_delta);
        g_dropTarget = reinterpret_cast<DropTargetFn>(VA_DROP_TARGET + g_delta);
    } else {
        Log("Corpses: combat bookkeeping not matched. Bodies not kept (they would block alerts and waves).");
        return;
    }
    for (size_t i = 0; i < _countof(kCorpseSites); ++i) WriteCall(kCorpseSites[i].va, reinterpret_cast<const void*>(kCorpseStubs[i]), 5);
    Log("Corpses: keeping the last %d enemy bodies (Em0010, Em0030 GEKKO only with KeepGekko=1; %u vanish calls).", g_keepCorpses, (unsigned)_countof(kCorpseSites));
    UnblockDebrisObjectives();
}

// GEKKO (Em0030, "em0030_gekko") is large: cut into many pieces it costs frame time, and the
// pieces block the way. Unless [Debris] KeepGekko=1, its vanish (end of the death animation, where
// it explodes) first drops its debris group from the kept cuts, as for a zandatsu target, so its
// pieces explode with it as in vanilla. Entry detour of 0xb67710: FLDZ; PUSH ESI; SUB ESP,8.
static const uint8_t kVanish0030Orig[] = { 0xD9, 0xEE, 0x56, 0x83, 0xEC, 0x08 };
extern "C" {
    uintptr_t g_vanish0030Resume = 0;
    void __cdecl GekkoVanish(uint8_t* obj) { DebrisNoteZandatsu(*reinterpret_cast<uint32_t*>(obj + 0x83C)); }
}
extern "C" __declspec(naked) void GekkoVanishHook()
{
    __asm {
        push  ecx
        push  edx
        push  ecx
        call  GekkoVanish
        add   esp, 4
        pop   edx
        pop   ecx
        fldz
        push  esi
        sub   esp, 8
        jmp   dword ptr [g_vanish0030Resume]
    }
}

static void InstallGekko(const char* ini)
{
    g_keepGekko = GetPrivateProfileIntA("Debris", "KeepGekko", cfg::kKeepGekko, ini);
    if (g_keepGekko || g_keepCuts <= 0) return;   // corpses alone: CorpseKeep already lets GEKKOs vanish
    if (!Matches("Vanish0030", VA_VANISH_0030, kVanish0030Orig, sizeof kVanish0030Orig)) {
        Log("GEKKO: signature mismatch; their pieces are kept like others.");
        return;
    }
    g_vanish0030Resume = VA_VANISH_0030 + g_delta + sizeof kVanish0030Orig;
    WriteJmp(VA_VANISH_0030, &GekkoVanishHook, sizeof kVanish0030Orig);
    Log("GEKKO: bodies and pieces explode as in vanilla (KeepGekko=0).");
}

// Crash guard (2026-12-09 crash, exe+0x4F1603): when the P610 phase script gets "P610_BOSS" (0xd5b9f0, vtable of
// class P610) it walks every object of type 0xd0034 / 0xd0035 and calls a method on its part [obj+0x7b0] with no
// null check. One such object had no part (probably cut: G), so 0x8f1600 read a vtable from address 0.
// The guard skips only that call when the part is gone; the rest of the loop (hit sphere at the object) still runs.
// Original at 0xd5ba75: MOV ECX,[EAX+0x7B0]; PUSH 0x20; CALL 0x8F1600 (thiscall, RET 4).
static const uintptr_t VA_P610_PART = 0x00D5BA75;
static const uint8_t kP610PartOrig[] = { 0x8B, 0x88, 0xB0, 0x07, 0x00, 0x00, 0x6A, 0x20, 0xE8 };
static const uintptr_t VA_P610_PART_CALLEE = 0x008F1600;
extern "C" {
    uintptr_t g_p610Callee = 0, g_p610Resume = 0;
}
extern "C" __declspec(naked) void P610PartHook()
{
    __asm {
        mov   ecx, dword ptr [eax + 0x7B0]
        test  ecx, ecx
        jz    gone
        push  0x20
        call  dword ptr [g_p610Callee]
        jmp   dword ptr [g_p610Resume]
    gone:
        lock inc dword ptr [g_p610Skips]
        jmp   dword ptr [g_p610Resume]
    }
}

static void InstallCrashGuards()
{
    const uint8_t* p = At<uint8_t>(VA_P610_PART);
    // rel32 is position-independent: site + 13 + rel gives the callee in the same (preferred-base) terms as the site.
    const uint32_t callTarget = uint32_t(VA_P610_PART + 13 + *reinterpret_cast<const int32_t*>(p + 9));
    if (Matches("P610Part", VA_P610_PART, kP610PartOrig, sizeof kP610PartOrig) && callTarget == VA_P610_PART_CALLEE) {
        g_p610Callee = VA_P610_PART_CALLEE + g_delta;
        g_p610Resume = VA_P610_PART + g_delta + 13;
        WriteJmp(VA_P610_PART, &P610PartHook, 13);
        Log("Crash guard: P610 boss start skips objects that lost their parts.");
    } else Log("Crash guard: P610 signature not matched, not applied.");
}

#include "photomode.inl"
#include "weaponswitch.inl"
#include "shake.inl"
#include "physsleep.inl"
#include "cheats.inl"
#include "buttonicons.inl"
#include "movieaspect.inl"
#include "titlemovie.inl"
#include "viewfrustum.inl"
#include "widelayers.inl"
#include "padinput.inl"
#include "padguard.inl"
#include "eyeadapt.inl"
#include "framecounter.inl"
#include "inputwindow.inl"
#include "camfollow.inl"
#include "timesteps.inl"
#include "intcounters.inl"
#include "uicounters.inl"
#include "effectfade.inl"
#include "bloodstains.inl"
#include "skips.inl"
#include "rushblock.inl"
#include "moretimers.inl"
#include "moresteps.inl"
#include "stepspeed.inl"
#include "movespeed.inl"
#include "turnspeed.inl"
#include "screeneffects.inl"
#include "groundcontact.inl"
#include "primheap.inl"
#include "lockon.inl"
#include "uicurves.inl"
#include "resultscreens.inl"
#include "easepow.inl"
#include "cameraease.inl"
static void LogLumaStats() { Log("  eye adaptation: %d reads, %.2f ms each", g_lumaReads, g_lumaReads ? g_lumaMs / g_lumaReads : 0.0); g_lumaReads = 0; g_lumaMs = 0; }

// For the frame-time log. 0x00CBC8F0 shows a QTE prompt and sets the flag; 0x00CBC9C0 hides it (RESEARCH 24).
static int StatScene()
{
    static const uintptr_t VA_PROMPT_ON = 0x01DC1274, VA_PROMPT_OPERAND = 0x00CBC8F7;
    static const bool known = *At<uint32_t>(VA_PROMPT_OPERAND) == uint32_t(VA_PROMPT_ON + g_delta);
    if (known && *At<int>(VA_PROMPT_ON)) return 2;
    return g_worldSlow ? 1 : 0;
}
static int KeptPieces()   // read without the lock: only a number for the log
{
    DebrisGuard guard;
    int n = 0;
    for (int k = 0; k < g_evCount && k < int(_countof(g_events)); ++k)   // the ring: the newest event and the ones before it
        n += g_events[(g_evNewest - k + int(_countof(g_events))) % int(_countof(g_events))].n;
    return n;
}

// Logs which XInput slots have a controller, at start and whenever that changes (checked every 2 s on
// the main thread). A DualSense used natively (padinput.inl) is slot 0.
static void TracePads()
{
    static DWORD last = 0;
    static int lastMask = -1;
    const DWORD now = GetTickCount();
    if (lastMask >= 0 && now - last < 2000) return;
    last = now;
    if (!g_xinputGet) {
        if (HMODULE xi = GetModuleHandleA("XINPUT1_3.dll"))
            g_xinputGet = reinterpret_cast<XInputGetStateFn>(GetProcAddress(xi, "XInputGetState"));
        if (!g_xinputGet) return;
    }
    int mask = 0;
    uint8_t state[16];
    for (DWORD i = 0; i < 4; ++i)
        if (g_xinputGet(i, state) == ERROR_SUCCESS) mask |= 1 << i;
    if (mask == lastMask) return;
    lastMask = mask;
    if (PadNativeActive()) Log("Controllers: DualSense, native.");
    else if (!mask) Log("Controllers: no XInput controller connected.");
    else Log("Controllers: XInput slots%s%s%s%s connected.", mask & 1 ? " 0" : "", mask & 2 ? " 1" : "", mask & 4 ? " 2" : "", mask & 8 ? " 3" : "");
}

static void Install()
{
    uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));
    g_delta = base - kPreferredBase;

    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto nt  = reinterpret_cast<IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
    if (nt->FileHeader.TimeDateStamp != kTimeDateStamp) {
        Log("Unsupported exe (TimeDateStamp 0x%08lX). No patches applied.", nt->FileHeader.TimeDateStamp);
        return;
    }

    char* ini = g_ini;
    _snprintf_s(g_ini, _TRUNCATE, "%s%s", g_dir, cfg::kIniName);
    if (GetFileAttributesA(g_ini) == INVALID_FILE_ATTRIBUTES) {   // migrate settings from the old name
        char legacy[MAX_PATH];
        _snprintf_s(legacy, _TRUNCATE, "%s%s", g_dir, cfg::kLegacyIniName);
        if (CopyFileA(legacy, g_ini, TRUE)) Log("Settings migrated from %s to %s.", cfg::kLegacyIniName, cfg::kIniName);
    }
    if (!GetPrivateProfileIntA("General", "Enabled", 1, ini)) { Log("Disabled in %s.", cfg::kIniName); return; }

    InstallDisplay(ini);
    InstallFullscreenRate(ini);
    InstallVertPlus();
    if (g_displayOn) InstallHudAspect(ini);
    InstallPrimHeap(ini, g_renderW, g_renderH);
    InstallLockOn(ini);
    if (g_displayOn) InstallMovieAspect();
    InstallTitleMovie(ini);
    if (g_displayOn) InstallViewFrustum();
    if (g_displayOn) InstallWideLayers();
    InstallDebris(ini);
    InstallCorpses(ini);
    InstallGekko(ini);
    InstallCrashGuards();
    InstallPadGuard();
    InstallPhysSleep();
    InstallInputRepeat();
    InstallPhotoMode(ini);
    InstallWeaponSwitch(ini);
    InstallCheats();
    InstallShake();
    InstallScreenEffects(ini);
    InstallButtonIcons(ini);
    InstallPadInput(ini);
    InstallLogoSkip(ini);
    InstallSkips(ini);

    bool ok = Matches("Limiter", VA_LIMITER, kLimiterOrig, sizeof kLimiterOrig);
    ok &= Matches("Clamp", VA_CLAMP_SITE, kClampOrig, sizeof kClampOrig);
    ok &= Matches("Fixed", VA_FIXED_SITE, kFixedOrig, sizeof kFixedOrig);
    ok &= PresentMatches();
    if (!ok) {
        Log("Frame-rate signatures do not match (base=0x%08X). No frame-rate patches applied.", (unsigned)base);
        return;
    }
    if (!GetPrivateProfileIntA("General", "HighFrameRate", 1, ini)) { Log("Frame-rate patches disabled (HighFrameRate=0)."); return; }
    g_targetFps = cfg::ClampFps(GetPrivateProfileIntA("General", "TargetFPS", cfg::kTargetFps, ini));
    g_menuFps = GetPrivateProfileIntA("General", "MenuFPS", cfg::kMenuFps, ini);
    g_menuFollows = g_menuFps == 0;
    if (g_menuFollows) g_menuFps = g_targetFps;
    if (g_menuFps < cfg::kMinMenuFps) g_menuFps = cfg::kMinMenuFps;
    if (g_menuFps > cfg::kMaxFps) g_menuFps = cfg::kMaxFps;
    g_toggleKey = GetPrivateProfileIntA("General", "ToggleKey", cfg::kToggleKey, ini);
    g_presetKey = GetPrivateProfileIntA("General", "PresetKey", cfg::kPresetKey, ini);
    g_logStats = GetPrivateProfileIntA("General", "LogStats", 1, ini);
    g_logInput = GetPrivateProfileIntA("General", "LogInput", 0, ini);

    QueryPerformanceFrequency(&g_freq);
    g_present = reinterpret_cast<PresentFn>(VA_PRESENT + g_delta);
    g_clampResume = VA_CLAMP_RESUME + g_delta;
    g_fixedResume = VA_FIXED_RESUME + g_delta;
    ApplyMode();

    WriteJmp(VA_CLAMP_SITE, &ClampHook, sizeof kClampOrig);
    WriteJmp(VA_FIXED_SITE, &FixedHook, sizeof kFixedOrig);
    WriteJmp(VA_LIMITER, &LimiterHook, sizeof kLimiterOrig);
    g_limiterOn = true;
    if (GetPrivateProfileIntA("General", "PreciseFrameTime", 1, ini) &&
        Matches("FrameDelta", VA_FRAME_DELTA, kFrameDeltaOrig, sizeof kFrameDeltaOrig)) {
        g_frameDeltaResume = VA_FRAME_DELTA_RESUME + g_delta;
        WriteJmp(VA_FRAME_DELTA, &FrameDeltaHook, sizeof kFrameDeltaOrig);
        Log("Frame time: measured with double-precision QPC (no float drift in long sessions).");
    }
    if (GetPrivateProfileIntA("Fixes", "CameraTurnFix", 1, ini) &&
        Matches("CamPitch", VA_CAM_PITCH, kCamTurnOrig, sizeof kCamTurnOrig) &&
        Matches("CamYaw", VA_CAM_YAW, kCamTurnOrig, sizeof kCamTurnOrig)) {
        g_camPitchResume = VA_CAM_PITCH_RESUME + g_delta;
        g_camYawResume = VA_CAM_YAW_RESUME + g_delta;
        WriteJmp(VA_CAM_PITCH, &CamPitchHook, sizeof kCamTurnOrig);
        WriteJmp(VA_CAM_YAW, &CamYawHook, sizeof kCamTurnOrig);
        Log("Camera: stick turn speed scaled to real time.");
    }
    Log("Patched: TargetFPS=%d MenuFPS=%d minMult=%.3f ToggleKey=0x%02X PresetKey=0x%02X base=0x%08X",
        g_targetFps, g_menuFps, g_minMult, g_toggleKey, g_presetKey, (unsigned)base);

    // Menu model viewers (stick turns the model): same turn speed at any frame rate. The step follows
    // g_uiScale (moretimers.inl), not the bare multiplier: that is in 60 Hz units on the variable path of the 30 fps mode.
    {
        bool spinOk = true;
        const uint32_t constAddr = uint32_t(VA_VIEWER_STEP_CONST + g_delta);
        for (const auto& s : VA_VIEWER_SPIN) {
            const uint8_t* p = At<uint8_t>(s.va);
            if (!(p[0] == 0xD8 && p[1] == s.modrm && *reinterpret_cast<const uint32_t*>(p + 2) == constAddr)) {
                Log("Signature mismatch at ViewerSpin (0x%08X): %02X %02X %08X", (unsigned)(s.va + g_delta), p[0], p[1],
                    *reinterpret_cast<const uint32_t*>(p + 2));
                spinOk = false;
            }
        }
        if (spinOk) {
            const uint32_t stepAddr = uint32_t(reinterpret_cast<uintptr_t>(&g_viewerStep));
            for (const auto& s : VA_VIEWER_SPIN) WriteBytes(s.va + 2, &stepAddr, sizeof stepAddr);
            Log("Menu model viewers: turn speed scaled to real time (%u sites).", (unsigned)_countof(VA_VIEWER_SPIN));
        }
    }

    InstallEyeAdapt(ini);
    InstallFrameCounter(ini);

    // Depends on LimiterHook updating g_qteDecay / g_ticks60 every frame.
    InstallQte(ini);
    InstallRushBlock(ini);
    InstallSlowMo(ini);
    InstallInputWindow(ini);
    InstallCamFollow(ini);
    InstallTimeSteps(ini);
    InstallIntCounters(ini);
    InstallUiCounters(ini);
    InstallUiCurves(ini);
    InstallResultScreens(ini);
    InstallMoreTimers(ini);
    InstallGroundContact(ini);
    InstallEasePow(ini);
    InstallCameraEase(ini);
    InstallMoreSteps(ini);
    InstallStepSpeed(ini);
    InstallMoveSpeed(ini);
    InstallTurnSpeed(ini);
    InstallJump(ini);
    InstallBlade(ini);
    InstallEffects(ini);
    InstallEffectFade(ini);
    InstallBloodStains(ini);
    InstallTitleFps(ini);
}

// ---------------------------------------------------------------------------
// dinput8 proxy
// ---------------------------------------------------------------------------
typedef HRESULT (WINAPI* DirectInput8CreateFn)(HINSTANCE, DWORD, REFIID, LPVOID*, void*);

extern "C" HRESULT WINAPI Proxy_DirectInput8Create(HINSTANCE inst, DWORD ver, REFIID riid, LPVOID* out, void* outer)
{
    static DirectInput8CreateFn real = nullptr;
    if (!real) {
        char path[MAX_PATH];
        UINT n = GetSystemDirectoryA(path, MAX_PATH);
        strcpy_s(path + n, MAX_PATH - n, "\\dinput8.dll");
        HMODULE h = LoadLibraryA(path);
        if (h) real = reinterpret_cast<DirectInput8CreateFn>(GetProcAddress(h, "DirectInput8Create"));
        if (!real) { Log("Could not load system dinput8.dll"); return E_FAIL; }
    }
    return real(inst, ver, riid, out, outer);
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        DWORD n = GetModuleFileNameA(nullptr, g_dir, MAX_PATH);
        while (n > 0 && g_dir[n - 1] != '\\') --n;
        g_dir[n] = '\0';
        {   // keep the log small: past 1 MB the old one is kept as hfblade.old.log
            char path[MAX_PATH], old[MAX_PATH];
            _snprintf_s(path, _TRUNCATE, "%s%s", g_dir, cfg::kLogName);
            _snprintf_s(old, _TRUNCATE, "%s%s", g_dir, cfg::kOldLogName);
            WIN32_FILE_ATTRIBUTE_DATA fa;
            if (GetFileAttributesExA(path, GetFileExInfoStandard, &fa) && (fa.nFileSizeHigh || fa.nFileSizeLow > (DWORD)cfg::kLogMaxBytes))
                MoveFileExA(path, old, MOVEFILE_REPLACE_EXISTING);
            SYSTEMTIME t; GetLocalTime(&t);
            Log("---- HF Blade %s, %04d-%02d-%02d ----", cfg::kVersion, t.wYear, t.wMonth, t.wDay);
        }
        Install();
    } else if (reason == DLL_PROCESS_DETACH) ds::Shutdown();   // lets go of the DualSense triggers
    return TRUE;
}
