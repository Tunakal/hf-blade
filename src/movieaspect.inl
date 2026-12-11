// Pre-rendered movies at 16:9 on other screens. See docs/RESEARCH.md section 26b.
// The cutscene movies (CRI Mana, movie/*.usm) are drawn by Hw::cPrimFTyuv (vtable 0x0165F194, draw = slot 1, 0x00FA5180):
// three YUV plane textures and one full-screen quad, so on screens that are not 16:9 they stretch. During that draw the
// viewport is narrowed to the centred 16:9 box, which shrinks the quad into it; the bars are cleared to black first
// when the movie is opaque.

static const uintptr_t VA_YUV_DRAW_SLOT = 0x0165F198, VA_YUV_DRAW = 0x00FA5180;
static const uintptr_t VA_DEVICE_PTR = 0x01F206D4;
static int g_movieDraws = 0;

static void __fastcall YuvDrawHook(uint8_t* prim, void*)
{
    typedef void(__thiscall* Fn)(void*);
    const Fn draw = reinterpret_cast<Fn>(VA_YUV_DRAW + g_delta);
    IDirect3DDevice9* dev = *At<IDirect3DDevice9*>(VA_DEVICE_PTR);
    D3DVIEWPORT9 vp;
    if (!dev || FAILED(dev->GetViewport(&vp)) || vp.Width == 0 || vp.Height == 0) { draw(prim); return; }
    D3DVIEWPORT9 box = vp;
    const float aspect = float(vp.Width) / float(vp.Height), want = 16.0f / 9.0f;
    if (aspect > want * 1.005f) {
        box.Width = DWORD(float(vp.Height) * want + 0.5f);
        box.X = vp.X + (vp.Width - box.Width) / 2;
    } else if (aspect < want * 0.995f) {
        box.Height = DWORD(float(vp.Width) / want + 0.5f);
        box.Y = vp.Y + (vp.Height - box.Height) / 2;
    } else { draw(prim); return; }
    // Blend mode bit (+0x100 & 0x40, see 0xfa5264): set for movies drawn over the scene (the title screen's alpha movie).
    if (!(prim[0x100] & 0x40)) {
        D3DRECT bars[2];
        if (box.Width != vp.Width) {
            bars[0] = { LONG(vp.X), LONG(vp.Y), LONG(box.X), LONG(vp.Y + vp.Height) };
            bars[1] = { LONG(box.X + box.Width), LONG(vp.Y), LONG(vp.X + vp.Width), LONG(vp.Y + vp.Height) };
        } else {
            bars[0] = { LONG(vp.X), LONG(vp.Y), LONG(vp.X + vp.Width), LONG(box.Y) };
            bars[1] = { LONG(vp.X), LONG(box.Y + box.Height), LONG(vp.X + vp.Width), LONG(vp.Y + vp.Height) };
        }
        dev->Clear(2, bars, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0, 0, 0), 1.0f, 0);
    }
    if (g_movieDraws++ == 0) Log("Movies: drawn in a %lux%lu box at (%lu, %lu) of %lux%lu.", box.Width, box.Height, box.X, box.Y, vp.Width, vp.Height);
    dev->SetViewport(&box);
    draw(prim);
    dev->SetViewport(&vp);
}

static void InstallMovieAspect()
{
    if (*At<uintptr_t>(VA_YUV_DRAW_SLOT) != VA_YUV_DRAW + g_delta) { Log("Movies: draw slot not matched, movies stay stretched."); return; }
    const uintptr_t hook = reinterpret_cast<uintptr_t>(&YuvDrawHook);
    WriteBytes(VA_YUV_DRAW_SLOT, &hook, sizeof hook);
    Log("Movies: pre-rendered cutscenes keep 16:9.");
}
