// Homing missile lock-on at any resolution ([Display] LockOnScale, GitHub issue 24). See docs/RESEARCH.md section 67.
// While Raiden aims, the game looks for targets in a box of 300 x 200 pixels to each side of the centre of the picture. It was made for
// 1280x720. With more pixels the same box covers less of the picture, so the enemy has to be closer to the centre. The box now keeps its share.
static const uintptr_t VA_LOCK_H = 0x00BC573A, VA_LOCK_W = 0x00BC5751;      // FLD 200.0 (up and down), FLD 300.0 (to the sides)
static const uintptr_t VA_LOCK_200 = 0x0163CF90, VA_LOCK_300 = 0x0163C7B0;
static const uintptr_t VA_LOCK_RENDER_W = 0x01F206DC, VA_LOCK_RENDER_H = 0x01F206E0;    // render size (int)
static float g_lockW = 300.0f, g_lockH = 200.0f;
static bool g_lockOn = false;

// Size of the picture against 1280x720. Wider than 16:9 shows more at the sides, taller than 16:9 more above and below: the smaller one counts.
static float LockScale(int width, int height)
{
    if (width < 320 || height < 200) return 1.0f;
    const float x = width / 1280.0f, y = height / 720.0f;
    return x < y ? x : y;
}
static void LockOnTick()    // each frame: the size can change in the options
{
    if (!g_lockOn) return;
    const float s = LockScale(*At<int>(VA_LOCK_RENDER_W), *At<int>(VA_LOCK_RENDER_H));
    g_lockW = 300.0f * s;
    g_lockH = 200.0f * s;
}
static bool LockLoads(uintptr_t va, uintptr_t constant)
{
    const uint8_t* p = At<uint8_t>(va);
    return p[0] == 0xD9 && p[1] == 0x05 && *reinterpret_cast<const uint32_t*>(p + 2) == uint32_t(constant + g_delta);
}
static void InstallLockOn(const char* ini)
{
    if (!GetPrivateProfileIntA("Display", "LockOnScale", 1, ini)) { Log("Homing missile lock-on: off (LockOnScale=0)."); return; }
    if (!LockLoads(VA_LOCK_H, VA_LOCK_200) || !LockLoads(VA_LOCK_W, VA_LOCK_300)) { Log("Homing missile lock-on: signatures do not match, not changed."); return; }
    const uint32_t h = uint32_t(reinterpret_cast<uintptr_t>(&g_lockH)), w = uint32_t(reinterpret_cast<uintptr_t>(&g_lockW));
    WriteBytes(VA_LOCK_H + 2, &h, 4);
    WriteBytes(VA_LOCK_W + 2, &w, 4);
    g_lockOn = true;
    Log("Homing missile lock-on: same part of the picture as at 1280x720.");
}
