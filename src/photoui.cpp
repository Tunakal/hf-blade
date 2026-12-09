// HF Blade: the photo-mode menu. See photoui.h.
//
// Dear ImGui (third_party/imgui, MIT) with its DX9 renderer. There is no Win32 platform backend: the
// pointer is our own, moved by the DirectInput deltas photomode.inl collects (the game moves and clips
// the Windows cursor), and keyboard / controller navigation is done here with the edges it sends.
// Drawn into the back buffer just before Present, so ReShade and Steam screenshots include it: the
// menu, the hint bar and the grid hide with Tab / Back; letterbox bars stay, they frame the shot.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d9.h>
#include <math.h>
#include <float.h>
#include <stdio.h>
#include <string.h>
#include "photoui.h"
#include "../third_party/imgui/imgui.h"
#include "../third_party/imgui/imgui_impl_dx9.h"

namespace pui {

static IDirect3DDevice9* g_dev = nullptr;
static bool   g_ready = false, g_failed = false;
static float  g_scale = 0.0f;             // back-buffer height / 1080 the style was built for
static ImVec2 g_cursor(-1.0f, -1.0f);
static int    g_tab = kTabCamera, g_row = 0;
static int    g_rowCount[kTabCount] = { 1, 1, 1, 1 };

static const ImU32 kRed      = IM_COL32(229, 25, 36, 255);
static const ImU32 kPanelBg  = IM_COL32(11, 13, 16, 214);
static const ImU32 kLine     = IM_COL32(255, 255, 255, 28);
static const ImVec4 kText    = ImVec4(0.95f, 0.96f, 0.97f, 1.0f);
static const ImVec4 kMuted   = ImVec4(0.62f, 0.66f, 0.70f, 1.0f);

static bool Init(IDirect3DDevice9* dev)
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    // Bahnschrift (Windows 10+) is a condensed DIN face close to the game's UI; Segoe UI otherwise.
    char dir[MAX_PATH], path[MAX_PATH];
    GetWindowsDirectoryA(dir, MAX_PATH);
    ImFont* font = nullptr;
    static const char* const kFonts[] = { "bahnschrift.ttf", "segoeui.ttf" };
    for (const char* name : kFonts) {
        _snprintf_s(path, _TRUNCATE, "%s\\Fonts\\%s", dir, name);
        if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES && (font = io.Fonts->AddFontFromFileTTF(path, 18.0f)) != nullptr) break;
    }
    if (!font) io.Fonts->AddFontDefault();
    if (!ImGui_ImplDX9_Init(dev)) { ImGui::DestroyContext(); return false; }
    g_dev = dev;
    return true;
}

static void ApplyStyle(float s)
{
    ImGuiStyle st;
    ImGui::StyleColorsDark(&st);
    st.WindowRounding = st.ChildRounding = st.FrameRounding = st.PopupRounding = 0.0f;
    st.ScrollbarRounding = st.GrabRounding = st.TabRounding = 0.0f;
    st.WindowBorderSize = st.FrameBorderSize = 0.0f;
    st.WindowPadding = ImVec2(20.0f, 16.0f);
    st.FramePadding = ImVec2(10.0f, 5.0f);
    st.ItemSpacing = ImVec2(10.0f, 7.0f);
    st.GrabMinSize = 8.0f;
    ImVec4* c = st.Colors;
    c[ImGuiCol_Text] = kText;
    c[ImGuiCol_TextDisabled] = kMuted;
    c[ImGuiCol_WindowBg] = ImVec4(0, 0, 0, 0);          // the panel shape is drawn by hand
    c[ImGuiCol_FrameBg] = ImVec4(1, 1, 1, 0.07f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(1, 1, 1, 0.12f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.90f, 0.10f, 0.14f, 0.30f);
    c[ImGuiCol_SliderGrab] = ImVec4(0.90f, 0.10f, 0.14f, 1.0f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(1.0f, 0.25f, 0.28f, 1.0f);
    c[ImGuiCol_Button] = ImVec4(1, 1, 1, 0.07f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.90f, 0.10f, 0.14f, 0.45f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.90f, 0.10f, 0.14f, 0.85f);
    c[ImGuiCol_Separator] = ImVec4(1, 1, 1, 0.12f);
    st.ScaleAllSizes(s);
    st.FontSizeBase = 18.0f;
    st.FontScaleMain = s;
    ImGui::GetStyle() = st;
}

static float Clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

// ---------------------------------------------------------------------------
// Rows: one setting per line. The selected row (arrow keys / d-pad, or the pointer) has a red bar;
// left / right change it, Enter / A activates it. The mouse works on the widgets directly.
// ---------------------------------------------------------------------------
static const Input* g_in = nullptr;
static int   g_rowIdx = 0;
static float g_labelW = 0.0f, g_s = 1.0f;
static bool  g_pointerMoved = false;

static bool RowStart(const char* label)
{
    const bool sel = g_rowIdx == g_row;
    ImGui::PushID(g_rowIdx);
    ImGui::BeginGroup();
    if (label) {
        ImGui::AlignTextToFramePadding();
        ImGui::PushStyleColor(ImGuiCol_Text, sel ? kText : kMuted);
        ImGui::TextUnformatted(label);
        ImGui::PopStyleColor();
        ImGui::SameLine(g_labelW);
    }
    ImGui::SetNextItemWidth(-FLT_MIN);
    return sel;
}

static void RowEnd(bool sel)
{
    ImGui::EndGroup();
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    if (g_in->cursor && ImGui::IsMouseHoveringRect(a, b) && (g_pointerMoved || ImGui::IsMouseClicked(0)))
        g_row = g_rowIdx;
    if (sel) ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(a.x - 12.0f * g_s, a.y), ImVec2(a.x - 8.0f * g_s, b.y), kRed);
    ImGui::PopID();
    ++g_rowIdx;
}

static bool RowSliderF(const char* label, float* v, float lo, float hi, float step, const char* fmt)
{
    const bool sel = RowStart(label);
    bool ch = ImGui::SliderFloat("##v", v, lo, hi, fmt, ImGuiSliderFlags_NoInput | ImGuiSliderFlags_AlwaysClamp);
    if (sel && g_in->left)  { *v = Clampf(*v - step, lo, hi); ch = true; }
    if (sel && g_in->right) { *v = Clampf(*v + step, lo, hi); ch = true; }
    RowEnd(sel);
    return ch;
}

static bool RowSliderI(const char* label, int* v, int lo, int hi, int step, const char* fmt)
{
    const bool sel = RowStart(label);
    bool ch = ImGui::SliderInt("##v", v, lo, hi, fmt, ImGuiSliderFlags_NoInput | ImGuiSliderFlags_AlwaysClamp);
    if (sel && g_in->left)  { *v = *v - step < lo ? lo : *v - step; ch = true; }
    if (sel && g_in->right) { *v = *v + step > hi ? hi : *v + step; ch = true; }
    RowEnd(sel);
    return ch;
}

static bool RowChoice(const char* label, int* v, const char* const* names, int n)
{
    const bool sel = RowStart(label);
    char text[64];
    _snprintf_s(text, _TRUNCATE, "<    %s    >##c", names[*v]);
    bool ch = false;
    if (ImGui::Button(text, ImVec2(-FLT_MIN, 0.0f))) { *v = (*v + 1) % n; ch = true; }
    if (sel && g_in->left) { *v = (*v + n - 1) % n; ch = true; }
    if (sel && (g_in->right || g_in->activate)) { *v = (*v + 1) % n; ch = true; }
    RowEnd(sel);
    return ch;
}

static bool RowToggle(const char* label, bool* v)
{
    const bool sel = RowStart(label);
    if (*v) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.90f, 0.10f, 0.14f, 0.70f));
    bool ch = ImGui::Button(*v ? "ON##t" : "OFF##t", ImVec2(-FLT_MIN, 0.0f));
    if (*v) ImGui::PopStyleColor();
    if (sel && (g_in->left || g_in->right || g_in->activate)) ch = true;
    if (ch) *v = !*v;
    RowEnd(sel);
    return ch;
}

static bool RowButton(const char* text)
{
    const bool sel = RowStart(nullptr);
    bool hit = ImGui::Button(text, ImVec2(-FLT_MIN, 0.0f));
    if (sel && g_in->activate) hit = true;
    RowEnd(sel);
    return hit;
}

// "Slot n": left = save, right / Enter = load (save when empty).
static void RowSlot(Model& m, int i)
{
    char label[32];
    _snprintf_s(label, _TRUNCATE, "Camera %d", i + 1);
    const bool sel = RowStart(label);
    const float w = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    if (ImGui::Button("Save##s", ImVec2(w, 0.0f))) m.reqSave = i;
    ImGui::SameLine();
    ImGui::BeginDisabled(!m.slotUsed[i]);
    if (ImGui::Button(m.slotUsed[i] ? "Load##l" : "empty##l", ImVec2(w, 0.0f))) m.reqLoad = i;
    ImGui::EndDisabled();
    if (sel && g_in->left) m.reqSave = i;
    if (sel && (g_in->right || g_in->activate)) { if (m.slotUsed[i]) m.reqLoad = i; else m.reqSave = i; }
    RowEnd(sel);
}

static void Note(const char* text)
{
    ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

static void KeyLine(const char* key, const char* what)
{
    ImGui::TextUnformatted(key);
    ImGui::SameLine(g_labelW);
    ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
    ImGui::TextUnformatted(what);
    ImGui::PopStyleColor();
}

static void TabCamera(Model& m)
{
    RowSliderF("Field of view", &m.fovDeg, 5.0f, 120.0f, 1.0f, "%.0f\xC2\xB0");
    RowSliderF("Roll", &m.rollDeg, -180.0f, 180.0f, 1.0f, "%.0f\xC2\xB0");
    RowSliderI("Move speed", &m.speedCm, 25, 2000, 25, "%d cm/s");
    if (m.mouse) {
        RowSliderI("Mouse speed", &m.sensPct, 10, 400, 10, "%d%%");
        RowToggle("Invert mouse Y", &m.invertY);
    }
    RowToggle("Orbit subject", &m.orbit);
    if (RowButton("Portrait  (roll 90\xC2\xB0 / back)")) m.reqPortrait = true;
    if (RowButton("Reset roll and field of view")) m.reqResetLens = true;
    if (RowButton("Back to the start position")) m.reqResetCam = true;
    ImGui::Separator();
    for (int i = 0; i < kSlots; ++i) RowSlot(m, i);
}

static void TabTime(Model& m)
{
    RowToggle("Slow motion", &m.slowMo);
    static const char* const kSlowNames[kSlowCount] = { "5%", "10%", "25%", "50%" };
    RowChoice("Speed", &m.slowIdx, kSlowNames, kSlowCount);
    ImGui::BeginDisabled(m.slowMo);
    if (RowButton("Step one frame") && !m.slowMo) m.reqStep = true;
    ImGui::EndDisabled();
    ImGui::Spacing();
    Note(m.slowMo ? "The world runs slowed down. Enemies keep acting while you cannot move."
                  : "The world is frozen. Step it forward 1/60 s at a time to catch a cut or a spark.");
}

static void TabView(Model& m)
{
    RowToggle("Game HUD", &m.gameHud);
    static const char* const kGrids[kGridCount] = { "Off", "Thirds", "Golden ratio", "Centre" };
    RowChoice("Grid", &m.grid, kGrids, kGridCount);
    static const char* const kBoxes[kBoxCount] = { "Off", "2.39 : 1", "1.85 : 1", "4 : 5", "1 : 1" };
    RowChoice("Letterbox", &m.box, kBoxes, kBoxCount);
    RowToggle("Hint bar", &m.hints);
    ImGui::Spacing();
    Note("The grid hides with the menu. Letterbox bars stay in the picture.");
}

static void TabKeys(const Model& m)
{
    ImGui::TextDisabled("KEYBOARD AND MOUSE");
    KeyLine("W A S D", "move");
    KeyLine("Space / Ctrl", "up / down");
    KeyLine(m.mouse ? "Mouse, arrows" : "Arrow keys", "look (menu open: hold RMB)");
    KeyLine("Wheel, Z / X", "zoom");
    KeyLine("Q / E", "roll");
    KeyLine("Shift / Alt", "faster / slower");
    KeyLine("F / G", "step frame / slow motion");
    KeyLine("1 2 3", "load camera");
    KeyLine("O / P", "orbit / portrait");
    KeyLine("R", "reset roll and zoom");
    KeyLine("H", "game HUD");
    KeyLine("Tab", "show / hide this menu");
    ImGui::Spacing();
    ImGui::TextDisabled("CONTROLLER");
    KeyLine("Sticks", "move / look");
    KeyLine("LT / RT", "down / up");
    KeyLine("LB / RB", "roll (menu: tabs)");
    KeyLine("D-pad", "zoom, step, slow (menu: select)");
    KeyLine("A / Y / X", "confirm / reset / game HUD");
    KeyLine("Back", "show / hide this menu");
}

static void Panel(const Input& in, Model& m, float W, float H, float s)
{
    if (in.tabPrev) { g_tab = (g_tab + kTabCount - 1) % kTabCount; g_row = 0; }
    if (in.tabNext) { g_tab = (g_tab + 1) % kTabCount; g_row = 0; }
    if (in.up && g_row > 0) --g_row;
    if (in.down && g_row < g_rowCount[g_tab] - 1) ++g_row;

    const float margin = 28.0f * s, w = W * 0.235f > 400.0f * s ? W * 0.235f : 400.0f * s;
    ImGui::SetNextWindowPos(ImVec2(margin, margin * 1.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(w, 0.0f), ImVec2(w, H - margin * 5.0f));
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoNav | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing;
    ImGui::Begin("##hfb_photo", nullptr, flags);
    {   // panel: dark plate with the top-right and bottom-left corners cut, red rule on top
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 p = ImGui::GetWindowPos(), z = ImGui::GetWindowSize();
        const float c = 16.0f * s;
        const ImVec2 pts[6] = { p, ImVec2(p.x + z.x - c, p.y), ImVec2(p.x + z.x, p.y + c), ImVec2(p.x + z.x, p.y + z.y),
                                ImVec2(p.x + c, p.y + z.y), ImVec2(p.x, p.y + z.y - c) };
        dl->AddConvexPolyFilled(pts, 6, kPanelBg);
        dl->AddLine(p, ImVec2(p.x + z.x - c, p.y), kRed, 3.0f * s);
    }
    g_s = s;
    g_labelW = 165.0f * s;
    ImGui::PushFont(nullptr, 15.0f);
    ImGui::TextDisabled("HF BLADE  //  PHOTO MODE");
    ImGui::PopFont();
    ImGui::Spacing();

    static const char* const kTabs[kTabCount] = { "CAMERA", "TIME", "VIEW", "KEYS" };
    ImGui::PushFont(nullptr, 19.0f);
    for (int t = 0; t < kTabCount; ++t) {
        if (t) ImGui::SameLine(0.0f, 22.0f * s);
        ImGui::PushStyleColor(ImGuiCol_Text, t == g_tab ? kText : kMuted);
        ImGui::TextUnformatted(kTabs[t]);
        ImGui::PopStyleColor();
        const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        if (t == g_tab) ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(a.x, b.y + 2.0f * s), ImVec2(b.x, b.y + 4.0f * s), kRed);
        if (in.cursor && ImGui::IsItemHovered() && ImGui::IsMouseClicked(0) && g_tab != t) { g_tab = t; g_row = 0; }
    }
    ImGui::PopFont();
    {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x, p.y + 4.0f * s), ImVec2(p.x + ImGui::GetContentRegionAvail().x, p.y + 4.0f * s), kLine);
        ImGui::Dummy(ImVec2(0.0f, 10.0f * s));
    }

    g_rowIdx = 0;
    switch (g_tab) {
    case kTabCamera: TabCamera(m); break;
    case kTabTime:   TabTime(m); break;
    case kTabView:   TabView(m); break;
    default:         TabKeys(m); break;
    }
    g_rowCount[g_tab] = g_rowIdx > 0 ? g_rowIdx : 1;
    if (g_row >= g_rowCount[g_tab]) g_row = g_rowCount[g_tab] - 1;
    ImGui::End();
}

static void Hints(const Input& in, float H, float s)
{
    const char* text = in.usingPad
        ? "Back  hide menu      LB / RB  tabs      D-pad  select and change      A  confirm      F10  exit"
        : "Tab  hide menu      RMB  look      Wheel  zoom      F  step      G  slow motion      F10  exit";
    const float margin = 28.0f * s;
    ImGui::SetNextWindowPos(ImVec2(margin, H - margin), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
    ImGui::SetNextWindowBgAlpha(0.0f);
    ImGui::Begin("##hfb_hints", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing);
    const ImVec2 p = ImGui::GetWindowPos(), z = ImGui::GetWindowSize();
    ImGui::GetWindowDrawList()->AddRectFilled(p, ImVec2(p.x + z.x, p.y + z.y), kPanelBg);
    ImGui::GetWindowDrawList()->AddRectFilled(p, ImVec2(p.x + 3.0f * s, p.y + z.y), kRed);
    ImGui::TextUnformatted(text);
    ImGui::End();
}

// Letterbox bars (always, they frame the shot) and the composition grid (menu only).
static void Guides(const Model& m, bool menu, float W, float H, float s)
{
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    float x0 = 0.0f, y0 = 0.0f, x1 = W, y1 = H;
    static const float kAspect[kBoxCount] = { 0.0f, 2.39f, 1.85f, 0.8f, 1.0f };
    if (m.box > kBoxOff && m.box < kBoxCount) {
        const float a = kAspect[m.box];
        if (W / H > a) { const float bw = (W - H * a) * 0.5f; x0 = bw; x1 = W - bw; dl->AddRectFilled(ImVec2(0, 0), ImVec2(bw, H), IM_COL32_BLACK); dl->AddRectFilled(ImVec2(W - bw, 0), ImVec2(W, H), IM_COL32_BLACK); }
        else           { const float bh = (H - W / a) * 0.5f; y0 = bh; y1 = H - bh; dl->AddRectFilled(ImVec2(0, 0), ImVec2(W, bh), IM_COL32_BLACK); dl->AddRectFilled(ImVec2(0, H - bh), ImVec2(W, H), IM_COL32_BLACK); }
    }
    if (!menu || m.grid == kGridOff) return;
    const ImU32 col = IM_COL32(255, 255, 255, 110);
    const float t = s > 1.0f ? s : 1.0f, w = x1 - x0, h = y1 - y0;
    if (m.grid == kGridCross) {
        dl->AddLine(ImVec2(x0 + w * 0.5f, y0), ImVec2(x0 + w * 0.5f, y1), col, t);
        dl->AddLine(ImVec2(x0, y0 + h * 0.5f), ImVec2(x1, y0 + h * 0.5f), col, t);
        return;
    }
    const float f = m.grid == kGridGolden ? 0.382f : 1.0f / 3.0f;
    const float ks[2] = { f, 1.0f - f };
    for (float k : ks) {
        dl->AddLine(ImVec2(x0 + w * k, y0), ImVec2(x0 + w * k, y1), col, t);
        dl->AddLine(ImVec2(x0, y0 + h * k), ImVec2(x1, y0 + h * k), col, t);
    }
}

void Draw(void* device, const Input& in, Model& m)
{
    IDirect3DDevice9* dev = static_cast<IDirect3DDevice9*>(device);
    if (!dev || g_failed || dev->TestCooperativeLevel() != D3D_OK) return;
    if (!g_ready) {
        if (!Init(dev)) { g_failed = true; return; }
        g_ready = true;
    }
    if (dev != g_dev) return;   // the game made a new device; ours is tied to the first one
    IDirect3DSurface9* bb = nullptr;
    if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) || !bb) return;
    D3DSURFACE_DESC desc;
    bb->GetDesc(&desc);
    const float W = float(desc.Width), H = float(desc.Height), s = H / 1080.0f;
    if (fabsf(s - g_scale) > 0.001f) { ApplyStyle(s); g_scale = s; }

    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(W, H);
    io.DeltaTime = in.dt > 0.0001f ? in.dt : 1.0f / 60.0f;
    if (g_cursor.x < 0.0f) g_cursor = ImVec2(W * 0.5f, H * 0.5f);
    g_pointerMoved = false;
    if (in.cursor && (in.mouseDx != 0.0f || in.mouseDy != 0.0f)) {
        const float k = s > 1.0f ? s : 1.0f;
        g_cursor.x = Clampf(g_cursor.x + in.mouseDx * k, 0.0f, W - 1.0f);
        g_cursor.y = Clampf(g_cursor.y + in.mouseDy * k, 0.0f, H - 1.0f);
        g_pointerMoved = true;
    }
    io.AddMousePosEvent(in.cursor ? g_cursor.x : -FLT_MAX, in.cursor ? g_cursor.y : -FLT_MAX);
    io.AddMouseButtonEvent(0, in.cursor && in.lmb);
    io.MouseDrawCursor = in.cursor;

    g_in = &in;
    ImGui_ImplDX9_NewFrame();
    ImGui::NewFrame();
    Guides(m, in.menu, W, H, s);
    if (in.menu) {
        Panel(in, m, W, H, s);
        if (m.hints) Hints(in, H, s);
    }
    ImGui::Render();
    g_in = nullptr;

    // Draw into the back buffer with our own state, then give the game its state back
    // (render targets and the viewport are not part of a state block).
    IDirect3DStateBlock9* sb = nullptr;
    if (FAILED(dev->CreateStateBlock(D3DSBT_ALL, &sb)) || !sb) { bb->Release(); return; }
    sb->Capture();
    IDirect3DSurface9* oldRt = nullptr;
    IDirect3DSurface9* oldDs = nullptr;
    D3DVIEWPORT9 oldVp;
    dev->GetRenderTarget(0, &oldRt);
    dev->GetDepthStencilSurface(&oldDs);
    dev->GetViewport(&oldVp);
    dev->SetRenderTarget(0, bb);
    dev->SetDepthStencilSurface(nullptr);
    D3DVIEWPORT9 vp = { 0, 0, desc.Width, desc.Height, 0.0f, 1.0f };
    dev->SetViewport(&vp);
    dev->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
    dev->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, 0);
    if (SUCCEEDED(dev->BeginScene())) {
        ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
        dev->EndScene();
    }
    if (oldRt) { dev->SetRenderTarget(0, oldRt); oldRt->Release(); }
    dev->SetDepthStencilSurface(oldDs);
    if (oldDs) oldDs->Release();
    dev->SetViewport(&oldVp);
    sb->Apply();
    sb->Release();
    bb->Release();
}

long __stdcall ResetHook(void* device, void* params)
{
    IDirect3DDevice9* dev = static_cast<IDirect3DDevice9*>(device);
    if (g_ready && dev == g_dev) ImGui_ImplDX9_InvalidateDeviceObjects();
    return dev->Reset(static_cast<D3DPRESENT_PARAMETERS*>(params));
}

} // namespace pui
