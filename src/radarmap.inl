// The radar map on screens that are not 16:9 (part of [Display] HudAspect). See docs/RESEARCH.md section 53.
// The buildings on the radar are a 3D model in front of the game camera; the frame, Raiden's mark, the grid and the icons
// are UI. The HUD scaling moved the UI part only, so the model kept its old place: at 1920x1200 its centre was 36 pixels
// above Raiden's mark, the map turned around that point, and the enemies' dots ran through walls.
//  - The game asks for the world position under a screen point, the centre of the frame in UI pixels, and puts the model
//    there: it gets the point where that centre is drawn.
//  - The icons are the model's own points, projected to the screen: like the other markers they go through UiWorldToScreen.
//  - The grid uses the way from the centre to the model's origin, in screen pixels: that way is kept as it is.
static const uintptr_t VA_SCREEN_TO_WORLD = 0x00D9FAB0;                                   // thiscall (vec* out, const vec* screen)
static const uintptr_t VA_RADAR_CENTRE_CALLS[] = { 0x00C2FF1A };
static const uintptr_t VA_RADAR_GRID_CALLS[]   = { 0x00C4696F };
static const uintptr_t VA_RADAR_ICON_CALLS[]   = { 0x00C46CEF, 0x00C46D76, 0x00C46DF5, 0x00C46E7E };
static const float kRadarX = 1094.0f / 1280.0f, kRadarY = 144.0f / 720.0f;                // the centre, as the game has it

// Where the renderer draws a UI pixel.
static void UiToScreen(const UiScale& s, float& x, float& y)
{
    x = s.w * 0.5f + (x - s.w * 0.5f) * s.kx;
    y = s.h * 0.5f + (y - s.h * 0.5f) * s.ky;
}

static int __fastcall RadarCentre(void* cam, void*, float* out, const float* screen)
{
    typedef int(__thiscall* Fn)(void*, float*, const float*);
    alignas(16) float p[4] = { screen[0], screen[1], screen[2], screen[3] };
    UiToScreen(GetUiScale(), p[0], p[1]);
    return reinterpret_cast<Fn>(VA_SCREEN_TO_WORLD + g_delta)(cam, out, p);
}

static int __fastcall RadarGrid(void* cam, void*, float* out, const void* pos)
{
    typedef int(__thiscall* Fn)(void*, float*, const void*);
    const int ok = reinterpret_cast<Fn>(VA_WORLD_TO_SCREEN + g_delta)(cam, out, pos);
    if (ok) {   // the game subtracts the centre in UI pixels next
        const UiScale s = GetUiScale();
        const float cx = s.w * kRadarX, cy = s.h * kRadarY;
        float x = cx, y = cy;
        UiToScreen(s, x, y);
        out[0] += cx - x;
        out[1] += cy - y;
    }
    return ok;
}

static void InstallRadarMap()
{
    if (!UiCallsTo(VA_RADAR_CENTRE_CALLS, _countof(VA_RADAR_CENTRE_CALLS), VA_SCREEN_TO_WORLD) ||
        !UiCallsTo(VA_RADAR_GRID_CALLS, _countof(VA_RADAR_GRID_CALLS), VA_WORLD_TO_SCREEN) ||
        !UiCallsTo(VA_RADAR_ICON_CALLS, _countof(VA_RADAR_ICON_CALLS), VA_WORLD_TO_SCREEN)) return;
    for (uintptr_t va : VA_RADAR_CENTRE_CALLS) WriteCall(va, &RadarCentre, 5);
    for (uintptr_t va : VA_RADAR_GRID_CALLS) WriteCall(va, &RadarGrid, 5);
    for (uintptr_t va : VA_RADAR_ICON_CALLS) WriteCall(va, &UiWorldToScreen, 5);
    Log("Radar: the map stays under its icons on screens that are not 16:9.");
}
