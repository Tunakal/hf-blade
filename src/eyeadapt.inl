// Eye adaptation without holding the game up ([General] EyeAdaptFix). See docs/RESEARCH.md section 30.
// Once per frame 0x00EAE710 reads one pixel, the average scene colour, back from the graphics card and moves the exposure one fixed
// step towards it. Through dgVoodoo that read waits until the card has finished everything it was given (2 ms and more), so the game
// and the card take turns instead of working at the same time. And with a step per frame the eye adapts faster the higher the fps.
// Here the step is made 60 times a second from the last pixel known; the pixel is read again each time, or, if reading is slow,
// 10 times a second.
static const uintptr_t VA_LUMA_INDEX = 0x00EAE744, VA_LUMA_LOCK_CALL = 0x00EAE766, VA_LUMA_UNLOCK_CALL = 0x00EAE7E0;
static const uintptr_t VA_TEX_LOCK_READ = 0x00F97440, VA_TEX_UNLOCK = 0x00F97510;
static const uint8_t kLumaIndexOrig[] = { 0x85, 0xC0, 0x75, 0x07, 0xB8, 0x03, 0x00, 0x00, 0x00, 0xEB, 0x01, 0x48 };   // EAX = (EAX - 1) mod 4
static int    g_lumaReads = 0;      // for the log
static double g_lumaMs = 0;

// In place of the game's lock. Bits = null makes the caller leave the exposure alone this frame.
static int __fastcall LumaLock(uint8_t* tex, void*, void** bits, int* pitch)
{
    static uint32_t pixel = 0;
    static bool known = false;
    static double due = 0;
    static double cost = 0;         // ms per read, smoothed
    static int64_t readAt = 0;
    *bits = nullptr; *pitch = 0;
    due += *At<float>(VA_FRAME_MULT);
    if (due > 2.0) due = 2.0;
    if (due < 1.0) return 1;
    due -= 1.0;
    const int64_t a = Now();
    if (!known || cost < 0.5 || a - readAt > g_freq.QuadPart / 10) {
        IDirect3DTexture9* t = *reinterpret_cast<IDirect3DTexture9**>(tex + 0x20);
        D3DLOCKED_RECT r;
        if (t && SUCCEEDED(t->LockRect(0, &r, nullptr, D3DLOCK_READONLY))) {
            pixel = *static_cast<const uint32_t*>(r.pBits);
            t->UnlockRect(0);
            known = true;
        }
        readAt = Now();
        const double ms = double(readAt - a) * 1000.0 / double(g_freq.QuadPart);
        cost += (ms - cost) * 0.2;
        g_lumaMs += ms;
        ++g_lumaReads;
    }
    if (known) { *bits = &pixel; *pitch = 4; }
    return 1;
}

static int __fastcall LumaUnlock(uint8_t*, void*) { return 1; }   // LumaLock has unlocked it already

static void InstallEyeAdapt(const char* ini)
{
    if (!GetPrivateProfileIntA("General", "EyeAdaptFix", cfg::kEyeAdaptFix, ini)) { Log("Eye adaptation: as in the game (EyeAdaptFix=0)."); return; }
    const auto calls = [](uintptr_t va, uintptr_t target) {
        const uint8_t* p = At<uint8_t>(va);
        return p[0] == 0xE8 && va + 5 + *reinterpret_cast<const int32_t*>(p + 1) == target;
    };
    if (!Matches("LumaIndex", VA_LUMA_INDEX, kLumaIndexOrig, sizeof kLumaIndexOrig) ||
        !calls(VA_LUMA_LOCK_CALL, VA_TEX_LOCK_READ) || !calls(VA_LUMA_UNLOCK_CALL, VA_TEX_UNLOCK)) {
        Log("Eye adaptation: signatures do not match. Not changed.");
        return;
    }
    uint8_t code[sizeof kLumaIndexOrig];
    memset(code, 0x90, sizeof code);
    code[0] = 0x40;                                  // INC EAX: the oldest of the ring of four
    code[1] = 0x83; code[2] = 0xE0; code[3] = 3;     // AND EAX, 3
    WriteBytes(VA_LUMA_INDEX, code, sizeof code);
    WriteCall(VA_LUMA_LOCK_CALL, &LumaLock, 5);
    WriteCall(VA_LUMA_UNLOCK_CALL, &LumaUnlock, 5);
    Log("Eye adaptation: 60 steps a second, without waiting for the graphics card every frame.");
}
