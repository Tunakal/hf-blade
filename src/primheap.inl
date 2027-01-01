// The game's drawing memory for one frame (GitHub issue 24: menus that flicker above 1080p). See docs/RESEARCH.md section 66.
// Interface parts, texts and effects of a frame come from three blocks of fixed size (each for two frames): objects, vertices, indices. When
// one is full the game skips the part without a word. At 2560x1440 one effect alone took 1.63 of the 1.72 MB of vertices, and the table, rows and
// buttons of a menu with a box in front of it no longer fitted. The blocks for vertices and indices now grow with the number of pixels.
static const uintptr_t VA_PRIM_SIZES[] = { 0x00A521FC, 0x00A53234 };        // three times MOV [ESP+n], size
static const uintptr_t VA_PRIM_HEAPS = 0x01EDD490;                          // the current block of each kind
static const uintptr_t VA_DEBUG_PRINT = 0x00DD5650;                         // RET, 15 bytes of padding
static const uint8_t kPrimSizes[24] = { 0xC7, 0x44, 0x24, 0x10, 0x00, 0x00, 0x28, 0x00, 0xC7, 0x44, 0x24, 0x14, 0x00, 0xA0, 0x34, 0x00, 0xC7, 0x44, 0x24, 0x18, 0x00, 0xB0, 0x20, 0x00 };
static int g_primLog = 0;

// Diagnostic ([Display] LogUiOrder=1): the game's own messages, and the most that was used of each block.
struct PrimMsg { uintptr_t text, ret; int n; };
static PrimMsg g_primMsg[64];
static void __cdecl PrimPrint(const char* text, ...)
{
    const uintptr_t ret = uintptr_t(_ReturnAddress()), t = uintptr_t(text);
    for (PrimMsg& m : g_primMsg) {
        if (m.n && (m.text != t || m.ret != ret)) continue;
        m.text = t; m.ret = ret; ++m.n;
        return;
    }
}
static void PrimTick()   // once per frame after Present
{
    if (!g_primLog) return;
    static uint32_t most[3] = {}, cap[3] = {};
    for (int i = 0; i < 3; ++i) {
        const uint32_t* h = *reinterpret_cast<const uint32_t* const*>(At<uint8_t>(VA_PRIM_HEAPS) + i * 4);
        if (!h) continue;
        const uint32_t used = h[i ? 0x14 / 4 : 0x10 / 4], size = h[i ? 0x10 / 4 : 0x0C / 4];
        if (used > most[i]) most[i] = used;
        cap[i] = size;
    }
    static ULONGLONG since = 0;
    const ULONGLONG t = GetTickCount64();
    if (t - since < 1000) return;
    since = t;
    Log("prim heap: objects %u of %u, vertices %u of %u, indices %u of %u", most[0], cap[0], most[1], cap[1], most[2], cap[2]);
    for (PrimMsg& m : g_primMsg) if (m.n) Log("prim heap: message %08X from %08X: %d times", unsigned(m.text - g_delta), unsigned(m.ret - g_delta), m.n);
    memset(most, 0, sizeof most); memset(g_primMsg, 0, sizeof g_primMsg);
}
// Size of block i (0 objects, 1 vertices, 2 indices) for a render size. At 1920x1080 and below the game's own size was enough.
static uint32_t PrimBlockSize(int i, int width, int height)
{
    const uint32_t game = *reinterpret_cast<const uint32_t*>(kPrimSizes + i * 8 + 4);
    double pixels = double(width) * height / (1920.0 * 1080.0);
    if (i == 0 || pixels <= 1.0) return game;
    if (pixels > 8.0) pixels = 8.0;                             // 2 x 17 MB of vertices; the exe has 2 GB in all
    return (uint32_t(game * pixels * 1.25) + 0xFFF) & ~0xFFFu;
}
static void InstallPrimHeap(const char* ini, int width, int height)
{
    g_primLog = GetPrivateProfileIntA("Display", "LogUiOrder", 0, ini);
    if (g_primLog && *At<uint8_t>(VA_DEBUG_PRINT) == 0xC3) WriteJmp(VA_DEBUG_PRINT, reinterpret_cast<const void*>(&PrimPrint), 5);
    if (width <= 0 || height <= 0 || PrimBlockSize(1, width, height) == PrimBlockSize(1, 1920, 1080)) return;
    bool ok = true;
    for (uintptr_t va : VA_PRIM_SIZES) ok &= Matches("PrimSizes", va, kPrimSizes, sizeof kPrimSizes);
    if (!ok) { Log("Drawing memory: signatures do not match, menus can flicker at this size."); return; }
    for (uintptr_t va : VA_PRIM_SIZES) for (int i = 1; i < 3; ++i) {
        const uint32_t size = PrimBlockSize(i, width, height);
        WriteBytes(va + i * 8 + 4, &size, 4);
    }
    Log("Drawing memory: %.1f MB of vertices per frame for %dx%d (the game has 1.6).", PrimBlockSize(1, width, height) / 2097152.0, width, height);
}
