// A full-screen layer that the game sizes by the screen height, so it stops at 16:9 on wider screens. See docs/RESEARCH.md 26d.
// Radial blur (esp09, EspShaderScreenBlur): when Blade Mode starts and when Raiden crushes a spine. Its mesh is 12.8 x 7.2
// units around a pivot of 0.5, x from -6.9 to 5.9, built in 0x00F2F790 from two double constants, then scaled by 1.1 screen
// heights. The two instructions read our own, wider constants (0x016DF750 is also used elsewhere). The mesh has no texture
// coordinates of its own, so nothing is stretched.

static const uintptr_t VA_BLUR_X0 = 0x00F2F86C, VA_BLUR_X1 = 0x00F2F8AD;                 // FLD / FADD qword ptr [imm32]
static const uintptr_t VA_BLUR_K0 = 0x016DF760, VA_BLUR_K1 = 0x016DF750;                 // 6.9 and 5.9
static double g_blurX0 = 6.9, g_blurX1 = 5.9;

static void InstallWideLayers()
{
    const float wide = *At<float>(VA_CAM_ASPECT) / (16.0f / 9.0f);
    if (wide <= 1.005f) return;
    const uint8_t *a = At<uint8_t>(VA_BLUR_X0), *b = At<uint8_t>(VA_BLUR_X1);
    auto operand = [](const uint8_t* p) { return *reinterpret_cast<const uint32_t*>(p + 2); };
    if (a[0] == 0xDD && a[1] == 0x05 && operand(a) == uint32_t(VA_BLUR_K0 + g_delta) &&
        b[0] == 0xDC && b[1] == 0x05 && operand(b) == uint32_t(VA_BLUR_K1 + g_delta)) {
        g_blurX0 = 6.4 * wide + 0.5;
        g_blurX1 = 6.4 * wide - 0.5;
        const double *p0 = &g_blurX0, *p1 = &g_blurX1;
        WriteBytes(VA_BLUR_X0 + 2, &p0, sizeof p0);
        WriteBytes(VA_BLUR_X1 + 2, &p1, sizeof p1);
        Log("Wide layers: the radial blur covers the screen.");
    } else Log("Signature mismatch at the radial blur. It stays 16:9 wide.");
}
