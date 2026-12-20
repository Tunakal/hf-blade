// Follow camera in real time ([Fixes] CameraFollowFix). See docs/RESEARCH.md section 33.
// The camera states ease their angles, distance and height toward a target by a fixed share of the gap per rendered
// frame: x += (target - x) * k. Above 60 fps the camera therefore caught up fps/60 times too fast. Each site is a
// "FMUL dword [k]"; its operand is pointed at 1 - (1 - k)^mult, which is k itself at 60 fps and with F9.

struct CamEase { uintptr_t constVa; float k; float now; };
static CamEase g_camEase[] = {
    { 0x0163B728, 0.10f, 0.10f },
    { 0x0163D194, 0.05f, 0.05f },
    { 0x0163D2D0, 0.06f, 0.06f },
    { 0x0163DB54, 0.04f, 0.04f },
    { 0x0163CCE0, 0.01f, 0.01f },
    { 0x0163DD68, 0.14f, 0.14f },
};
static const struct { uintptr_t va; uint8_t ease; } VA_CAM_EASE[] = {
    // yaw (+0x788) and pitch (+0x78C) steps toward the follow angle
    { 0x00DA242D, 0 }, { 0x00DA2466, 0 }, { 0x00DAA00F, 0 }, { 0x00DAA048, 0 }, { 0x00DAB133, 0 }, { 0x00DAB16C, 0 },
    { 0x00DAB206, 0 }, { 0x00DABFFA, 0 }, { 0x00DAC033, 0 }, { 0x00DAC8EC, 0 }, { 0x00DAC925, 0 }, { 0x00DAC9BF, 0 },
    { 0x00DAD1F3, 0 }, { 0x00DAD22C, 0 }, { 0x00DAD2C2, 0 }, { 0x00DAE2DA, 0 }, { 0x00DAE313, 0 },
    { 0x00DAA137, 1 }, { 0x00DAA1C5, 2 }, { 0x00DAB2FA, 2 }, { 0x00DACA6D, 2 },
    // yaw (+0x790) eased directly
    { 0x00DAA333, 1 }, { 0x00DACB18, 2 }, { 0x00DABB1B, 3 }, { 0x00DAB45C, 4 },
    // shoulder side (+0x800) and distance (+0x7F4)
    { 0x00DAA9F3, 0 }, { 0x00DABB65, 0 }, { 0x00DABAF9, 2 }, { 0x00DAC3E8, 2 }, { 0x00DAE6C8, 2 },
    // height of the followed point (+0x4C4)
    { 0x00DAB9D3, 5 }, { 0x00DACE7F, 5 }, { 0x00DAD66D, 5 },
};

static void UpdateCamEase()   // once per frame, after g_camScale
{
    for (CamEase& e : g_camEase) e.now = g_camScale == 1.0f ? e.k : 1.0f - powf(1.0f - e.k, g_camScale);
}

static void InstallCamFollow(const char* ini)
{
    if (!GetPrivateProfileIntA("Fixes", "CameraFollowFix", 1, ini)) { Log("Follow camera: off (CameraFollowFix=0)."); return; }
    bool ok = true;
    for (const auto& s : VA_CAM_EASE) {
        const uint8_t* p = At<uint8_t>(s.va);
        const uint32_t operand = *reinterpret_cast<const uint32_t*>(p + 2);
        if (p[0] == 0xD8 && p[1] == 0x0D && operand == uint32_t(g_camEase[s.ease].constVa + g_delta)) continue;
        Log("Signature mismatch at CamEase (0x%08X): %02X %02X %08X", (unsigned)(s.va + g_delta), p[0], p[1], operand);
        ok = false;
    }
    if (!ok) { Log("Follow camera: signatures do not match. Not applied."); return; }
    for (const auto& s : VA_CAM_EASE) {
        const uint32_t addr = uint32_t(reinterpret_cast<uintptr_t>(&g_camEase[s.ease].now));
        WriteBytes(s.va + 2, &addr, sizeof addr);
    }
    Log("Follow camera: eases toward its target in real time (%u sites).", (unsigned)_countof(VA_CAM_EASE));
}
