// HF Blade: settings shared by the mod DLL and the launcher (hfblade.ini). Keep both in sync through here.
#pragma once
#include "version.h"

namespace cfg {

static const char kIniName[] = "hfblade.ini";
static const char kLegacyIniName[] = "mgr-hfr.ini";   // pre-rename name, migrated on first run
static const char kLogName[] = "hfblade.log";
static const char kOldLogName[] = "hfblade.old.log";   // the previous log once it passes kLogMaxBytes
static const long kLogMaxBytes = 1024 * 1024;
static const char kVersion[] = HFB_VERSION_STR;   // version.h

// Frame-rate presets offered by the launcher and cycled in game with PresetKey.
static const int kPresets[] = { 60, 90, 120, 144, 165, 240, 360 };
static const int kPresetCount = int(sizeof kPresets / sizeof kPresets[0]);

static const int kMinFps = 30, kMaxFps = 360;   // TargetFPS range. Below 60 only from the launcher or the ini, not with PresetKey
static const int kLowFps = 30;                  // the launcher's choice below the presets
static const int kMinMenuFps = 30;              // MenuFPS range: 30..kMaxFps, 0 = same as TargetFPS

// Defaults ([section] key).
static const int kTargetFps    = 120;   // [General] TargetFPS
static const int kMenuFps      = 0;     // [General] MenuFPS (0 = follow TargetFPS)
static const int kToggleKey    = 0x78;  // [General] ToggleKey, F9: HFR <-> original 60/30 fps
static const int kPresetKey    = 0x77;  // [General] PresetKey, F8: next FPS preset
static const int kLogStats     = 1;     // [General] LogStats
static const int kLogInput     = 0;     // [General] LogInput
static const int kHighFrameRate = 1;    // [General] HighFrameRate
static const int kSkipLogos     = 0;    // [General] SkipLogos
static const int kSkipTitleEye  = 0;    // [General] SkipTitleEye
static const int kSkipCredits   = 0;    // [General] SkipCredits
static const int kEyeAdaptFix  = 1;     // [General] EyeAdaptFix: eye adaptation in real time, without waiting for the graphics card
static const int kQteFix       = 1;     // [Fixes] QteFix
static const int kQteEase      = 60;    // [Fixes] QteEase, percent 10..100
static const int kSlowMoFix    = 1;     // [Fixes] SlowMoFix: timed slow-downs and hit-stop in real time
static const int kJumpFix      = 1;     // [Fixes] JumpFix: jump height and air steering as at 60 fps
static const int kBladeModeFix = 1;     // [Fixes] BladeModeFix
static const int kScreenShake  = 100;   // [Display] ScreenShake, percent 0..100
static const int kFilmGrain    = 1;     // [Display] FilmGrain, 1 = as in the game
static const int kRipperGlow   = 1;     // [Display] RipperGlow
static const int kBladeModeGlow = 1;    // [Display] BladeModeGlow
static const int kHudAspect    = 1;     // [Display] HudAspect: HUD and menus in a centred 16:9 area
static const int kWidth        = 0;     // [Display] Width  (render size for the game's "1920x1080" option)
static const int kHeight       = -1;    // [Display] Height: -1 = the primary screen's resolution, 0 = off (older configs: Height1920)
static const int kVertPlusFov  = 1;     // [Display] VertPlusFov
static const int kButtonIcons  = 0;     // [Display] ButtonIcons: 0 = Xbox (game), 1 = PlayStation
static const int kDualSense    = 1;     // [Controller] DualSense: use it directly (padinput.inl)
static const int kAdaptiveTriggers = 1; // [Controller] AdaptiveTriggers
static const int kHaptics      = 1;     // [Controller] Haptics: USB only
static const int kHapticStrength = 100; // [Controller] HapticStrength, percent 0..200
static const int kBladeModeRumble = 60; // [Controller] BladeModeRumble, percent 0..100
static const int kFullscreenVSync = 0;  // [Display] FullscreenVSync: 0 = the limiter paces (as windowed), 1 = vsync at the screen rate
static const int kKeepLastCuts = 2;     // [Debris] KeepLastCuts, 0 = off, max 16
static const int kKeepCorpses  = 3;     // [Debris] KeepCorpses, 0 = off, max 8
static const int kKeepBloodStains = 100; // [Debris] KeepBloodStains, 0 = off, max 300
static const int kKeepGekko    = 0;     // [Debris] KeepGekko: 1 = keep GEKKO bodies and pieces too
static const int kLogDebris    = 0;     // [Debris] LogDebris
static const int kPhotoMode    = 1;     // [PhotoMode] Enabled
static const int kPhotoKey     = 0x79;  // [PhotoMode] Key, F10
static const int kPhotoSpeed   = 400;   // [PhotoMode] SpeedCmPerSec
static const int kPhotoMouseSens = 100; // [PhotoMode] MouseSensitivity, percent 10..400
static const int kPhotoInvertY = 0;     // [PhotoMode] MouseInvertY
static const int kPhotoMenu    = 1;     // [PhotoMode] Menu: show the on-screen menu when photo mode starts
static const int kPhotoSlowPct = 25;    // [PhotoMode] SlowMotionPercent: 5, 10, 25 or 50
static const int kWeaponSwitch    = 0;      // [WeaponSwitch] Enabled (experimental: can crash, see README)
static const int kWeaponSwitchPad = 0x0002; // [WeaponSwitch] PadButton, XInput D-pad down
static const int kWeaponSwitchKey = 0;      // [WeaponSwitch] Key, none
static const int kSound        = 1;     // [Launcher] Sound: cut sound effects on/off
static const int kIntro        = 2;     // [Launcher] Intro: 0 = off, 1 = single cut (classic), 2 = flurry
static const int kTheme        = 0;     // [Launcher] Theme: 0 = Raiden (blue), 1 = Jetstream Sam (red)

inline int ClampFps(int fps) { return fps < kMinFps ? kMinFps : fps > kMaxFps ? kMaxFps : fps; }

// The first preset above fps, wrapping around to the lowest one.
inline int NextPreset(int fps)
{
    for (int i = 0; i < kPresetCount; ++i)
        if (kPresets[i] > fps) return kPresets[i];
    return kPresets[0];
}

} // namespace cfg
