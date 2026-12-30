// Culling frustum at the screen's aspect. See docs/RESEARCH.md section 11b.
// Every game camera carries a frustum at +0x2D0, next to its projection. The model visibility test (0x00A134E0) hides what is
// outside it. It is built with a fixed 16:9 aspect (PUSH 9; PUSH 16) and gets the camera's own vertical FOV each frame, so on
// wider screens objects near the left and right edges vanished, and with Vert+ on taller screens those near the top and bottom.
// The two per-frame FOV updates now give it the aspect and the FOV the projection uses. The third call is the frustum the
// shadow maps are fitted to (0x00A3C710): on taller screens shadows were missing at the top and bottom edge.

static const uintptr_t VA_FRUSTUM_FOV = 0x00DE59F0;                                       // thiscall (float fov), RET 4
static const uintptr_t VA_FRUSTUM_FOV_CALLS[] = { 0x00DB8113, 0x00DA8529, 0x00A3C7B8 };   // cCameraApp, the base camera, the shadow maps
static const size_t    FRUSTUM_ASPECT = 0x60;

static void __fastcall FrustumFovHook(uint8_t* frustum, void*, float fov)
{
    typedef void(__thiscall* Fn)(void*, float);
    float* aspect = reinterpret_cast<float*>(frustum + FRUSTUM_ASPECT);
    const float want = *At<float>(VA_CAM_ASPECT);
    if (fabsf(*aspect - 16.0f / 9.0f) < 1e-3f) *aspect = want;
    if (g_fovAspect != 0.0f && g_fovK != 1.0f && fabsf(*aspect - want) < 1e-3f) fov = 2.0f * atanf(tanf(fov * 0.5f) * g_fovK);
    reinterpret_cast<Fn>(VA_FRUSTUM_FOV + g_delta)(frustum, fov);
}

static void InstallViewFrustum()
{
    for (uintptr_t va : VA_FRUSTUM_FOV_CALLS) {
        const uint8_t* p = At<uint8_t>(va);
        if (p[0] != 0xE8 || va + 5 + *reinterpret_cast<const int32_t*>(p + 1) != VA_FRUSTUM_FOV) {
            Log("Signature mismatch at FrustumFov 0x%08X. Objects at the screen edges may disappear.", (unsigned)(va + g_delta));
            return;
        }
    }
    for (uintptr_t va : VA_FRUSTUM_FOV_CALLS) WriteCall(va, &FrustumFovHook, 5);
    Log("Culling: objects are tested against the screen's %.4f view, not 16:9.", *At<float>(VA_CAM_ASPECT));
}
