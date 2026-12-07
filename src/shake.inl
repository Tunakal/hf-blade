// Screen shake ([Display] ScreenShake, percent). See docs/RESEARCH.md section 27.
// Every frame the camera asks the shake manager for the strongest of 16 active shakes, as an eye offset and a
// rotation (0x00db1e20). Both are scaled. Cutscene cameras that shake by themselves are not affected.

static const uintptr_t VA_SHAKE = 0x00DB1E20;   // thiscall (float* pos, float* rot, eye, target, up)
static const uintptr_t VA_SHAKE_CALLS[] = { 0x00DB540B, 0x00DB1FB0 };
static float g_shakeScale = 1.0f;
static bool  g_shakeReady = false;

static void* __fastcall ShakeHook(void* mgr, void*, float* pos, float* rot, const void* eye, const void* target, const void* up)
{
    typedef void*(__thiscall* Fn)(void*, float*, float*, const void*, const void*, const void*);
    void* r = reinterpret_cast<Fn>(VA_SHAKE + g_delta)(mgr, pos, rot, eye, target, up);
    for (int i = 0; i < 3; ++i) { pos[i] *= g_shakeScale; rot[i] *= g_shakeScale; }
    return r;
}

static void ShakeReadIni(bool log)   // also when the launcher changes the ini while the game runs
{
    if (!g_shakeReady) return;
    int pct = GetPrivateProfileIntA("Display", "ScreenShake", cfg::kScreenShake, g_ini);
    pct = pct < 0 ? 0 : pct > 100 ? 100 : pct;
    const float s = float(pct) / 100.0f;
    if (log || s != g_shakeScale) Log("Screen shake: %d%%.", pct);
    g_shakeScale = s;
}

static void InstallShake()
{
    for (uintptr_t va : VA_SHAKE_CALLS) {
        const uint8_t* p = At<uint8_t>(va);
        if (p[0] != 0xE8 || va + 5 + *reinterpret_cast<const int32_t*>(p + 1) != VA_SHAKE) {
            Log("Signature mismatch at the screen shake (0x%08X). ScreenShake not applied.", (unsigned)(va + g_delta));
            return;
        }
    }
    g_shakeReady = true;
    ShakeReadIni(true);
    for (uintptr_t va : VA_SHAKE_CALLS) WriteCall(va, &ShakeHook, 5);
}
