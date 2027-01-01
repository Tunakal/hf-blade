// Turning towards a target, above 60 fps. RESEARCH section 54.
// The game's turn helpers take a share of the angle that is left and a largest angle, both per call. Characters pass constants, so they
// turned too fast at a high frame rate. Homing bullets and missiles pass a largest angle that contains the time step, and the helper
// scales it by time again: they turned too slowly. 60 fps, F9 and the game's own 30 fps mode keep the game's values.
enum TurnKind : uint8_t { kTurnShare, kTurnLimit };
static struct TurnConst { uintptr_t constVa; float value; TurnKind kind; float now; } g_turnConst[] = {
    { 0x0163B728, 0.100000001f, kTurnShare, 0.100000001f },   // 0
    { 0x0163B7D4, 0.200000003f, kTurnShare, 0.200000003f },   // 1
    { 0x0163BAF8, 0.300000012f, kTurnShare, 0.300000012f },   // 2
    { 0x0163CF84, 0.0799999982f, kTurnShare, 0.0799999982f },   // 3
    { 0x0163D194, 0.0500000007f, kTurnShare, 0.0500000007f },   // 4
    { 0x0163D2D0, 0.0599999987f, kTurnShare, 0.0599999987f },   // 5
    { 0x0163DEC0, 0.349999994f, kTurnShare, 0.349999994f },   // 6
    { 0x0163CF60, 0.0872664601f, kTurnLimit, 0.0872664601f },   // 7
    { 0x0163D0EC, 0.17453292f, kTurnLimit, 0.17453292f },   // 8
    { 0x0163D308, 0.0698131695f, kTurnLimit, 0.0698131695f },   // 9
    { 0x0163D8C4, 0.139626339f, kTurnLimit, 0.139626339f },   // 10
    { 0x0163D8FC, 0.052359879f, kTurnLimit, 0.052359879f },   // 11
    { 0x0163DABC, 0.279252678f, kTurnLimit, 0.279252678f },   // 12
};
// FLD dword [constant] in front of a call of 0x00A8DB10, 0x00755760, 0x00B069D0, 0x00660780, 0x00848B40 or 0x00DDEFE0
static const struct { uintptr_t va; uint8_t index; } TURN_SITES[] = {
    { 0x00660B1B, 0 }, { 0x00660BEB, 0 }, { 0x00670129, 0 }, { 0x0067054E, 0 }, { 0x00755AFB, 0 },
    { 0x00755BCB, 0 }, { 0x00762F1C, 0 }, { 0x007681E9, 0 }, { 0x0076860E, 0 }, { 0x0081D5B1, 0 }, { 0x0081DC41, 0 },
    { 0x0084F378, 0 }, { 0x00857541, 0 }, { 0x008593B2, 0 }, { 0x008617D8, 0 }, { 0x0086181A, 0 }, { 0x0087F893, 0 },
    { 0x0087F8D1, 0 }, { 0x0087FBDA, 0 }, { 0x0087FC18, 0 }, { 0x0087FF1A, 0 }, { 0x0087FF58, 0 }, { 0x008ADA95, 0 },
    { 0x008ADAD3, 0 }, { 0x00AFE3BE, 0 }, { 0x00AFEACE, 0 }, { 0x00B06D6B, 0 }, { 0x00B06E3B, 0 },
    { 0x00B143AC, 0 }, { 0x00B198B9, 0 }, { 0x00B19CDE, 0 }, { 0x00B9A1C2, 0 }, { 0x00B9A200, 0 }, { 0x00BA22BE, 0 },
    { 0x00BA22F6, 0 }, { 0x00BA8192, 0 }, { 0x00BA81D0, 0 }, { 0x00BC6C42, 0 },
    { 0x0043D542, 1 }, { 0x0076F3F2, 1 }, { 0x00859373, 1 }, { 0x008599E4, 1 },
    { 0x0087F09C, 1 }, { 0x0087F0DA, 1 }, { 0x00B20A92, 1 },
    { 0x00481BC7, 2 }, { 0x00481F6F, 2 }, { 0x004821EC, 2 }, { 0x004824BA, 2 }, { 0x0048A0F3, 2 }, { 0x00491EE6, 2 },
    { 0x006A5166, 2 }, { 0x006BE017, 2 }, { 0x006BE3BF, 2 }, { 0x006BE63C, 2 }, { 0x006BE90A, 2 }, { 0x006C86E3, 2 },
    { 0x006D00B6, 2 }, { 0x007B3E57, 2 }, { 0x007B41FF, 2 }, { 0x007B447C, 2 }, { 0x007B474A, 2 }, { 0x007BC823, 2 },
    { 0x007C3FA6, 2 }, { 0x0087DAE5, 2 }, { 0x0087F166, 2 }, { 0x0087FDA0, 2 }, { 0x008B1BCE, 2 }, { 0x00BDAF5D, 2 },
    { 0x00DAA802, 2 },
    { 0x00660942, 3 }, { 0x00660A42, 3 }, { 0x00660CE2, 3 }, { 0x00667C7B, 3 }, { 0x00755922, 3 }, { 0x00755A22, 3 },
    { 0x00755CC2, 3 }, { 0x0075A9F5, 3 }, { 0x0075AF8F, 3 }, { 0x0075F09B, 3 }, { 0x00762E3F, 3 }, { 0x00B06B92, 3 },
    { 0x00B06C92, 3 }, { 0x00B06F32, 3 }, { 0x00B0BC25, 3 }, { 0x00B0C1BF, 3 }, { 0x00B1052B, 3 }, { 0x00B142CF, 3 },
    { 0x004EFC6C, 4 },
    { 0x00660F7E, 5 }, { 0x0066104E, 5 }, { 0x0066111E, 5 }, { 0x00755F5E, 5 }, { 0x0075602E, 5 }, { 0x007560FE, 5 },
    { 0x00B071CE, 5 }, { 0x00B0729E, 5 }, { 0x00B0736E, 5 },
    { 0x0075A6D6, 6 }, { 0x00B0B906, 6 },
    { 0x0087F082, 7 }, { 0x0087F0BB, 7 },
    { 0x00DAA7EE, 8 },
    { 0x0087F879, 9 }, { 0x0087F8B2, 9 }, { 0x0087FBC0, 9 }, { 0x0087FBF9, 9 }, { 0x0087FF00, 9 }, { 0x0087FF39, 9 },
    { 0x0084F365, 10 },
    { 0x0081D592, 11 }, { 0x0081DC22, 11 }, { 0x008ADA7B, 11 }, { 0x008ADAB4, 11 }, { 0x00AFE39F, 11 }, { 0x00AFEAAF, 11 },
    { 0x00B9A1A8, 11 }, { 0x00B9A1E1, 11 }, { 0x00BA22A4, 11 }, { 0x00BA22DD, 11 }, { 0x00BA8178, 11 }, { 0x00BA81B1, 11 },
    { 0x00BC6C28, 11 },
    { 0x00481BA8, 12 }, { 0x00481F50, 12 }, { 0x004821CD, 12 }, { 0x0048249B, 12 }, { 0x0048A0D4, 12 }, { 0x00491EC7, 12 },
    { 0x006A5147, 12 }, { 0x006BDFF8, 12 }, { 0x006BE3A0, 12 }, { 0x006BE61D, 12 }, { 0x006BE8EB, 12 }, { 0x006C86C4, 12 },
    { 0x006D0097, 12 }, { 0x007B3E38, 12 }, { 0x007B41E0, 12 }, { 0x007B445D, 12 }, { 0x007B472B, 12 }, { 0x007BC804, 12 },
    { 0x007C3F87, 12 }, { 0x0085752F, 12 },
};

// Bullets: 0x00ACC460, thiscall (direction, target, share, largest angle, times step). The last argument is always 1.
static const uintptr_t VA_BULLET_TURN = 0x00ACC460, VA_ANGLE_TURN = 0x00A8DB10, VA_SLERP = 0x00DDEFE0;
static const uintptr_t VA_BULLET_TURN_CALLS[] = {     // largest angle * step
    0x00600761, 0x0060115A, 0x00601597, 0x00AD1320, 0x00AD14E2, 0x00AD4E04, 0x00AD5019, 0x00AD509E, 0x00AD50C8, 0x00AD6496,
    0x00AD6642, 0x00AD6E4B, 0x00AD6FF7, 0x00AD757F, 0x00AD8985, 0x00AD9211, 0x00AD923D, 0x00AD95B8, 0x00AD9E2F, 0x00ADAEEE,
    0x00ADB12F, 0x00ADC5BB, 0x00ADC7B7, 0x00ADD3AD, 0x00ADD554, 0x00ADD596, 0x00ADF990, 0x00AE5EAA, 0x00AE6038, 0x00AE6DDD,
    0x00AE6E5A, 0x00AE6E8A, 0x00AE87CD, 0x00AE87FD,
};
static const uintptr_t VA_BULLET_POW_CALLS[] = { 0x00AD4694 };          // the same, and share = 0.08 ^ step
static const uintptr_t VA_BULLET_POW_FREE_CALLS[] = { 0x00ADB84C };     // share = 0.11 ^ step, largest angle without it
static const uintptr_t VA_ANGLE_POW_CALLS[] = { 0x00B00A90 };           // share = 0.3 ^ step
static const uintptr_t VA_SLERP_CALLS[] = { 0x0089907B, 0x008D1AD5, 0x00C00481 };     // share grows with the animation

// Enemies and players: 0x00A984B0 (vt+0x308), thiscall (share, smallest angle, largest angle, offset), scales the share and the largest angle by the
// step itself. These 84 callers pass a largest angle * [ESI+0x910]: both Armstrongs (most of their attacks), RAY, some others, one move of Raiden.
static const uintptr_t VA_LIMIT_FLD[] = {      // FLD [ESI+0x910]
    0x005AB4EB, 0x005AB5F9, 0x005AB6FF, 0x005B29D1, 0x005B2AB1, 0x005B2C80, 0x005B2E50, 0x005B2F4C, 0x005B3034,
    0x005B85A9, 0x005B87F0, 0x005B8878, 0x005B89A8, 0x005B8AD8, 0x005B8C08, 0x005B8D38, 0x005B8F5D, 0x005B8FA6,
    0x005B9008, 0x005B9501, 0x005B968F, 0x005B9949, 0x005B9A4C, 0x005B9B3C, 0x005B9BA8, 0x005B9D8F, 0x005BA10D,
    0x005BA152, 0x005BA3DB, 0x005BA7B0, 0x005BA804, 0x005BA992, 0x005BAAC8, 0x005BFD67, 0x005BFDAC, 0x005C0553,
    0x006A4DB6, 0x006A58F0, 0x006BC5C2, 0x006BC906, 0x0080BD6B, 0x008128BC, 0x0084015B, 0x00840269, 0x008452C1,
    0x008453A1, 0x00845570, 0x00845740, 0x0084583C, 0x00845924, 0x008492D3, 0x00849526, 0x00849A10, 0x00849B34,
    0x00849C60, 0x00849D90, 0x00849EC0, 0x0084A02F, 0x0084A078, 0x0084A1A0, 0x0084A6C6, 0x0084A9B2, 0x0084AAD8,
    0x0084ADE1, 0x0084B27C, 0x0084B3A7, 0x0084B4D0, 0x0084B5EF, 0x0084B96D, 0x0084B9B2, 0x0084BC5B, 0x0084C030,
    0x0084C084, 0x0084C212, 0x0084C348, 0x0085260F, 0x00852654, 0x00852F02, 0x00AEC3A8, 0x00AF4C96, 0x00BA2B71,
};
static const uintptr_t VA_LIMIT_FMUL[] = {     // FMUL [ESI+0x910]
    0x005B957A, 0x0084A751, 0x0084B174,
};

static float TurnShare(float k) { return g_camScale == 1.0f || k <= 0.0f || k >= 1.0f ? k : 1.0f - powf(1.0f - k, g_camScale); }
static float WithoutStep(float p) { return g_camScale == 1.0f || p <= 0.0f ? p : powf(p, 1.0f / g_camScale); }     // k ^ step -> k at 60 fps

typedef void(__thiscall* BulletTurnFn)(void*, const float*, const float*, float, float, int);
static void __fastcall BulletTurn(void* self, void*, const float* dir, const float* to, float share, float limit, int step)
{
    reinterpret_cast<BulletTurnFn>(VA_BULLET_TURN + g_delta)(self, dir, to, share, limit / g_camScale, step);
}
static void __fastcall BulletTurnPow(void* self, void*, const float* dir, const float* to, float share, float limit, int step)
{
    reinterpret_cast<BulletTurnFn>(VA_BULLET_TURN + g_delta)(self, dir, to, WithoutStep(share), limit / g_camScale, step);
}
static void __fastcall BulletTurnPowFree(void* self, void*, const float* dir, const float* to, float share, float limit, int step)
{
    reinterpret_cast<BulletTurnFn>(VA_BULLET_TURN + g_delta)(self, dir, to, WithoutStep(share), limit, step);
}
static int __fastcall AngleTurnPow(void* self, void*, float* out, float from, float to, float share, float snap, float limit)
{
    typedef int(__thiscall* Fn)(void*, float*, float, float, float, float, float);
    return reinterpret_cast<Fn>(VA_ANGLE_TURN + g_delta)(self, out, from, to, TurnShare(WithoutStep(share)), snap, limit * g_camScale);
}
static void __cdecl SlerpShare(float* out, const float* from, const float* to, float share, int order)
{
    typedef void(__cdecl* Fn)(float*, const float*, const float*, float, int);
    reinterpret_cast<Fn>(VA_SLERP + g_delta)(out, from, to, TurnShare(share), order);
}

static void UpdateTurnSpeed()   // once per frame, after g_camScale
{
    for (TurnConst& c : g_turnConst) c.now = c.kind == kTurnShare ? TurnShare(c.value) : c.value * g_camScale;
}

template <size_t N> static unsigned TurnCalls(const uintptr_t (&sites)[N], uintptr_t target, const void* hook)
{
    unsigned n = 0;
    for (uintptr_t va : sites) {
        uint8_t call[5] = { 0xE8 };
        const int32_t rel = int32_t(target - (va + 5));
        memcpy(call + 1, &rel, sizeof rel);
        if (Matches("TurnCall", va, call, sizeof call)) { WriteCall(va, hook, sizeof call); ++n; }
    }
    return n;
}

template <size_t N> static unsigned TurnLimits(const uintptr_t (&sites)[N], uint8_t op, uint8_t modrm, void (*stub)())
{
    unsigned n = 0;
    const uint8_t code[6] = { op, modrm, 0x10, 0x09, 0x00, 0x00 };
    for (uintptr_t va : sites)
        if (Matches("TurnLimit", va, code, sizeof code)) { WriteCall(va, reinterpret_cast<const void*>(stub), sizeof code); ++n; }
    return n;
}

static void InstallTurnSpeed(const char* ini)
{
    if (!GetPrivateProfileIntA("Fixes", "EnemyTimingFix", 1, ini) || !GetPrivateProfileIntA("Fixes", "TurnSpeedFix", 1, ini)) return;
    unsigned n = 0;
    for (const auto& s : TURN_SITES) {
        uint8_t bytes[6] = { 0xD9, 0x05 };
        uint32_t a = uint32_t(g_turnConst[s.index].constVa + g_delta);
        memcpy(bytes + 2, &a, 4);
        if (!Matches("TurnConst", s.va, bytes, sizeof bytes)) continue;
        a = uint32_t(reinterpret_cast<uintptr_t>(&g_turnConst[s.index].now));
        memcpy(bytes + 2, &a, 4);
        WriteBytes(s.va, bytes, sizeof bytes);
        ++n;
    }
    n += TurnCalls(VA_BULLET_TURN_CALLS, VA_BULLET_TURN, reinterpret_cast<const void*>(&BulletTurn));
    n += TurnCalls(VA_BULLET_POW_CALLS, VA_BULLET_TURN, reinterpret_cast<const void*>(&BulletTurnPow));
    n += TurnCalls(VA_BULLET_POW_FREE_CALLS, VA_BULLET_TURN, reinterpret_cast<const void*>(&BulletTurnPowFree));
    n += TurnCalls(VA_ANGLE_POW_CALLS, VA_ANGLE_TURN, reinterpret_cast<const void*>(&AngleTurnPow));
    n += TurnCalls(VA_SLERP_CALLS, VA_SLERP, reinterpret_cast<const void*>(&SlerpShare));
    n += TurnLimits(VA_LIMIT_FLD, 0xD9, 0x86, &FldStepNoMult);        // stepspeed.inl
    n += TurnLimits(VA_LIMIT_FMUL, 0xD8, 0x8E, &FmulStepNoMult);
    Log("Turning towards a target in real time: %u of %u corrected.", n,
        unsigned(_countof(TURN_SITES) + _countof(VA_BULLET_TURN_CALLS) + 6 + _countof(VA_LIMIT_FLD) + _countof(VA_LIMIT_FMUL)));
}
