// The main-menu logo with its lightning is a movie (movie_ui/Title_Alpha.usm, 136 pictures at 30 per second). See docs/RESEARCH.md section 49.
// Before each drawn frame the game asks the movie library whether the next picture is due. When the library's clock is ahead of the
// movie, the answer is always yes and the logo moves one picture per drawn frame. In the original menu, 30 fps, that is the right
// speed; at 240 fps it is eight times too fast. Here such a movie never runs faster than its own rate.

static const uintptr_t VA_MOVIE_DUE_CALL = 0x00DFAB86, VA_MOVIE_DUE = 0x012E2580;   // cdecl (player, picture), 1 = due
static uintptr_t g_movieDue = 0;

struct MoviePace {
    double next = 0.0;              // when the next picture may be shown, seconds
    const void* movie = nullptr;
    int    held = 0;                // pictures the library wanted early, since the last log line
    double since = 0.0;
};
static MoviePace g_logoPace;

static bool MovieMayStep(MoviePace& p, const void* movie, double now, double rate)
{
    const double step = 1.0 / rate;
    if (movie != p.movie || now > p.next + 0.25 || now < p.next - 1.0) { p.movie = movie; p.next = now; }   // new, or a pause
    if (now < p.next - 0.0005) return false;
    p.next += step;
    if (p.next < now - step) p.next = now - step;   // after a hitch at most one picture is caught up
    return true;
}
extern "C" int __cdecl MovieDueImpl(void* player, void* picture, const uint8_t* movie)
{
    const int due = reinterpret_cast<int(__cdecl*)(void*, void*)>(g_movieDue)(player, picture);
    const int rate1000 = *reinterpret_cast<const int*>(movie + 0x44);           // pictures per 1000 s
    if (!due || rate1000 < 1000 || rate1000 > 240000 || strncmp(reinterpret_cast<const char*>(movie + 0x184), "movie_ui/", 9) != 0) return due;
    static LARGE_INTEGER freq = {};
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    const double now = double(t.QuadPart) / double(freq.QuadPart);
    if (MovieMayStep(g_logoPace, movie, now, rate1000 / 1000.0)) return 1;
    if (g_logoPace.held++ == 0) g_logoPace.since = now;
    else if (g_logoPace.held == 200 && now - g_logoPace.since < 5.0) Log("Logo movie: its clock ran ahead, held at %.0f pictures per second.", rate1000 / 1000.0);
    return 0;
}
extern "C" __declspec(naked) void MovieDueHook()   // ESI = the movie
{
    __asm {
        push  esi
        push  dword ptr [esp + 0x0C]
        push  dword ptr [esp + 0x0C]
        call  MovieDueImpl
        add   esp, 12
        ret
    }
}

static void InstallTitleMovie(const char* ini)
{
    if (!GetPrivateProfileIntA("Fixes", "LogoMovieFix", 1, ini)) { Log("Logo movie: off (LogoMovieFix=0)."); return; }
    static const uint8_t before[] = { 0x8B, 0x46, 0x20, 0x8D, 0x54, 0x24, 0x54, 0x52, 0x50 };   // MOV EAX,[ESI+0x20]; LEA EDX,[ESP+0x54]; PUSH EDX; PUSH EAX
    const uint8_t* p = At<uint8_t>(VA_MOVIE_DUE_CALL);
    if (!Matches("MovieDue", VA_MOVIE_DUE_CALL - sizeof before, before, sizeof before) || p[0] != 0xE8 ||
        VA_MOVIE_DUE_CALL + 5 + *reinterpret_cast<const int32_t*>(p + 1) != VA_MOVIE_DUE) { Log("Logo movie: not matched, not applied."); return; }
    g_movieDue = VA_MOVIE_DUE + g_delta;
    WriteCall(VA_MOVIE_DUE_CALL, &MovieDueHook, 5);
    Log("Logo movie: never faster than its own rate.");
}
