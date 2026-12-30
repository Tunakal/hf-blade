// Quick unique-weapon switch: one button cycles Raiden's unique (heavy attack) weapon through the ones
// he owns, using the same two steps as the game's weapon menu. See docs/RESEARCH.md section 19.
// Like the menu, which runs while the game is paused, the world stands still from the request to the attach (Freeze),
// and the idle starts again afterwards (IdleReset): without these a swap right after a boss-weapon attack read the
// old weapon's freed motion data (crash), or sank Raiden into the floor.
// Included from dllmain.cpp after photomode.inl (uses g_xinputGet, g_sndPost, GameForeground, KeyDown).

static const uintptr_t VA_WS_PLAYER     = 0x01DC14C8;   // player object pointer
static const uintptr_t VA_WS_GAMESTATE  = 0x01BEA030;
static const uintptr_t VA_WS_MODEFLAGS  = 0x018B9140;   // [+0x34] & 0xF00 == 0xC00 / 0xD00: menu hides these slots
// Unique (boss) weapon slot, confirmed in game by watching a change made in the weapon menu:
// equipped kind 0x1BE9FD4, requested 0x1BE9FD8 (bit 31 = flag), loading 0x1BE9FDC.
static const uintptr_t VA_WS_EQUIPPED   = 0x01BE9FD4;
static const uintptr_t VA_WS_REQUESTED  = 0x01BE9FD8;
static const uintptr_t VA_WS_LOADING    = 0x01BE9FDC;
static const uintptr_t VA_WS_DIRTY      = 0x01DC074C;   // set by the menu after a change
static const uintptr_t VA_WS_TABLE      = 0x016566A4;   // 3 x {item id, menu value}
static const uintptr_t VA_WS_OWNED      = 0x009C4900;   // owned(item id), ret 4, ecx unused
static const uintptr_t VA_WS_DETACH     = 0x00B7D0E0;   // player->(), before a request
static const uintptr_t VA_WS_REQUEST    = 0x00B7F5E0;   // player->(kind): only sets the kind the attacks go by (PlayerManager +0xE4), loads nothing.
                                                        // 0 = no boss weapon: the heavy attack is done with the sword
static const uintptr_t VA_WS_BUSY       = 0x00B7D0C0;   // player->(): the boss weapon object at [player+0xFF8], or 0. Not a busy check:
                                                        // after VA_WS_DETACH it is 0 at once (RESEARCH 19, 2026-12-15)
// SetAction(action, step, a, b) for any game object: keeps the previous action at +0x628..+0x634, writes +0x618..+0x624.
// 3934 callers; Raiden's code returns to idle with (0, 0, 0, 0). See RESEARCH 19 (2026-12-15).
static const uintptr_t VA_WS_SET_ACTION = 0x00A8CAF0;
static const uint8_t kWsSetActionOrig[] = { 0x8B, 0x81, 0x18, 0x06, 0x00, 0x00, 0x8B, 0x91, 0x1C, 0x06, 0x00, 0x00, 0x89, 0x81, 0x28, 0x06 };
typedef void (__fastcall* WsSetActionFn)(void* self, void* edx, int action, int step, int a, int b);
static const uintptr_t VA_WS_ATTACH_VT  = 0x3D8;        // player vtable slot that attaches the loaded weapon
static const uintptr_t VA_WS_MENU_REQ   = 0x00992CCE;   // menu: MOV [0x1BE9FD8],EAX (signature only)
// Persistent "equipped boss weapon" record. The menu's commit writes it (0x9B31A1: MOV [0x1B7588C],2/3/4)
// and the game refills the slot from it (0x9BBED3). Without it the game kept treating the old weapon as
// equipped, re-requested it and crashed in the motion code with the new weapon's data.
static const uintptr_t VA_WS_SAVED      = 0x01B7588C;
static const uintptr_t VA_WS_MENU_SAVE  = 0x009B31A1;   // C7 05 <0x1B7588C> 02 00 00 00 (signature only)

static const uint8_t kWsDetachOrig[] = { 0x56, 0x8D, 0xB1, 0xF8, 0x0F, 0x00, 0x00 };
static const uint8_t kWsBusyOrig[]   = { 0x81, 0xC1, 0xF8, 0x0F, 0x00, 0x00 };
static const uint8_t kWsOwnedOrig[]  = { 0x8B, 0x44, 0x24, 0x04, 0x8D, 0x48, 0xF3 };
static const uint8_t kWsReqOrig[]    = { 0xE8, 0x3B, 0x43, 0x09, 0x00, 0x8B, 0x10 };   // relative CALL, position-independent
static const uint8_t kWsMenuReqOp    = 0xA3;
static const int     kWsValueToKind[3] = { 2, 3, 4 };   // menu value -> weapon kind (menu 0x992C6F)

typedef int  (__stdcall* WsOwnedFn)(int item);
typedef void (__fastcall* WsVoidFn)(void* self, void* edx);
typedef void (__fastcall* WsArgFn)(void* self, void* edx, int v);
typedef int  (__fastcall* WsBusyFn)(void* self, void* edx);

static struct {
    bool  enabled = false;
    WORD  padButton = 0x0002;   // XInput D-pad down
    int   key = 0;
    bool  padDown = false, keyDown = false;
    bool  pending = false;
    bool  queued = false;
    ULONGLONG queuedAt = 0;
    int   quietMs = 300;
    int   settleMs = 750;
    ULONGLONG pendingSince = 0;
    bool  late = false;         // the load took longer than the stop: the world runs, Raiden has no boss weapon for now
    bool  lateLogged = false;
    int   fromKind = 0, toKind = 0;
    // Diagnostics ([WeaponSwitch] Debug=1, Freeze=1), see RESEARCH 19 (2026-12-15)
    bool  debug = false, freeze = false, frozen = false;
    bool  idleReset = false;    // after the attach, start the idle again (it may still be the old weapon's idle motion)
    uint32_t savedWorldBit = 0;
    uint32_t requestFrame = 0, attachFrame = 0;
    int   watchFrames = 0;      // after the attach: log the player's action for a while
} g_ws;

// One line with the slot, the weapon object and the player's state (Debug=1).
static void WsTrace(const char* what)
{
    if (!g_ws.debug) return;
    const uint8_t* pl = static_cast<const uint8_t*>(*At<void*>(VA_WS_PLAYER));
    int action = -1, attack = -1, stowed = -1;
    void* weapon = nullptr;
    if (pl) {
        action = *reinterpret_cast<const int*>(pl + 0x618);
        attack = *reinterpret_cast<const int*>(pl + 0x11A4);
        stowed = *reinterpret_cast<const int*>(pl + 0x2658);
        weapon = reinterpret_cast<void*(__fastcall*)(const void*, void*)>(VA_WS_BUSY + g_delta)(pl, nullptr);
    }
    Log("ws %s: frame %u (+%u) eq %d req %08X load %u weapon %p action %d.%d attack %d stowed %d world %s", what, g_frameNo,
        g_frameNo - g_ws.requestFrame, *At<int>(VA_WS_EQUIPPED), *At<uint32_t>(VA_WS_REQUESTED), *At<uint32_t>(VA_WS_LOADING),
        weapon, action, pl ? *reinterpret_cast<const int*>(pl + 0x61C) : -1, attack, stowed, (*At<uint32_t>(VA_WORLD_FLAGS) & 0x80000000u) ? "stopped" : "running");
}

static void WsFreeze(bool on)   // Freeze=1: the world stands still from the request to the attach, as in the game's menu
{
    if (!g_ws.freeze || on == g_ws.frozen) return;
    uint32_t* flags = At<uint32_t>(VA_WORLD_FLAGS);
    if (on) { g_ws.savedWorldBit = *flags & 0x80000000u; *flags |= 0x80000000u; }
    else *flags = (*flags & ~0x80000000u) | g_ws.savedWorldBit;
    g_ws.frozen = on;
    WsTrace(on ? "world stopped" : "world resumed");
}

// Debug=1: when the motion code faults at 0x00E23924, write down what it read. The crash itself still happens.
static const uintptr_t VA_WS_MOTION_READ = 0x00E23924;   // MOVSX ECX, WORD PTR [EAX]; EAX = table + index * 12
static LONG CALLBACK WsCrashProbe(EXCEPTION_POINTERS* e)
{
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION ||
        reinterpret_cast<uintptr_t>(e->ExceptionRecord->ExceptionAddress) != VA_WS_MOTION_READ + g_delta) return EXCEPTION_CONTINUE_SEARCH;
    const CONTEXT* c = e->ContextRecord;
    const uintptr_t entry = c->Eax, table = c->Eax - c->Edx * 12;
    MEMORY_BASIC_INFORMATION a = {}, b = {};
    VirtualQuery(reinterpret_cast<void*>(entry), &a, sizeof a);
    VirtualQuery(reinterpret_cast<void*>(table), &b, sizeof b);
    Log("ws crash probe: motion table read at %08X (table %08X, index %u, frame %d): entry state %lX protect %lX, table state %lX protect %lX base %p size %lX",
        (unsigned)entry, (unsigned)table, (unsigned)c->Edx, (int)c->Esi, a.State, a.Protect, b.State, b.Protect, b.AllocationBase, (unsigned long)b.RegionSize);
    Log("ws crash probe: switch %d -> %d, pending %d, requested at frame %u, attached at frame %u, now %u",
        g_ws.fromKind, g_ws.toKind, g_ws.pending, g_ws.requestFrame, g_ws.attachFrame, g_frameNo);
    WsTrace("at the crash");
    return EXCEPTION_CONTINUE_SEARCH;
}

static void* WsPlayer() { return *At<void*>(VA_WS_PLAYER); }

// Owned boss weapons (kinds) in the menu's order, as built at 0x9933DF.
static int WsOwned(int* kinds)
{
    int n = 0;
    auto owned = reinterpret_cast<WsOwnedFn>(VA_WS_OWNED + g_delta);
    for (int i = 0; i < 3; ++i) {
        const int item = *At<int>(VA_WS_TABLE + i * 8);
        const int val  = *At<int>(VA_WS_TABLE + i * 8 + 4);
        if (val < 0 || val > 2 || !owned(item)) continue;
        kinds[n++] = kWsValueToKind[val];
    }
    return n;
}

static bool WsGameplay()
{
    if (g_pm.on) return false;
    if (*At<int>(VA_RATE_MODE) == 1) return false;                  // menus, codec, cutscenes
    if (*At<uint32_t>(VA_WORLD_FLAGS) & 0x80000000u) return false;  // world stopped
    const int st = *At<int>(VA_WS_GAMESTATE);
    if (st == 4 || st == 5 || st == 7) return false;
    const uint32_t mf = *At<uint32_t>(VA_WS_MODEFLAGS + 0x34) & 0xF00;
    if (mf == 0xC00 || mf == 0xD00) return false;
    return WsPlayer() != nullptr;
}

static void WsRequestNext()
{
    if (*At<uint32_t>(VA_WS_LOADING) != 0) return;
    int kinds[3];
    const int n = WsOwned(kinds);
    const int cur = *At<int>(VA_WS_EQUIPPED);
    if (n == 0 || (n == 1 && kinds[0] == cur)) { Log("Weapon switch: %d boss weapon(s) owned, nothing to switch.", n); return; }
    int next = kinds[0];
    for (int i = 0; i < n; ++i) if (kinds[i] == cur) { next = kinds[(i + 1) % n]; break; }
    if (next == cur) return;

    void* pl = WsPlayer();
    const int st = *At<int>(VA_WS_GAMESTATE);
    *At<int>(VA_WS_SAVED) = next;   // as the menu's commit does
    reinterpret_cast<WsVoidFn>(VA_WS_DETACH + g_delta)(pl, nullptr);
    *At<uint32_t>(VA_WS_REQUESTED) = uint32_t(next) | ((unsigned)(st - 8) <= 1 ? 0x80000000u : 0u);
    reinterpret_cast<WsArgFn>(VA_WS_REQUEST + g_delta)(pl, nullptr, next);
    *At<uint32_t>(VA_WS_DIRTY) = 1;
    g_ws.pending = true;
    g_ws.pendingSince = GetTickCount64();
    g_ws.late = g_ws.lateLogged = false;
    g_ws.fromKind = cur;
    g_ws.toKind = next;
    g_ws.requestFrame = g_frameNo;
    if (g_sndPost) g_sndPost("core_se_sys_custom_item_equip", 0);
    Log("Weapon switch: boss weapon %d -> %d requested (%d owned).", cur, next, n);
    WsTrace("requested");
    WsFreeze(true);
}

// Standing still, Raiden may still play the old weapon's idle; with its data gone he sank into the floor until he moved.
// Starting the idle again picks the motion of the weapon he has now, as moving does.
static void WsRestartIdle(void* pl)
{
    if (!g_ws.idleReset) return;
    uint8_t* p = static_cast<uint8_t*>(pl);
    const int action = *reinterpret_cast<const int*>(p + 0x618), step = *reinterpret_cast<const int*>(p + 0x61C);
    if (action != 0) return;
    reinterpret_cast<WsSetActionFn>(VA_WS_SET_ACTION + g_delta)(pl, nullptr, 0, 0, 0, 0);
    if (g_ws.debug) Log("ws idle restarted (step was %d).", step);
}

static void WsSetKind(void* pl, int kind) { reinterpret_cast<WsArgFn>(VA_WS_REQUEST + g_delta)(pl, nullptr, kind); }

// settled: normal play and no attack for SettleMs. The old weapon is already gone, so the switch is never dropped: until the new one is there Raiden is told he
// has none, and it is attached whenever its load ends. (Dropping it, or leaving the new kind set, made the next heavy attack read
// [player+0xff8] = null and crash: 2026-12-16 and 2026-12-28.)
static void WsFinish(bool settled)
{
    void* pl = WsPlayer();
    if (!pl) { WsFreeze(false); return; }        // between two scenes: go on with the next player object
    if (g_ws.frozen) *At<uint32_t>(VA_WORLD_FLAGS) |= 0x80000000u;   // a scene change may rewrite the flags
    if (g_ws.debug) {   // every change of the slot while it loads
        static uint32_t lastLoad = 0xFFFFFFFF; static int lastEq = -1;
        const uint32_t load = *At<uint32_t>(VA_WS_LOADING); const int eq = *At<int>(VA_WS_EQUIPPED);
        if (load != lastLoad || eq != lastEq) { lastLoad = load; lastEq = eq; WsTrace("loading"); }
    }
    const ULONGLONG waited = GetTickCount64() - g_ws.pendingSince;
    if (!g_ws.late && waited > 3000u) {
        Log("Weapon switch: weapon %d still loading after 3 s; the world runs again while it finishes, heavy attacks use the sword.", g_ws.toKind);
        g_ws.late = true;
        WsSetKind(pl, 0);
        WsRestartIdle(pl);
        WsTrace("unfrozen while loading");
        WsFreeze(false);
    }
    if (g_ws.late && !g_ws.lateLogged && waited > 23000u) {
        g_ws.lateLogged = true;
        Log("Weapon switch: weapon %d is still loading after 23 s; it is attached when it is ready.", g_ws.toKind);
    }
    if (*At<uint32_t>(VA_WS_LOADING) != 0) return;
    const int kind = *At<int>(VA_WS_EQUIPPED);
    if (int(*At<uint32_t>(VA_WS_REQUESTED) & 0x7FFFFFFFu) != kind) return;
    if (g_ws.late && !settled) return;                               // not in the middle of an attack with the sword
    const bool there = reinterpret_cast<WsBusyFn>(VA_WS_BUSY + g_delta)(pl, nullptr) != 0;   // the game attached it itself (a new scene)
    if (g_ws.late || there) WsSetKind(pl, kind > 0 ? kind : 0);
    if (!there && kind > 0) {
        void** vt = *reinterpret_cast<void***>(pl);
        reinterpret_cast<WsVoidFn>(vt[VA_WS_ATTACH_VT / 4])(pl, nullptr);
    }
    g_ws.pending = false;
    g_ws.attachFrame = g_frameNo;
    g_ws.watchFrames = 600;
    if (g_ws.late) Log("Weapon switch: weapon %d %s after %.1f s.", kind, there ? "was already there" : "attached", waited / 1000.0);
    else Log("Weapon switch: weapon %d attached.", g_ws.toKind);
    WsTrace("attached");
    WsRestartIdle(pl);
    WsFreeze(false);
}

// Main thread, once per frame (LimiterHook).
static void WeaponSwitchTick()
{
    if (!g_ws.enabled) return;
    if (!g_xinputGet) {
        if (HMODULE xi = GetModuleHandleA("XINPUT1_3.dll"))
            g_xinputGet = reinterpret_cast<XInputGetStateFn>(GetProcAddress(xi, "XInputGetState"));
    }
    const bool fg = GameForeground();
    XPad pad = {};
    const bool padNow = fg && g_xinputGet && g_xinputGet(0, &pad) == ERROR_SUCCESS && (pad.buttons & g_ws.padButton);
    const bool keyNow = fg && g_ws.key && KeyDown(g_ws.key);
    const bool pressed = (padNow && !g_ws.padDown) || (keyNow && !g_ws.keyDown);
    g_ws.padDown = padNow;
    g_ws.keyDown = keyNow;

    // Swapping while an attack animation still uses the boss weapon crashes the game. The menu never
    // hits this because it pauses the game, so the switch is queued until attacks have been idle for a
    // while: no X/Y/B (pad) or mouse attack button held, and the last one released >= QuietMs ago.
    static ULONGLONG lastAttack = 0;
    const WORD attackMask = 0x4000 | 0x8000 | 0x2000;   // X, Y, B
    const bool attackHeld = (fg && g_xinputGet && (pad.buttons & attackMask)) ||
                            (fg && (KeyDown(VK_LBUTTON) || KeyDown(VK_RBUTTON) || KeyDown(VK_MBUTTON)));
    const ULONGLONG now = GetTickCount64();
    if (attackHeld) lastAttack = now;

    if (g_ws.debug && g_ws.watchFrames > 0) {   // after the attach: each change of the player's action
        --g_ws.watchFrames;
        static int lastAction = -2;
        const uint8_t* pl = static_cast<const uint8_t*>(WsPlayer());
        const int action = pl ? *reinterpret_cast<const int*>(pl + 0x618) : -1;
        if (action != lastAction) { lastAction = action; WsTrace("after"); }
    }
    // Player flags measured in game (Frida, 30 Hz with the Y button): [player+0x11A4] is 1 during attack
    // animations; [player+0x2658] is 0 from the attack until the weapon is put away (1 when idle).
    // Swapping before the weapon is put away crashes, so both must be settled for SettleMs.
    static ULONGLONG lastBusy = 0;
    if (void* plNow = WsPlayer()) {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(plNow);
        if (*reinterpret_cast<const int*>(p + 0x11A4) != 0 || *reinterpret_cast<const int*>(p + 0x2658) == 0) lastBusy = now;
    }
    if (g_ws.pending) {
        WsFinish(WsGameplay() && !attackHeld && now - lastAttack >= (ULONGLONG)g_ws.quietMs && now - lastBusy >= (ULONGLONG)g_ws.settleMs);
        return;
    }
    // The button is also "down" in menus: a press there waited here and changed the weapon in the first frame of the next scene.
    const bool playing = WsGameplay();
    if (g_ws.queued && !playing) { g_ws.queued = false; Log("Weapon switch: dropped, the game left normal play."); }
    if (pressed && playing) {
        if (!g_ws.queued) Log("Weapon switch: queued until attacks are idle.");
        g_ws.queued = true;
        g_ws.queuedAt = now;
    }
    if (!g_ws.queued) return;
    if (now - g_ws.queuedAt > 10000) { g_ws.queued = false; Log("Weapon switch: dropped, no idle moment within 10 s."); return; }
    if (g_ws.debug) {   // why it is still waiting, once per change
        static int lastWhy = -1;
        const int why = attackHeld ? 1 : now - lastAttack < (ULONGLONG)g_ws.quietMs ? 2 : now - lastBusy < (ULONGLONG)g_ws.settleMs ? 3 : 0;
        if (why != lastWhy) { lastWhy = why; WsTrace(why == 1 ? "queued: attack held" : why == 2 ? "queued: quiet time" : why == 3 ? "queued: settling" : "queued: ready"); }
    }
    if (attackHeld || now - lastAttack < (ULONGLONG)g_ws.quietMs || now - lastBusy < (ULONGLONG)g_ws.settleMs) return;
    g_ws.queued = false;
    WsRequestNext();
}

static void InstallWeaponSwitch(const char* ini)
{
    if (!GetPrivateProfileIntA("WeaponSwitch", "Enabled", cfg::kWeaponSwitch, ini)) { Log("Weapon switch disabled."); return; }
    g_ws.padButton = WORD(GetPrivateProfileIntA("WeaponSwitch", "PadButton", cfg::kWeaponSwitchPad, ini));
    g_ws.key = GetPrivateProfileIntA("WeaponSwitch", "Key", cfg::kWeaponSwitchKey, ini);
    g_ws.quietMs = GetPrivateProfileIntA("WeaponSwitch", "QuietMs", 300, ini);
    if (g_ws.quietMs < 0) g_ws.quietMs = 0;
    g_ws.settleMs = GetPrivateProfileIntA("WeaponSwitch", "SettleMs", 750, ini);
    if (g_ws.settleMs < 100) g_ws.settleMs = 100;
    bool ok = Matches("WsDetach", VA_WS_DETACH, kWsDetachOrig, sizeof kWsDetachOrig);
    ok &= Matches("WsBusy", VA_WS_BUSY, kWsBusyOrig, sizeof kWsBusyOrig);
    ok &= Matches("WsOwned", VA_WS_OWNED, kWsOwnedOrig, sizeof kWsOwnedOrig);
    ok &= Matches("WsRequest", VA_WS_REQUEST, kWsReqOrig, sizeof kWsReqOrig);
    const uint8_t* req = At<uint8_t>(VA_WS_MENU_REQ);
    ok &= req[0] == kWsMenuReqOp && *reinterpret_cast<const uint32_t*>(req + 1) == uint32_t(VA_WS_REQUESTED + g_delta);
    const uint8_t* sv = At<uint8_t>(VA_WS_MENU_SAVE);
    ok &= sv[0] == 0xC7 && sv[1] == 0x05 && *reinterpret_cast<const uint32_t*>(sv + 2) == uint32_t(VA_WS_SAVED + g_delta) &&
          *reinterpret_cast<const uint32_t*>(sv + 6) == 2;
    if (!ok) { Log("Weapon switch: signatures do not match. Not enabled."); return; }
    g_ws.enabled = true;
    g_ws.debug = GetPrivateProfileIntA("WeaponSwitch", "Debug", 0, ini) != 0;
    g_ws.freeze = GetPrivateProfileIntA("WeaponSwitch", "Freeze", 1, ini) != 0;   // 0 only for tests: it crashed after boss-weapon attacks
    g_ws.idleReset = GetPrivateProfileIntA("WeaponSwitch", "IdleReset", 1, ini) != 0 &&
                     Matches("WsSetAction", VA_WS_SET_ACTION, kWsSetActionOrig, sizeof kWsSetActionOrig);
    if (g_ws.debug) {
        const uint8_t* m = At<uint8_t>(VA_WS_MOTION_READ);   // MOVSX ECX, WORD PTR [EAX]
        if (m[0] == 0x0F && m[1] == 0xBF && m[2] == 0x08) AddVectoredExceptionHandler(1, WsCrashProbe);
        else Log("Weapon switch: crash probe not installed (bytes differ).");
    }
    Log("Weapon switch: ready (pad mask 0x%04X, key 0x%02X%s%s).", g_ws.padButton, g_ws.key, g_ws.debug ? ", debug log" : "", g_ws.freeze ? ", world stopped while loading" : "");
}
