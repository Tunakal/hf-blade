// Native DualSense: the game's XInput calls, adaptive triggers and haptics. See docs/RESEARCH.md section 28.
// The game reads pads only through three XINPUT1_3 imports. Their import slots point here: slot 0 is the DualSense
// (src/dualsense.cpp) when no real or Steam Input controller is in it. With Steam Input on, nothing native happens.

static const uintptr_t VA_XI_CAPS = 0x015FD350, VA_XI_GET = 0x015FD354, VA_XI_SET = 0x015FD358;   // import slots
static const uintptr_t VA_XI_THUNK_CAPS = 0x01436FC8, VA_XI_THUNK_GET = 0x01436FC2, VA_XI_THUNK_SET = 0x01436FBC;
static const uintptr_t VA_PAD_POLL = 0x00DDB350, VA_PAD_POLL_CALL = 0x00DDB430;
static const uintptr_t VA_PAD_STATE = 0x01DD05F0;         // 4 pads, 0x38 each: +14/+18 heavy motor start/end, +1C/+20 light, +2C ticks left, +30 total
static const uintptr_t VA_PAD_REMAP = 0x00DFD140;         // cdecl int (int pad)
static const uintptr_t VA_RUMBLE = 0x00DDA360;            // cdecl (pad, heavy, light, ticks)
static const uintptr_t VA_RUMBLE_RAMP = 0x00DDA3B0;       // cdecl (pad, heavy[2], light[2], ticks): start and end
static const uint8_t   kRumbleOrig[] = { 0x8B, 0x44, 0x24, 0x04, 0x50 };
static const uintptr_t VA_PAD_PLAYER = 0x01DC14C8, VA_PAD_RATEMODE = 0x01F206D0, VA_PAD_GAMEFLAGS = 0x01BEA090;

typedef DWORD (WINAPI* XInputSetStateFn)(DWORD, void*);
typedef DWORD (WINAPI* XInputGetCapsFn)(DWORD, DWORD, void*);
static XInputGetStateFn g_xiGet = nullptr;                // the real ones
static XInputSetStateFn g_xiSet = nullptr;
static XInputGetCapsFn  g_xiCaps = nullptr;

static struct PadInput {
    bool enabled = false, triggers = true, rumbleFix = true, log = false;
    bool realPad = false;         // slot 0 has an XInput controller
    bool slowPoll = true;         // ask empty slots once a second
    bool wall = false, l2Down = false;   // Blade Mode trigger: the press counts once the wall gives way
    bool blade = false;
    int  bladePct = 60;           // [Controller] BladeModeRumble: the game's own rumble requests during Blade Mode
    ULONGLONG cutAt = 0;
} g_pad;

static bool PadNativeActive() { return g_pad.enabled && !g_pad.realPad && ds::Connected(); }

// What is in slot 0: Steam lists the pads it presents as Xbox controllers in a small text file, empty while Steam Input is off.
static const char* PadSteamName()
{
    char path[MAX_PATH], t[512] = "";
    if (!GetEnvironmentVariableA("SteamVirtualGamepadInfo", path, sizeof path)) {
        DWORD n = sizeof path - 40;
        if (RegGetValueA(HKEY_CURRENT_USER, "Software\\Valve\\Steam", "SteamPath", RRF_RT_REG_SZ, nullptr, path, &n) != ERROR_SUCCESS) return "an XInput controller";
        strcat_s(path, "/config/virtualgamepadinfo.txt");
    }
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return "an XInput controller";
    DWORD got = 0;
    ReadFile(f, t, sizeof t - 1, &got, nullptr);
    CloseHandle(f);
    t[got] = 0;
    if (strstr(t, "type=ps5")) return "a DualSense through Steam Input";
    return strstr(t, "[slot 0]") ? "another controller through Steam Input" : "an XInput controller";
}

// The game asks for all four pads every frame, and XInput takes about 0.1 ms to say that a slot is empty. At 240 fps that is a tenth
// of the frame, so an empty slot is asked again only once a second.
static DWORD PadRealState(DWORD slot, void* out)
{
    static ULONGLONG retryAt[4] = {};
    if (slot >= 4) return g_xiGet(slot, out);
    const ULONGLONG now = GetTickCount64();
    if (g_pad.slowPoll && now < retryAt[slot]) return ERROR_DEVICE_NOT_CONNECTED;
    const DWORD r = g_xiGet(slot, out);
    retryAt[slot] = r == ERROR_DEVICE_NOT_CONNECTED ? now + 1000 + slot * 50 : 0;   // not all in the same frame
    return r;
}

static DWORD WINAPI PadPollOnly(DWORD slot, void* out) { return PadRealState(slot, out); }   // DualSense=0

static DWORD WINAPI PadGetState(DWORD slot, void* out)
{
    const DWORD r = PadRealState(slot, out);
    if (slot != 0) return r;
    const bool real = r == ERROR_SUCCESS;
    if (real != g_pad.realPad) {
        g_pad.realPad = real;
        if (real) Log("DualSense: not used directly, %s is in slot 0.", PadSteamName());   // the launcher looks for "through Steam Input"
    }
    ds::State s;
    if (g_pad.realPad || !ds::Read(&s)) return r;
    if (g_pad.wall) {             // released below 60, pressed above 90: between them the trigger is inside the wall
        if (s.lt >= 90) g_pad.l2Down = true;
        else if (s.lt < 60) g_pad.l2Down = false;
        if (!g_pad.l2Down) s.lt = 0;
    } else g_pad.l2Down = s.lt >= 60;
    XPad* p = static_cast<XPad*>(out);
    *p = { s.packet, s.buttons, s.lt, s.rt, s.lx, s.ly, s.rx, s.ry };
    return ERROR_SUCCESS;
}

static DWORD WINAPI PadSetState(DWORD slot, void* vib)
{
    if (slot != 0 || !PadNativeActive()) return g_xiSet(slot, vib);
    const WORD* v = static_cast<const WORD*>(vib);
    ds::SetRumble(uint8_t(v[0] >> 8), uint8_t(v[1] >> 8));
    return ERROR_SUCCESS;
}

static DWORD WINAPI PadGetCaps(DWORD slot, DWORD flags, void* out)
{
    const DWORD r = g_xiCaps(slot, flags, out);
    if (r == ERROR_SUCCESS || slot != 0 || !ds::Connected()) return r;
    uint8_t* c = static_cast<uint8_t*>(out);   // XINPUT_CAPABILITIES, 20 bytes: type, subtype, flags, pad, vibration
    memset(c, 0xFF, 20);
    c[0] = c[1] = 1;
    c[2] = c[3] = 0;
    return ERROR_SUCCESS;
}

// ---- rumble: every request goes through two functions, so each one can become its own haptic effect ---------------------

struct PadRumble { float heavy[2], light[2]; int ticks; };                  // motor strengths at the start and the end
static const uintptr_t VA_RUMBLE_DEFLECT = 0x00B7D4CB;                      // return addresses: bullets deflected while running,
static const uintptr_t VA_RUMBLE_CUT = 0x00B84AAA, VA_RUMBLE_CUT2 = 0x00B84B1A;   // a blade through something, twice per object

static struct PadFrame {          // what this frame asked for: many objects cut at once are one effect
    bool deflect = false, cut = false, other = false;
    float amp = 0, endAmp = 0;
    int ticks = 0;
} g_padFrame;

static void PadLogRumble(const PadRumble& r, uintptr_t va)   // any controller
{
    static uintptr_t last = 0;
    static ULONGLONG at = 0;
    const ULONGLONG now = GetTickCount64();
    if ((va == VA_RUMBLE_CUT || va == VA_RUMBLE_CUT2) && (last == VA_RUMBLE_CUT || last == VA_RUMBLE_CUT2) && now - at < 100) { at = now; return; }
    if (va == last && now - at < 50) { at = now; return; }
    last = va; at = now;
    const uint8_t* pl = *At<uint8_t*>(VA_PAD_PLAYER);
    Log("pad: rumble heavy %.2f>%.2f light %.2f>%.2f, %d ticks, from %08X, action %d%s%s", r.heavy[0], r.heavy[1], r.light[0], r.light[1], r.ticks,
        (unsigned)va, pl ? *reinterpret_cast<const int*>(pl + 0x618) : -1, g_worldSlow ? ", slow" : "", g_pad.blade ? ", Blade Mode" : "");
}

static void PadSetRumble(int pad, PadRumble r, void* caller)
{
    const uintptr_t va = reinterpret_cast<uintptr_t>(caller) - g_delta;
    const int i = reinterpret_cast<int(__cdecl*)(int)>(VA_PAD_REMAP + g_delta)(pad);
    if (g_pad.log && i == 0) PadLogRumble(r, va);
    if (i == 0 && PadNativeActive()) {
        const bool deflect = va == VA_RUMBLE_DEFLECT;
        if (deflect) {                           // the game uses the heavy motor alone, very short: hard to feel while running
            r.heavy[0] = r.heavy[1] = 1.0f;
            r.light[0] = r.light[1] = 0.8f;
            if (r.ticks < 6) r.ticks = 6;
        } else if (g_pad.blade) {
            const float k = g_pad.bladePct / 100.0f;
            for (int e = 0; e < 2; ++e) { r.heavy[e] = (r.heavy[e] > 1 ? 1 : r.heavy[e]) * k; r.light[e] = (r.light[e] > 1 ? 1 : r.light[e]) * k; }
            if (r.ticks > 6) r.ticks = 6;
        }
        const auto felt = [&r](int e) { const float a = r.heavy[e], b = r.light[e] * 0.75f, m = a > b ? a : b; return m > 1.0f ? 1.0f : m; };
        PadFrame& f = g_padFrame;
        if (deflect) f.deflect = true;
        else if (va == VA_RUMBLE_CUT || va == VA_RUMBLE_CUT2) f.cut = true;
        else if (r.ticks > 0 && (felt(0) > 0 || felt(1) > 0) && felt(0) + felt(1) >= f.amp + f.endAmp) { f.other = true; f.amp = felt(0); f.endAmp = felt(1); f.ticks = r.ticks; }
    }
    uint8_t* s = At<uint8_t>(VA_PAD_STATE) + i * 0x38;
    float* m = reinterpret_cast<float*>(s + 0x14);
    m[0] = r.heavy[0]; m[1] = r.heavy[1];
    m[2] = r.light[0]; m[3] = r.light[1];
    reinterpret_cast<int*>(s + 0x2C)[0] = r.ticks;
    reinterpret_cast<int*>(s + 0x2C)[1] = r.ticks;
}

static void __cdecl RumbleHook(int pad, float heavy, float light, int ticks) { PadSetRumble(pad, { { heavy, heavy }, { light, light }, ticks }, _ReturnAddress()); }
static void __cdecl RumbleRampHook(int pad, const float* heavy, const float* light, int ticks)
{
    PadSetRumble(pad, { { heavy[0], heavy[1] }, { light[0], light[1] }, ticks }, _ReturnAddress());
}

static void PadPlayFrame(ULONGLONG now)   // once per frame: this frame's requests as haptics
{
    static ULONGLONG lastCut = 0, lastOther = 0, humUntil = 0;
    static int side = 1;
    const PadFrame f = g_padFrame;
    g_padFrame = {};
    if (f.deflect) { ds::Play(ds::kClang, 1.0f, 0, 0.13f, 0.5f * side); side = -side; }
    if (f.cut && now - lastCut > 180) {                    // the game asks again about 140 ms after each swing
        lastCut = now;
        g_pad.cutAt = now;
        ds::Play(ds::kSlash, 1.2f, 0, 0.055f, 0.45f * side);
        side = -side;
    }
    if (f.other) {
        const float sec = f.ticks / 60.0f, amp = f.amp > 0.02f ? f.amp : 0.02f;
        const bool again = now - lastOther < 60;           // asked for every frame: one long effect, not a row of hits
        lastOther = now;
        if (!again) ds::Play(ds::kThump, f.amp > f.endAmp ? f.amp : f.endAmp, 0, sec < 0.06f ? 0.06f : sec > 0.35f ? 0.35f : sec, 0);
        if (again || sec > 0.3f) { ds::Play(ds::kHum, amp * 0.6f, f.endAmp * 0.6f, sec < 0.08f ? 0.08f : sec, 0); humUntil = now + ULONGLONG(sec * 1000); }
    }
    if (humUntil > now + 30 && *reinterpret_cast<const int*>(At<uint8_t>(VA_PAD_STATE) + 0x2C) <= 0) {   // the game stopped it early
        humUntil = 0;
        ds::Play(ds::kHum, 0.001f, 0, 0.02f, 0);
    }
}

// The poll takes 1 off every pad's rumble time, once per frame, so above 60 fps rumble ended early. Take real 60 Hz ticks off.
static void __cdecl PadPollHook()
{
    int* left[4];
    int before[4];
    for (int i = 0; i < 4; ++i) { left[i] = reinterpret_cast<int*>(At<uint8_t>(VA_PAD_STATE) + i * 0x38 + 0x2C); before[i] = *left[i]; }
    reinterpret_cast<void(__cdecl*)()>(VA_PAD_POLL + g_delta)();
    if (g_pad.rumbleFix)
        for (int i = 0; i < 4; ++i)
            if (before[i] > 0) *left[i] = before[i] > g_ticksSlow ? before[i] - g_ticksSlow : 0;
    if (!g_limiterOn) { ++g_frameNo; FrameTicks(); }   // HighFrameRate=0: nothing else runs once per frame
}

// ---- adaptive triggers ------------------------------------------------------------------------------------------------

// Fullest usable fuel cell, 0..1, and all of them together (see section 22).
static bool PadFuel(const uint8_t* pl, float* best, float* total)
{
    *best = *total = 0;
    if (*At<uint32_t>(VA_PAD_GAMEFLAGS) & 0x80000000u) {
        const float* bar = reinterpret_cast<const float*>(pl + 0x3830);
        if (bar[1] <= 0) return false;
        *best = *total = bar[0] / bar[1];
        return true;
    }
    const uint8_t* cells = *reinterpret_cast<uint8_t* const*>(pl + 0x3820);
    const int n = *reinterpret_cast<const int*>(pl + 0x3828);
    if (!cells || n <= 0 || n > 16) return false;
    float sum = 0, all = 0;
    for (int i = 0; i < n; ++i) {
        const uint8_t* c = cells + i * 0x18;
        const float v = *reinterpret_cast<const float*>(c + 4), m = *reinterpret_cast<const float*>(c + 0xC);
        if (*reinterpret_cast<const int*>(c + 0x14) != 0 || m <= 0) continue;
        sum += v; all += m;
        if (v / m > *best) *best = v / m;
    }
    if (all <= 0) return false;
    *total = sum / all;
    return true;
}

static void PadInputTick()   // main thread, once per frame
{
    if (!g_pad.enabled) return;
    const bool fg = GameForeground();
    static bool wasNative = false;
    const bool native = PadNativeActive();
    if (native != wasNative) {   // the launcher reads these lines; on the way out nothing may keep rumbling
        wasNative = native;
        if (native) Log("DualSense: in use directly.");
        else {
            Log("DualSense: no longer in use directly.");
            ds::SetRumble(0, 0);
            ds::SetTriggers(ds::TriggerOff(), ds::TriggerOff());
            g_padFrame = {};
            g_pad.l2Down = false;
        }
    }
    ds::SetActive(fg && native);
    if (!native) { g_pad.wall = g_pad.blade = false; return; }

    bool playing = false, fuelOk = false;
    float best = 0, total = 0;
    __try {
        const uint8_t* pl = *At<uint8_t*>(VA_PAD_PLAYER);
        playing = fg && pl && *reinterpret_cast<const int*>(pl + 0x4E4) == 0 && *At<int>(VA_PAD_RATEMODE) != 1;
        if (playing) fuelOk = PadFuel(pl, &best, &total);
    } __except (EXCEPTION_EXECUTE_HANDLER) { playing = false; }

    ds::State s = {};
    ds::Read(&s);
    const ULONGLONG now = GetTickCount64();
    const bool blade = playing && g_worldSlow && g_pad.l2Down;
    if (blade && !g_pad.blade) {
        ds::Play(ds::kDive, 0.7f, 0, 0.28f, 0);
        if (g_pad.log) Log("pad: Blade Mode, fuel best %.2f total %.2f", best, total);
    }
    g_pad.blade = blade;
    PadPlayFrame(now);

    ds::Trigger l = ds::TriggerOff(), r = ds::TriggerOff();
    bool wall = false;
    if (playing && g_pad.triggers) {
        if (blade) {                         // held: light tension, one kick back per cut, and a slow pulse when the fuel runs out
            if (now - g_pad.cutAt < 55) l = ds::TriggerFeedback(0, 8);
            else if (fuelOk && total < 0.2f) l = ds::TriggerVibration(0, 3, 7);
            else l = ds::TriggerFeedback(0, 2);
        } else {                             // a wall that gives way; crisp when a cell is full, soft when not
            wall = true;
            l = ds::TriggerWeapon(2, 4, !fuelOk || best > 0.98f ? 7 : 3);
        }
        const bool running = s.rt > 60 && abs(s.lx) + abs(s.ly) > 16000;
        r = running ? ds::TriggerGallop(0, 9, 2, 4, 3) : ds::TriggerFeedback(1, 2);
    }
    g_pad.wall = wall;
    ds::SetTriggers(l, r);
}

static void InstallPadInput(const char* ini)
{
    g_pad.rumbleFix = GetPrivateProfileIntA("Fixes", "RumbleFix", 1, ini) != 0;
    const uint8_t* call = At<uint8_t>(VA_PAD_POLL_CALL);
    if (call[0] != 0xE8 || VA_PAD_POLL_CALL + 5 + *reinterpret_cast<const int32_t*>(call + 1) != VA_PAD_POLL)
        Log("Signature mismatch at PadPoll. Rumble length is not corrected.");
    else { WriteCall(VA_PAD_POLL_CALL, &PadPollHook, 5); if (g_pad.rumbleFix) Log("Rumble: lasts as long as at 60 fps."); }

    static const struct { uintptr_t thunk, slot; } kThunks[] = { { VA_XI_THUNK_CAPS, VA_XI_CAPS }, { VA_XI_THUNK_GET, VA_XI_GET }, { VA_XI_THUNK_SET, VA_XI_SET } };
    for (const auto& t : kThunks) {
        const uint8_t* p = At<uint8_t>(t.thunk);
        if (p[0] != 0xFF || p[1] != 0x25 || *reinterpret_cast<const uint32_t*>(p + 2) != t.slot + g_delta) {
            Log("Signature mismatch at the XInput imports. No native DualSense support.");
            return;
        }
    }
    g_pad.slowPoll = GetPrivateProfileIntA("Controller", "PollEmptySlots", 0, ini) == 0;   // 1 = every frame, as in the game
    if (!GetPrivateProfileIntA("Controller", "DualSense", cfg::kDualSense, ini)) {
        if (g_pad.slowPoll) {   // empty slots are still asked only once a second
            g_xiGet = *At<XInputGetStateFn>(VA_XI_GET);
            const void* get = reinterpret_cast<void*>(&PadPollOnly);
            WriteBytes(VA_XI_GET, &get, 4);
        }
        return;
    }
    const bool rumbleOk = Matches("Rumble", VA_RUMBLE, kRumbleOrig, sizeof kRumbleOrig) && Matches("RumbleRamp", VA_RUMBLE_RAMP, kRumbleOrig, sizeof kRumbleOrig);
    g_xiCaps = *At<XInputGetCapsFn>(VA_XI_CAPS);
    g_xiGet = *At<XInputGetStateFn>(VA_XI_GET);
    g_xiSet = *At<XInputSetStateFn>(VA_XI_SET);
    const void *caps = reinterpret_cast<void*>(&PadGetCaps), *get = reinterpret_cast<void*>(&PadGetState), *set = reinterpret_cast<void*>(&PadSetState);
    WriteBytes(VA_XI_CAPS, &caps, 4);
    WriteBytes(VA_XI_GET, &get, 4);
    WriteBytes(VA_XI_SET, &set, 4);
    g_xinputGet = &PadGetState;              // photo mode and the weapon switch read the same pad
    if (rumbleOk) { WriteJmp(VA_RUMBLE, &RumbleHook, 5); WriteJmp(VA_RUMBLE_RAMP, &RumbleRampHook, 5); }

    g_pad.enabled = true;
    g_pad.triggers = GetPrivateProfileIntA("Controller", "AdaptiveTriggers", cfg::kAdaptiveTriggers, ini) != 0;
    g_pad.log = GetPrivateProfileIntA("Controller", "LogPad", 0, ini) != 0;
    const int blade = GetPrivateProfileIntA("Controller", "BladeModeRumble", cfg::kBladeModeRumble, ini);
    g_pad.bladePct = blade < 0 ? 0 : blade > 100 ? 100 : blade;
    int strength = GetPrivateProfileIntA("Controller", "HapticStrength", cfg::kHapticStrength, ini);
    strength = strength < 0 ? 0 : strength > 200 ? 200 : strength;
    ds::Config cfg;
    cfg.haptics = rumbleOk && GetPrivateProfileIntA("Controller", "Haptics", cfg::kHaptics, ini) != 0;   // without the hooks nothing would play
    cfg.strength = strength / 100.0f;
    cfg.log = [](const char* t) { Log("%s", t); };
    ds::Start(cfg);
    Log("DualSense: native support ready (triggers %s, haptics %s, strength %d%%). Off while Steam Input or another controller is used.",
        g_pad.triggers ? "on" : "off", cfg.haptics ? "on" : "off", strength);
}
