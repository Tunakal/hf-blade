// [Display] LogUiOrder=1 (diagnostic, menu flicker of GitHub issue 4): what the UI queues, frame by frame. Read only.
// Every 2 s: quads per frame, equal order numbers from different threads, quads whose colour or texture changes for one frame and back,
// the quads that change most often, and quads that keep their place on the screen but move in the drawing order.
extern "C" { int32_t g_logUiOrder = 0; }
struct UiQ { uint32_t order, slot, thread, vtbl, tex, place; float c[4]; };
static const int kUiMax = 1500;
static struct UiFrame { UiQ q[kUiMax]; int n; } g_uiF[3];
static UiFrame *g_uiNow = &g_uiF[0], *g_uiP1 = &g_uiF[1], *g_uiP2 = &g_uiF[2];
static SRWLOCK g_uiLock = SRWLOCK_INIT;
struct UiStat { uint32_t order, tex, tex2; int n; float a[4], b[4]; };
static UiStat g_uiBlink[24], g_uiSwap[24], g_uiChange[64], g_uiTie[24];

// With a box open the menu behind it is drawn into a texture (quad +0x78: 1-3, 5-7) and shown blurred by one quad (4, 8). Everything queued in
// such a frame is listed a few times: the flicker looks as if that quad came between the quads of the menu.
struct UiItem { uint32_t layer, order, thread, slot, type, kind, target, vtbl; float x, y; };
static UiItem g_uiItems[kUiMax];
static int    g_uiItemCount = 0;

static void UiRaceAdd(const uint8_t* quad, uint32_t layer, uint32_t order);
extern "C" void __cdecl UiDiagAdd(const uint8_t* quad, uint32_t layer, uint32_t order)
{
    if (!quad) return;
    const bool isQuad = (*reinterpret_cast<const uintptr_t* const*>(quad))[1] == 0x00CCBA80 + g_delta;   // VA_UI_QUAD_RENDER
    if (layer >= 0x40 && layer < 0x80) {
        AcquireSRWLockExclusive(&g_uiLock);
        if (g_uiItemCount < kUiMax) {
            const uint32_t* u = reinterpret_cast<const uint32_t*>(quad);
            const float* f = reinterpret_cast<const float*>(quad);
            UiItem& t = g_uiItems[g_uiItemCount];
            t = { layer, order, GetCurrentThreadId(), uint32_t(g_uiItemCount), 0, 0, 0, uint32_t(u[0] - g_delta), 0.0f, 0.0f };
            if (isQuad) { t.type = u[0x78 / 4]; t.kind = u[0x0C / 4]; t.target = u[0x11C / 4]; t.x = f[0x50 / 4]; t.y = f[0x54 / 4]; }
            ++g_uiItemCount;
        }
        ReleaseSRWLockExclusive(&g_uiLock);
    }
    UiRaceAdd(quad, layer, order);
    if (layer != 0x67 || !isQuad) return;
    AcquireSRWLockExclusive(&g_uiLock);
    if (g_uiNow->n < kUiMax) {
        UiQ& q = g_uiNow->q[g_uiNow->n++];
        q.order = order; q.slot = uint32_t(g_uiNow->n); q.thread = GetCurrentThreadId();
        q.vtbl = uint32_t(*reinterpret_cast<const uintptr_t*>(quad) - g_delta);
        q.tex = *reinterpret_cast<const uint32_t*>(quad + 0x124);
        memcpy(q.c, quad + 0x7C, sizeof q.c);
        const float* f = reinterpret_cast<const float*>(quad);   // place = texture, position and size
        q.place = 2166136261u;
        const uint32_t part[] = { q.tex, uint32_t(int(f[0x50 / 4] * 4.0f)), uint32_t(int(f[0x54 / 4] * 4.0f)), uint32_t(int(f[0x20 / 4] * 64.0f)), uint32_t(int(f[0x34 / 4] * 64.0f)) };
        for (uint32_t v : part) q.place = (q.place ^ v) * 16777619u;
    }
    ReleaseSRWLockExclusive(&g_uiLock);
}
static void UiCount(UiStat* t, int size, const UiQ& a, const UiQ& b)
{
    for (int i = 0; i < size; ++i) {
        if (t[i].n && t[i].order != a.order) continue;
        if (!t[i].n) { t[i].order = a.order; t[i].tex = a.tex; t[i].tex2 = b.tex; memcpy(t[i].a, a.c, sizeof a.c); memcpy(t[i].b, b.c, sizeof b.c); }
        ++t[i].n;
        return;
    }
}
static int __cdecl UiCmp(const void* x, const void* y)
{
    const UiQ &a = *static_cast<const UiQ*>(x), &b = *static_cast<const UiQ*>(y);
    return a.order != b.order ? (a.order < b.order ? -1 : 1) : a.slot != b.slot ? (a.slot < b.slot ? -1 : 1) : 0;
}
static const UiQ* UiFind(const UiFrame* f, uint32_t order)
{
    int lo = 0, hi = f->n;
    while (lo < hi) { const int m = (lo + hi) / 2; if (f->q[m].order < order) lo = m + 1; else hi = m; }
    return lo < f->n && f->q[lo].order == order ? &f->q[lo] : nullptr;
}
static bool UiSame(const float* a, const float* b)
{
    for (int i = 0; i < 4; ++i) if (fabsf(a[i] - b[i]) > 0.02f) return false;
    return true;
}
static void UiPrint(const char* what, UiStat* t, int size, int top)
{
    for (int k = 0; k < top; ++k) {
        int best = -1;
        for (int i = 0; i < size; ++i) if (t[i].n && (best < 0 || t[i].n > t[best].n)) best = i;
        if (best < 0) return;
        const UiStat& s = t[best];
        Log("ui %s: %d x order %u tex %08X/%08X rgba %.2f %.2f %.2f %.2f / %.2f %.2f %.2f %.2f", what, s.n, s.order, s.tex, s.tex2,
            s.a[0], s.a[1], s.a[2], s.a[3], s.b[0], s.b[1], s.b[2], s.b[3]);
        t[best].n = 0;
    }
}
// Quads at the same place as in the last frame whose rank among the quads of both frames changed: they were drawn over or under others.
static int UiMoved(const UiFrame& now, const UiFrame& old, uint32_t* place, uint32_t* from, uint32_t* to)
{
    static uint32_t a[kUiMax], b[kUiMax], oa[kUiMax], ob[kUiMax];
    auto once = [](const UiFrame& f, uint32_t p) { int n = 0; for (int i = 0; i < f.n; ++i) n += f.q[i].place == p; return n == 1; };
    int na = 0, nb = 0, moved = 0;
    bool same = now.n == old.n;
    for (int i = 0; same && i < now.n; ++i) same = now.q[i].place == old.q[i].place;
    if (same) return 0;   // the usual case
    for (int i = 0; i < now.n; ++i) if (once(now, now.q[i].place) && once(old, now.q[i].place)) { a[na] = now.q[i].place; oa[na++] = now.q[i].order; }
    for (int i = 0; i < old.n; ++i) if (once(old, old.q[i].place) && once(now, old.q[i].place)) { b[nb] = old.q[i].place; ob[nb++] = old.q[i].order; }
    if (na != nb) return 0;
    for (int i = 0; i < na; ++i) {
        if (a[i] == b[i]) continue;
        if (!moved++) { *place = a[i]; *to = oa[i]; *from = 0; for (int k = 0; k < nb; ++k) if (b[k] == a[i]) *from = ob[k]; }
    }
    return moved;
}
// The queue of a frame is drawn by a worker while the game logic of the next frame already runs (0x00A4F560). So: is an item still the same when
// it is drawn as it was at the end of the frame that queued it? Compared: the item and what its pointers lead to (matrices, colours, vertices).
// [Display] UiDrawDelay=N makes the drawing of the UI start N ms late, which gives the logic time to touch everything.
static const int kRaceMax = 700, kRaceObj = 0x140, kRacePtr = 6, kRaceSub = 0x100;
struct UiSnap { const uint8_t* obj; uint32_t layer, order; int np; uint16_t off[kRacePtr]; const uint8_t* ptr[kRacePtr]; uint8_t raw[kRaceObj]; uint8_t sub[kRacePtr][kRaceSub]; };
static UiSnap* g_uiSnap = nullptr;
static int g_uiSnapNew = 0, g_uiSnapReady = 0, g_uiDrawDelay = 0, g_uiDrawDelayIni = 0;
struct UiDiff { uint32_t vtbl; int ptr; uint32_t off; int n; uint32_t was, is; };
static UiDiff g_uiDiff[64];
static int g_uiDrawn = 0, g_uiChanged = 0, g_uiUnknown = 0, g_uiDelayed = 0;
static LONGLONG g_uiDrawT0 = 0, g_uiDrawT1 = 0;
static bool UiCopy(void* to, const void* from, size_t n)
{
    __try { memcpy(to, from, n); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static void UiRaceAdd(const uint8_t* quad, uint32_t layer, uint32_t order)
{
    if (!g_uiSnap || layer < 0x40 || layer >= 0x80) return;
    const LONG i = InterlockedIncrement(reinterpret_cast<volatile LONG*>(&g_uiSnapNew)) - 1;
    if (i < kRaceMax) { g_uiSnap[i].obj = quad; g_uiSnap[i].layer = layer; g_uiSnap[i].order = order; }
}
// The alpha every item was queued with, against the last frame: an item that turns much fainter or stronger from one frame to the next is the
// flicker itself. Items are matched by layer, order and their number within it (one thread queues one order).
struct UiAlpha { uint32_t layer, order; int index; float a; };
static UiAlpha g_uiA[2][kRaceMax];
static int g_uiAn[2] = {}, g_uiAlphaFrames = 0, g_uiAlphaTold = 0;
static void UiAlphaTick(int n)
{
    static int cur = 0;
    UiAlpha *a = g_uiA[cur], *b = g_uiA[1 - cur];
    int m = 0;
    for (int i = 0; i < n; ++i) {
        const UiSnap& s = g_uiSnap[i];
        if (!s.obj) continue;
        uint32_t draw = 0;
        if (!UiCopy(&draw, *reinterpret_cast<const uint8_t* const*>(s.raw) + 4, 4)) continue;
        draw -= uint32_t(g_delta);
        if (draw != 0x00CCBA80 && draw != 0x00CCCCD0) continue;            // quads, texts and shapes
        int index = 0;
        for (int k = m - 1; k >= 0; --k) if (a[k].layer == s.layer && a[k].order == s.order) { index = a[k].index + 1; break; }
        a[m++] = { s.layer, s.order, index, *reinterpret_cast<const float*>(s.raw + (draw == 0x00CCBA80 ? 0x88 : 0x10C)) };
    }
    g_uiAn[cur] = m;
    if (m == g_uiAn[1 - cur]) {
        int jumps = 0, first = -1, lastJ = -1;
        for (int i = 0; i < m; ++i) {
            const UiAlpha* o = nullptr;
            for (int k = 0; k < m && !o; ++k) { const UiAlpha& c = b[(i + k) % m]; if (c.layer == a[i].layer && c.order == a[i].order && c.index == a[i].index) o = &c; }
            if (!o || (o->a < 0.05f && a[i].a < 0.05f) || (a[i].a > o->a * 0.55f && a[i].a < o->a * 1.8f)) continue;
            if (!jumps++) first = i;
            lastJ = i;
        }
        if (jumps) {
            ++g_uiAlphaFrames;
            if (g_uiAlphaTold++ < 60) Log("ui alpha: %d of %d items jumped, first layer %X order %u nr %d now %.3f, last layer %X order %u nr %d now %.3f", jumps, m,
                a[first].layer, a[first].order, a[first].index, a[first].a, a[lastJ].layer, a[lastJ].order, a[lastJ].index, a[lastJ].a);
        }
    }
    cur = 1 - cur;
}
static void UiRaceTick()   // the frame is queued completely, nothing else runs
{
    if (!g_uiSnap) g_uiSnap = static_cast<UiSnap*>(VirtualAlloc(nullptr, kRaceMax * sizeof(UiSnap), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!g_uiSnap) return;
    const int n = g_uiSnapNew < kRaceMax ? g_uiSnapNew : kRaceMax;
    for (int i = 0; i < n; ++i) {
        UiSnap& s = g_uiSnap[i];
        s.np = 0;
        if (!UiCopy(s.raw, s.obj, kRaceObj)) { s.obj = nullptr; continue; }
        for (int o = 4; o < 0x128 && s.np < kRacePtr; o += 4) {
            const uint32_t v = *reinterpret_cast<uint32_t*>(s.raw + o);
            if (v < 0x02800000u || v >= 0xFF000000u || (v & 3) || (v >= 0x3A000000u && v < 0x48000000u) || (v >= 0xB8000000u && v < 0xC8000000u)) continue;   // floats
            if (!UiCopy(s.sub[s.np], reinterpret_cast<const void*>(v), kRaceSub)) continue;
            s.off[s.np] = uint16_t(o); s.ptr[s.np] = reinterpret_cast<const uint8_t*>(v); ++s.np;
        }
    }
    UiAlphaTick(n);
    if (g_uiDrawDelayIni < 0) g_uiDrawDelay = (GetTickCount64() / 4000) % 2 ? -g_uiDrawDelayIni : 0;   // -N: 4 s without, 4 s with N ms
    g_uiSnapReady = n; g_uiSnapNew = 0;
}
static void UiDiffAdd(uint32_t vtbl, int ptr, uint32_t off, uint32_t was, uint32_t is)
{
    for (UiDiff& d : g_uiDiff) {
        if (d.n && (d.vtbl != vtbl || d.ptr != ptr || d.off != off)) continue;
        if (!d.n) { d.vtbl = vtbl; d.ptr = ptr; d.off = off; d.was = was; d.is = is; }
        ++d.n;
        return;
    }
}
// What the graphics card was told: blend states and shader constants after each item was drawn, against the same item of the last frame.
// Read through the device (0x01F206D4). A constant that drops below 55 percent or a changed state is reported.
struct UiGpu { uint32_t vtbl; uint32_t rs[9]; float ps[8][4], vs[16][4]; };
static UiGpu* g_uiGpu[2] = {};
static int g_uiGpuN[2] = {}, g_uiGpuCur = 0, g_uiGpuTold = 0, g_uiGpuFrames = 0, g_uiGpuBad = 0;
static void*** g_uiDevice = nullptr;   // IDirect3DDevice9**
static const uint32_t kUiStates[9] = { 19, 20, 27, 15, 162, 168, 171, 193, 206 };   // SRCBLEND, DESTBLEND, ALPHABLENDENABLE, ALPHATESTENABLE, MULTISAMPLEMASK, COLORWRITEENABLE, BLENDOP, BLENDFACTOR, SEPARATEALPHABLENDENABLE
static void UiGpuItem(uint32_t vtbl)   // called before the next item: the state left by this one
{
    void** dev = g_uiDevice ? *g_uiDevice : nullptr;
    if (!dev) return;
    for (UiGpu*& g : g_uiGpu) if (!g) { g = static_cast<UiGpu*>(VirtualAlloc(nullptr, kRaceMax * sizeof(UiGpu), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)); if (!g) return; }
    int& n = g_uiGpuN[g_uiGpuCur];
    if (n >= kRaceMax) return;
    UiGpu& u = g_uiGpu[g_uiGpuCur][n++];
    void** vt = *reinterpret_cast<void***>(dev);
    u.vtbl = vtbl;
    for (int i = 0; i < 9; ++i) reinterpret_cast<long(__stdcall*)(void*, uint32_t, uint32_t*)>(vt[58])(dev, kUiStates[i], &u.rs[i]);
    reinterpret_cast<long(__stdcall*)(void*, uint32_t, float*, uint32_t)>(vt[110])(dev, 0, u.ps[0], 8);
    reinterpret_cast<long(__stdcall*)(void*, uint32_t, float*, uint32_t)>(vt[95])(dev, 0, u.vs[0], 16);
}
static void UiGpuFrame()   // all items of a frame are drawn
{
    const int c = g_uiGpuCur, n = g_uiGpuN[c];
    bool same = n > 0 && n == g_uiGpuN[1 - c];
    for (int i = 0; same && i < n; ++i) same = g_uiGpu[0][i].vtbl == g_uiGpu[1][i].vtbl;
    if (same) {
        ++g_uiGpuFrames;
        int items = 0, first = -1, last = -1, where = 0;
        float was = 0, is = 0;
        for (int i = 0; i < n; ++i) {
            const UiGpu &a = g_uiGpu[c][i], &b = g_uiGpu[1 - c][i];
            int hit = 0; float w = 0, v = 0;
            for (int k = 0; k < 9 && !hit; ++k) if (a.rs[k] != b.rs[k]) { hit = 1000 + int(kUiStates[k]); w = float(b.rs[k]); v = float(a.rs[k]); }
            for (int k = 0; k < 24 && !hit; ++k) {
                const float x = k < 8 ? a.ps[k][3] : a.vs[k - 8][3], y = k < 8 ? b.ps[k][3] : b.vs[k - 8][3];
                if (x >= 0.0f && y >= 0.0f && x <= 1.0f && y <= 1.0f && (x > 0.05f || y > 0.05f) && (x < y * 0.55f || y < x * 0.55f)) { hit = k < 8 ? 100 + k : 200 + k - 8; w = y; v = x; }
            }
            if (!hit) continue;
            if (!items++) { first = i; where = hit; was = w; is = v; }
            last = i;
        }
        if (items) {
            ++g_uiGpuBad;
            if (g_uiGpuTold++ < 80) Log("ui gpu: %d of %d items differ from the last frame, nr %d to %d, first at %d (1000+n state, 100+n pixel, 200+n vertex constant): %.4g -> %.4g", items, n, first, last, where, was, is);
        }
    }
    g_uiGpuCur = 1 - c; g_uiGpuN[g_uiGpuCur] = 0;
}
extern "C" void __cdecl UiRaceDraw(const uint8_t* obj)   // the drawing worker, right before it draws the item
{
    LARGE_INTEGER t; QueryPerformanceCounter(&t);
    if (!g_uiSnap || !g_uiSnapReady) return;
    static int hint = 0;
    int i = -1;
    for (int k = 0; k < g_uiSnapReady; ++k) { const int j = (hint + k) % g_uiSnapReady; if (g_uiSnap[j].obj == obj) { i = j; break; } }
    if (i < 0) return;
    hint = i + 1;
    static uint32_t before = 0;   // the item drawn before this one
    if (g_uiDrawT0 && before) UiGpuItem(before);
    before = uint32_t(*reinterpret_cast<uint32_t*>(g_uiSnap[i].raw) - g_delta);
    if (!g_uiDrawT0) {
        if (g_uiDrawDelay > 0) { Sleep(DWORD(g_uiDrawDelay)); ++g_uiDelayed; }
        QueryPerformanceCounter(&t); g_uiDrawT0 = t.QuadPart;
    }
    g_uiDrawT1 = t.QuadPart;
    UiSnap& s = g_uiSnap[i];
    static uint8_t now[kRaceObj];
    if (!UiCopy(now, obj, kRaceObj)) return;
    ++g_uiDrawn;
    const uint32_t vtbl = uint32_t(*reinterpret_cast<uint32_t*>(s.raw) - g_delta);
    bool diff = false;
    for (int o = 0; o < 0x128; o += 4) if (memcmp(now + o, s.raw + o, 4)) { diff = true; UiDiffAdd(vtbl, -1, uint32_t(o), *reinterpret_cast<uint32_t*>(s.raw + o), *reinterpret_cast<uint32_t*>(now + o)); }
    for (int p = 0; p < s.np; ++p) {
        if (!UiCopy(now, s.ptr[p], kRaceSub)) { diff = true; UiDiffAdd(vtbl, s.off[p], 0xFFFF, 0, 0); continue; }
        for (int o = 0; o < kRaceSub; o += 4) if (o != 8 && o != 0xD4 && o != 0xF8 && memcmp(now + o, s.sub[p] + o, 4)) { diff = true; UiDiffAdd(vtbl, s.off[p], uint32_t(o), *reinterpret_cast<uint32_t*>(s.sub[p] + o), *reinterpret_cast<uint32_t*>(now + o)); }
    }
    g_uiChanged += diff;
}
static void UiRaceLog()   // every 2 s
{
    LARGE_INTEGER f; QueryPerformanceFrequency(&f);
    Log("ui race: %d items drawn, %d no longer as queued, delay %d ms (%d frames), alpha jumped in %d frames, card values in %d of %d", g_uiDrawn, g_uiChanged, g_uiDrawDelay, g_uiDelayed, g_uiAlphaFrames, g_uiGpuBad, g_uiGpuFrames);
    g_uiGpuBad = g_uiGpuFrames = 0;
    g_uiAlphaFrames = 0;
    for (int k = 0; k < 14; ++k) {
        int best = -1;
        for (int i = 0; i < 64; ++i) if (g_uiDiff[i].n && (best < 0 || g_uiDiff[i].n > g_uiDiff[best].n)) best = i;
        if (best < 0) break;
        const UiDiff& d = g_uiDiff[best];
        float a, b; memcpy(&a, &d.was, 4); memcpy(&b, &d.is, 4);
        Log("ui race: class %08X %s%X field %X: %d times, first %08X -> %08X (%.4g -> %.4g)", d.vtbl, d.ptr < 0 ? "itself " : "pointer +", d.ptr < 0 ? 0 : d.ptr, d.off, d.n, d.was, d.is, a, b);
        g_uiDiff[best].n = 0;
    }
    memset(g_uiDiff, 0, sizeof g_uiDiff);
    g_uiDrawn = g_uiChanged = g_uiDelayed = 0;
}
static int __cdecl UiItemCmp(const void* x, const void* y)
{
    const UiItem &a = *static_cast<const UiItem*>(x), &b = *static_cast<const UiItem*>(y);
    return a.layer != b.layer ? (a.layer < b.layer ? -1 : 1) : a.order != b.order ? (a.order < b.order ? -1 : 1) : a.slot < b.slot ? -1 : 1;
}
static void UiListItems()   // under g_uiLock
{
    static int lists = 0;
    static ULONGLONG next = 0;
    int offscreen = 0, shown = 0;
    for (int i = 0; i < g_uiItemCount; ++i) { const uint32_t t = g_uiItems[i].type; shown += t == 4 || t == 8; offscreen += t != 0 && t < 9 && t != 4 && t != 8; }
    // a list whenever the number of items changed clearly (a box opened) and then stayed for a while
    static int listed = 0, last = 0;
    static ULONGLONG steady = 0;
    const ULONGLONG now = GetTickCount64();
    if (abs(g_uiItemCount - last) > 2) { last = g_uiItemCount; steady = now; }
    if (g_uiItemCount > 10 && lists < 16 && now >= next && now - steady > 400 && abs(g_uiItemCount - listed) > 5) {
        next = now + 800;
        listed = g_uiItemCount;
        ++lists;
        qsort(g_uiItems, g_uiItemCount, sizeof(UiItem), UiItemCmp);
        Log("ui list %d: %d items, %d into the texture, %d showing it (layer order slot thread type kind target class x y)", lists, g_uiItemCount, offscreen, shown);
        for (int i = 0; i < g_uiItemCount; ++i) {
            const UiItem& t = g_uiItems[i];
            Log("ui item %02X %u %u %lu t%u k%u m%u %08X %.0f %.0f", t.layer, t.order, t.slot, t.thread, t.type, t.kind, t.target, t.vtbl, t.x, t.y);
        }
    }
    g_uiItemCount = 0;
}
static void UiDiagTick()   // once per frame after Present; the workers of this frame are done
{
    if (!g_logUiOrder) return;
    static int frames = 0, least = 1 << 30, most = 0, ties = 0, blinks = 0, swaps = 0, gone = 0, jumps = 0, told = 0;
    static ULONGLONG since = GetTickCount64();
    AcquireSRWLockExclusive(&g_uiLock);
    UiListItems();
    UiGpuFrame();
    UiRaceTick();
    g_uiDrawT0 = 0;
    UiFrame& f = *g_uiNow;
    qsort(f.q, f.n, sizeof(UiQ), UiCmp);
    for (int i = 0; i < f.n; ++i) {
        const UiQ& q = f.q[i];
        if (i && f.q[i - 1].order == q.order) { if (f.q[i - 1].thread != q.thread) { ++ties; UiCount(g_uiTie, 24, q, f.q[i - 1]); } continue; }
        const UiQ *a = UiFind(g_uiP1, q.order), *b = UiFind(g_uiP2, q.order);
        if (!a) { if (b) ++gone; continue; }
        if (a->tex != q.tex || !UiSame(a->c, q.c)) UiCount(g_uiChange, 64, q, *a);
        if (!b || b->tex != q.tex || !UiSame(b->c, q.c)) continue;   // back to what it was two frames ago?
        if (a->tex != q.tex) { ++swaps; UiCount(g_uiSwap, 24, q, *a); }
        else if (!UiSame(a->c, q.c)) { ++blinks; UiCount(g_uiBlink, 24, q, *a); }
    }
    uint32_t place = 0, from = 0, to = 0;
    if (const int moved = UiMoved(f, *g_uiP1, &place, &from, &to)) {
        ++jumps;
        if (told++ < 40) Log("ui moved: %d of %d quads changed their place in the order, first %08X from %u to %u", moved, f.n, place, from, to);
    }
    least = f.n < least ? f.n : least; most = f.n > most ? f.n : most; ++frames;
    UiFrame* old = g_uiP2; g_uiP2 = g_uiP1; g_uiP1 = g_uiNow; g_uiNow = old; g_uiNow->n = 0;
    ReleaseSRWLockExclusive(&g_uiLock);
    const ULONGLONG now = GetTickCount64();
    if (now - since < 2000) return;
    Log("ui order: %d frames in %d ms, quads %d..%d, ties between threads %d, one-frame colour %d, one-frame texture %d, one-frame gone %d, frames with a new order %d",
        frames, int(now - since), least, most, ties, blinks, swaps, gone, jumps);
    UiPrint("tie", g_uiTie, 24, 4); UiPrint("blink", g_uiBlink, 24, 6); UiPrint("swap", g_uiSwap, 24, 4); UiPrint("change", g_uiChange, 64, 8);
    UiRaceLog();
    memset(g_uiTie, 0, sizeof g_uiTie); memset(g_uiBlink, 0, sizeof g_uiBlink); memset(g_uiSwap, 0, sizeof g_uiSwap); memset(g_uiChange, 0, sizeof g_uiChange);
    frames = most = ties = blinks = swaps = gone = jumps = 0; least = 1 << 30; since = now;
}
