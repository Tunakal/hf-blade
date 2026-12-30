// Stick-gesture and attack-buffer input windows ([Fixes] InputWindowFix). See docs/RESEARCH.md section 31.
// The stick-gesture recognizer 0x00b84e50 (thiscall, ECX = player, plain RET) and the countdown block right after
// both of its call sites decrement integer frame counters by 1 per rendered frame without reading the frame
// multiplier, so double-forward + attack, back-forward + attack, 360 spin, parry and attack buffers shrink above 60 fps.
// Wrapping both calls pre-adjusts active (> 0) counters so each frame's net change is -g_ticksSlow (0/1 above 60 fps,
// 1 at 60 fps or with F9 off, up to 2 below 60 fps).

static const uintptr_t VA_STICK_GESTURE = 0x00B84E50;
static const uintptr_t VA_INPUT_WIN[2] = { 0x00B93AD5, 0x00A9A7C0 };   // Raiden (0x00b93790), Sam / Blade Wolf (0x00a9a4c0)
static const uint8_t kInputWinOrig[2][5] = {
    { 0xE8, 0x76, 0x13, 0xFF, 0xFF },   // CALL 0x00b84e50
    { 0xE8, 0x8B, 0xA6, 0x0E, 0x00 },   // CALL 0x00b84e50
};
static const char* const kInputWinNames[2] = { "InputWin0", "InputWin1" };

extern "C" {
    uintptr_t g_stickGesture = 0;
}

// Pre-adjust active (> 0) frame-counted windows before 0x00b84e50 and the caller's trailing DEC block run.
// Each listed field is decremented by 1 while active, so adding 1 (ticks == 0) yields net 0 and subtracting
// (ticks - 1) clamped to >= 1 (ticks > 1) lets the game's own active branch decrement it to 0.
extern "C" void __cdecl InputWindowPre(uint8_t* pl)
{
    const int32_t ticks = g_ticksSlow;
    if (ticks == 1 || !pl) return;
    static const uint32_t kOffsets[] = {
        // Inside 0x00b84e50 (all decremented while > 0):
        0x25C8, 0x25CC, 0x25D0, 0x25D4, 0x25D8, 0x25DC, 0x25E0, 0x25E4,   // 8 octant timers (360 spin, set to 22)
        0x25EC,                                                            // tap-1 -> tap-2 interval (set to 20 / 10)
        0x25F4,                                                            // back-forward + attack window (set to 10)
        0x25F8,                                                            // double-forward + attack window (set to 10)
        0x2608,                                                            // stick-flick rising-edge hold (set to 5)
        0x2610,                                                            // flick-from-neutral window (set to 10)
        // Caller-side, decremented while != 0 immediately after CALL 0x00b84e50 in both callers:
        0x2568, 0x256C,                                                    // light / heavy attack buffers (set to 10 / 14)
        0x25B4, 0x25B8, 0x25BC,                                            // caller-side input windows
        0x2570,                                                            // accepted parry, waiting to start (set to 10)
        0x2578,                                                            // attack pressed before the stick (set to 8)
        0x2574, 0x2580, 0x2584, 0x2588, 0x2598, 0x25A4, 0x25A8, 0x25AC, 0x25B0,   // other action buffers (set to 10)
        0x2590, 0x2594, 0xE78, 0xE7C,                                      // two-button chords, first press (set to 15)
        0xE70, 0xE74,                                                      // accepted chords (set to 12)
    };
    for (uint32_t off : kOffsets) {
        int32_t* p = reinterpret_cast<int32_t*>(pl + off);
        const int32_t v = *p;
        if (v <= 0) continue;
        if (ticks <= 0) {
            *p = v + 1;
        } else {
            const int32_t nv = v - (ticks - 1);
            *p = nv > 1 ? nv : 1;
        }
    }
    // Parry: how long the stick has been tilted. It counts up by 1 per frame later in the same function and a parry
    // needs 0 < x < 15, so it is pre-adjusted the other way; the game's INC brings a 0 back to 1 before the test.
    int32_t* held = reinterpret_cast<int32_t*>(pl + 0x257C);
    if (*held > 0) *held += ticks - 1;
}

// Replaces CALL 0x00b84e50 (thiscall, ECX = player, plain RET). Preserves every register, flags and stack.
extern "C" __declspec(naked) void InputWindowHook()
{
    __asm {
        pushad
        pushfd
        push  ecx
        call  InputWindowPre
        add   esp, 4
        popfd
        popad
        jmp   dword ptr [g_stickGesture]
    }
}

// Blade Mode: the game keeps the last 20 stick positions, one per rendered frame, and cuts when the stick crossed over within 7 of them (or left the
// middle within 4). At 240 fps the flick had to be 4 times as fast. One position per 60 Hz tick now.
// In place of "MOV EAX, [ESI+0x170]", with the position (2 values) on the x87 stack. No tick: both off the stack, and on behind the store (site + 0x6B).
static const uintptr_t VA_STICK_HISTORY[] = { 0x00BD6221, 0x00890021, 0x008C2EC1 };   // Raiden, Sam, Blade Wolf
static const uint8_t   kStickHistoryOrig[] = { 0x8B, 0x86, 0x70, 0x01, 0x00, 0x00 };
extern "C" __declspec(naked) void StickHistoryHook()
{
    __asm {
        cmp   dword ptr [g_ticksSlow], 0
        je    skip
        mov   eax, dword ptr [esi + 0x170]
        ret
    skip:
        fstp  st(0)
        fstp  st(0)
        add   dword ptr [esp], 0x66      // return address: site + 5
        ret
    }
}

static void InstallInputWindow(const char* ini)
{
    if (!GetPrivateProfileIntA("Fixes", "InputWindowFix", 1, ini)) {
        Log("Input windows: off (InputWindowFix=0).");
        return;
    }
    g_stickGesture = VA_STICK_GESTURE + g_delta;
    unsigned n = 0;
    for (int i = 0; i < 2; ++i) {
        if (!Matches(kInputWinNames[i], VA_INPUT_WIN[i], kInputWinOrig[i], 5)) continue;
        WriteCall(VA_INPUT_WIN[i], &InputWindowHook, 5);
        ++n;
    }
    if (n) Log("Input windows: stick double-tap, attack and parry windows run in real time (%u sites).", n);
    else Log("Input windows: signatures do not match. Not applied.");
    unsigned h = 0;
    for (uintptr_t va : VA_STICK_HISTORY)
        if (Matches("StickHistory", va, kStickHistoryOrig, sizeof kStickHistoryOrig)) { WriteCall(va, &StickHistoryHook, sizeof kStickHistoryOrig); ++h; }
    Log("Input windows: Blade Mode stick flicks in real time (%u of %u characters).", h, (unsigned)_countof(VA_STICK_HISTORY));
}
