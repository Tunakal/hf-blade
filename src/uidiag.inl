// [Display] LogUiOrder=1 (diagnostic, menu flicker of GitHub issue 4): what the UI queues, frame by frame. Read only.
// Every 2 s: quads per frame, equal order numbers from different threads, quads whose colour or texture changes for one frame and back,
// and the quads that change most often (the lightning on the menu logo).
extern "C" { int32_t g_logUiOrder = 0; }
struct UiQ { uint32_t order, thread, vtbl, tex; float c[4]; };
static const int kUiMax = 1500;
static struct UiFrame { UiQ q[kUiMax]; int n; } g_uiF[3];
static UiFrame *g_uiNow = &g_uiF[0], *g_uiP1 = &g_uiF[1], *g_uiP2 = &g_uiF[2];
static SRWLOCK g_uiLock = SRWLOCK_INIT;
struct UiStat { uint32_t order, tex, tex2; int n; float a[4], b[4]; };
static UiStat g_uiBlink[24], g_uiSwap[24], g_uiChange[64], g_uiTie[24];

extern "C" void __cdecl UiDiagAdd(const uint8_t* quad, uint32_t layer, uint32_t order)
{
    if (!quad || layer != 0x67) return;
    if ((*reinterpret_cast<const uintptr_t* const*>(quad))[1] != 0x00CCBA80 + g_delta) return;   // quads only (VA_UI_QUAD_RENDER)
    AcquireSRWLockExclusive(&g_uiLock);
    if (g_uiNow->n < kUiMax) {
        UiQ& q = g_uiNow->q[g_uiNow->n++];
        q.order = order; q.thread = GetCurrentThreadId();
        q.vtbl = uint32_t(*reinterpret_cast<const uintptr_t*>(quad) - g_delta);
        q.tex = *reinterpret_cast<const uint32_t*>(quad + 0x124);
        memcpy(q.c, quad + 0x7C, sizeof q.c);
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
    return a.order != b.order ? (a.order < b.order ? -1 : 1) : a.tex != b.tex ? (a.tex < b.tex ? -1 : 1) : 0;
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
static void UiDiagTick()   // once per frame after Present; the workers of this frame are done
{
    if (!g_logUiOrder) return;
    static int frames = 0, least = 1 << 30, most = 0, ties = 0, blinks = 0, swaps = 0, gone = 0;
    static ULONGLONG since = GetTickCount64();
    AcquireSRWLockExclusive(&g_uiLock);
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
    least = f.n < least ? f.n : least; most = f.n > most ? f.n : most; ++frames;
    UiFrame* old = g_uiP2; g_uiP2 = g_uiP1; g_uiP1 = g_uiNow; g_uiNow = old; g_uiNow->n = 0;
    ReleaseSRWLockExclusive(&g_uiLock);
    const ULONGLONG now = GetTickCount64();
    if (now - since < 2000) return;
    Log("ui order: %d frames in %d ms, quads %d..%d, ties between threads %d, one-frame colour %d, one-frame texture %d, one-frame gone %d",
        frames, int(now - since), least, most, ties, blinks, swaps, gone);
    UiPrint("tie", g_uiTie, 24, 4); UiPrint("blink", g_uiBlink, 24, 6); UiPrint("swap", g_uiSwap, 24, 4); UiPrint("change", g_uiChange, 64, 8);
    memset(g_uiTie, 0, sizeof g_uiTie); memset(g_uiBlink, 0, sizeof g_uiBlink); memset(g_uiSwap, 0, sizeof g_uiSwap); memset(g_uiChange, 0, sizeof g_uiChange);
    frames = most = ties = blinks = swaps = gone = 0; least = 1 << 30; since = now;
}
