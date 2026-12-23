// Moves that were too slow or too fast above 60 fps. RESEARCH section 52.
// Too slow: a way that already belongs to one frame (root motion, new place - old place) is kept as a speed and scaled by time again.
// Too fast: a speed that is added once per rendered frame. 60 fps, F9 and the game's own 30 fps mode keep the game's values.
enum MoveFactor : uint8_t { kInv, kInv2, kMult, kKeep70, kKeep88, kKeep92, kKeep96, kMoveFactors };
static float g_moveFactor[kMoveFactors] = { 1, 1, 1, 1, 1, 1, 1 };

// Every site is one x87 instruction of 6 bytes: op, modrm, 32-bit offset. It becomes a CALL to a stub of its own.
// kMoveBefore: ST0 *= factor, then the instruction. kMoveAfter: the other way round. kMoveKeep: FST with the factor, ST0 stays as it was.
// kMoveAdd: ST0 += field * factor.
enum MoveHow : uint8_t { kMoveBefore, kMoveAfter, kMoveKeep, kMoveAdd };
struct MoveSite { uintptr_t va; uint8_t op, modrm; uint16_t offset; MoveHow how; MoveFactor factor; };
static const MoveSite MOVE_SITES[] = {
    // Blade Wolf's running jump: length of this frame's root motion, kept as a speed
    { 0x008AC6D3, 0xD9, 0x9E, 0x5454, kMoveBefore, kInv }, { 0x008AC76E, 0xD9, 0x9E, 0x5454, kMoveBefore, kInv },
    // em0220 and its copies following a path: root motion * step
    { 0x00572551, 0xD8, 0x8E, 0x0910, kMoveAfter, kInv }, { 0x00572601, 0xD8, 0x8E, 0x0910, kMoveAfter, kInv },
    { 0x00572739, 0xD8, 0x8E, 0x0910, kMoveAfter, kInv }, { 0x00572921, 0xD8, 0x8E, 0x0910, kMoveAfter, kInv },
    { 0x005729CB, 0xD8, 0x8E, 0x0910, kMoveAfter, kInv }, { 0x00574C27, 0xD8, 0x8E, 0x0910, kMoveAfter, kInv },
    { 0x00702587, 0xD8, 0x8E, 0x0910, kMoveAfter, kInv }, { 0x00839587, 0xD8, 0x8E, 0x0910, kMoveAfter, kInv },
    // em0040 and copies released in the air: root motion as a velocity (x and z)
    { 0x00B13580, 0xD9, 0x9E, 0x0890, kMoveBefore, kInv }, { 0x00B13595, 0xD9, 0x9E, 0x0898, kMoveBefore, kInv },
    { 0x00B26127, 0xD9, 0x9E, 0x0890, kMoveBefore, kInv }, { 0x00B2613C, 0xD9, 0x9E, 0x0898, kMoveBefore, kInv },
    { 0x007620F0, 0xD9, 0x9E, 0x0890, kMoveBefore, kInv }, { 0x00762105, 0xD9, 0x9E, 0x0898, kMoveBefore, kInv },
    { 0x00774497, 0xD9, 0x9E, 0x0890, kMoveBefore, kInv }, { 0x007744AC, 0xD9, 0x9E, 0x0898, kMoveBefore, kInv },
    { 0x0066AE70, 0xD9, 0x9E, 0x0890, kMoveBefore, kInv }, { 0x0066AE85, 0xD9, 0x9E, 0x0898, kMoveBefore, kInv },
    { 0x00679B97, 0xD9, 0x9E, 0x0890, kMoveBefore, kInv }, { 0x00679BAC, 0xD9, 0x9E, 0x0898, kMoveBefore, kInv },
    // GEKKO leaving a jump path: new place - old place as a velocity
    { 0x00B71FD0, 0xD9, 0x9E, 0x0890, kMoveBefore, kInv }, { 0x00B71FD8, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    { 0x00B71FDE, 0xD9, 0x9E, 0x0898, kMoveBefore, kInv }, { 0x00659FA0, 0xD9, 0x9E, 0x0890, kMoveBefore, kInv },
    { 0x00659FA8, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv }, { 0x00659FAE, 0xD9, 0x9E, 0x0898, kMoveBefore, kInv },
    { 0x0074EAE0, 0xD9, 0x9E, 0x0890, kMoveBefore, kInv }, { 0x0074EAE8, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    { 0x0074EAEE, 0xD9, 0x9E, 0x0898, kMoveBefore, kInv },
    // end of a flight path: new height - old height as a velocity
    { 0x0055F859, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv }, { 0x00564B66, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    { 0x00569320, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv }, { 0x0056A109, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    { 0x006EEB3B, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv }, { 0x006F7834, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    { 0x00824E49, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv }, { 0x0082A346, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    { 0x0082EA30, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv }, { 0x0082F819, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    { 0x0065E7AC, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv }, { 0x00668386, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    { 0x00752DEC, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv }, { 0x0075F7A6, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    { 0x00B03E6C, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv }, { 0x00B10C36, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    { 0x00693B7A, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv }, { 0x004CA587, 0xD9, 0x9E, 0x0920, kMoveBefore, kInv },
    { 0x00561642, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv }, { 0x006F11B2, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    { 0x00826D69, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    // the same, but the game goes on with the way of this frame
    { 0x00B24F62, 0xD9, 0x96, 0x0894, kMoveKeep, kInv },
    // aim in front of the player: his way in this frame * step
    { 0x005624E5, 0xD9, 0x87, 0x0910, kMoveAfter, kInv2 }, { 0x006F21D5, 0xD9, 0x87, 0x0910, kMoveAfter, kInv2 },
    { 0x00827CE5, 0xD9, 0x87, 0x0910, kMoveAfter, kInv2 },
    // the same as a time: way * ticks / (multiplier / step)
    { 0x00B24B41, 0xD8, 0xB0, 0x0910, kMoveAfter, kMult },
    // Raiden thrown: velocity added once per frame
    { 0x00BC6387, 0xD9, 0x86, 0x0890, kMoveAfter, kMult }, { 0x00BC6393, 0xD9, 0x86, 0x0894, kMoveAfter, kMult },
    { 0x00BC639F, 0xD9, 0x86, 0x0898, kMoveAfter, kMult }, { 0x00BC6627, 0xD9, 0x86, 0x0890, kMoveAfter, kMult },
    { 0x00BC6633, 0xD9, 0x86, 0x0894, kMoveAfter, kMult }, { 0x00BC663F, 0xD9, 0x86, 0x0898, kMoveAfter, kMult },
    // DLC character: slide that keeps 0.96 per frame
    { 0x0087FDD9, 0xD9, 0x86, 0x0920, kMoveAfter, kKeep96 },
    // Raiden steering the slider: its turn
    { 0x005919BF, 0xD8, 0x8E, 0x092C, kMoveAfter, kMult },
    // Monsoon: up and down, 0.92 kept per frame
    { 0x0054038D, 0xD9, 0x86, 0x0928, kMoveAfter, kKeep92 },
    // Monsoon: end of a dash, 0.88 kept per frame
    { 0x00540907, 0xD8, 0x86, 0x15B0, kMoveAdd, kKeep88 }, { 0x00540913, 0xD8, 0x86, 0x15B4, kMoveAdd, kKeep88 },
    // ... z
    { 0x0054091C, 0xD9, 0x86, 0x15B8, kMoveAfter, kKeep88 },
    // em0220 and copies flying back
    { 0x0056651F, 0xD9, 0x86, 0x0960, kMoveAfter, kMult }, { 0x0056652B, 0xD9, 0x86, 0x0964, kMoveAfter, kMult },
    { 0x00566537, 0xD9, 0x86, 0x0968, kMoveAfter, kMult }, { 0x00567F3F, 0xD9, 0x86, 0x0960, kMoveAfter, kMult },
    { 0x00567F4B, 0xD9, 0x86, 0x0964, kMoveAfter, kMult }, { 0x00567F57, 0xD9, 0x86, 0x0968, kMoveAfter, kMult },
    { 0x006F3A5F, 0xD9, 0x86, 0x0960, kMoveAfter, kMult }, { 0x006F3A6B, 0xD9, 0x86, 0x0964, kMoveAfter, kMult },
    { 0x006F3A77, 0xD9, 0x86, 0x0968, kMoveAfter, kMult }, { 0x006F56DF, 0xD9, 0x86, 0x0960, kMoveAfter, kMult },
    { 0x006F56EB, 0xD9, 0x86, 0x0964, kMoveAfter, kMult }, { 0x006F56F7, 0xD9, 0x86, 0x0968, kMoveAfter, kMult },
    { 0x0082B69F, 0xD9, 0x86, 0x0960, kMoveAfter, kMult }, { 0x0082B6AB, 0xD9, 0x86, 0x0964, kMoveAfter, kMult },
    { 0x0082B6B7, 0xD9, 0x86, 0x0968, kMoveAfter, kMult }, { 0x0082D31F, 0xD9, 0x86, 0x0960, kMoveAfter, kMult },
    { 0x0082D32B, 0xD9, 0x86, 0x0964, kMoveAfter, kMult }, { 0x0082D337, 0xD9, 0x86, 0x0968, kMoveAfter, kMult },
    // em0080 and copies pushed back, 0.7 kept per frame
    { 0x0049B2C1, 0xD9, 0x86, 0x1240, kMoveAfter, kKeep70 }, { 0x0049B2CD, 0xD9, 0x86, 0x1244, kMoveAfter, kKeep70 },
    { 0x0049B2D9, 0xD9, 0x86, 0x1248, kMoveAfter, kKeep70 }, { 0x006D692F, 0xD9, 0x86, 0x1310, kMoveAfter, kKeep70 },
    { 0x006D693B, 0xD9, 0x86, 0x1314, kMoveAfter, kKeep70 }, { 0x006D6947, 0xD9, 0x86, 0x1318, kMoveAfter, kKeep70 },
    { 0x007CA751, 0xD9, 0x86, 0x1310, kMoveAfter, kKeep70 }, { 0x007CA75D, 0xD9, 0x86, 0x1314, kMoveAfter, kKeep70 },
    { 0x007CA769, 0xD9, 0x86, 0x1318, kMoveAfter, kKeep70 },
    // em0180 turning on after a manoeuvre
    { 0x004F7BB9, 0xD8, 0x86, 0x0094, kMoveBefore, kMult }, { 0x004F8AD0, 0xD8, 0x86, 0x0094, kMoveBefore, kMult },
    { 0x004F92CC, 0xD8, 0x86, 0x0094, kMoveBefore, kMult },
};
static const size_t kMoveStub = 20;

static size_t BuildMoveStub(uint8_t* p, const MoveSite& s)
{
    uint8_t* const start = p;
    const uint32_t offset = s.offset, factor = uint32_t(reinterpret_cast<uintptr_t>(&g_moveFactor[s.factor]));
    auto code = [&](uint8_t a, uint8_t b) { *p++ = a; *p++ = b; };
    auto field = [&](uint8_t op, uint8_t modrm) { code(op, modrm); memcpy(p, &offset, 4); p += 4; };
    auto scale = [&] { code(0xD8, 0x0D); memcpy(p, &factor, 4); p += 4; };   // FMUL [factor]
    switch (s.how) {
    case kMoveBefore: scale(); field(s.op, s.modrm); break;
    case kMoveAfter:  field(s.op, s.modrm); scale(); break;
    case kMoveKeep:   code(0xD9, 0xC0); scale(); field(0xD9, uint8_t(s.modrm | 0x08)); break;   // FLD ST0 ... FSTP
    case kMoveAdd:    field(0xD9, s.modrm); scale(); code(0xDE, 0xC1); break;                   // FLD ... FADDP
    }
    *p++ = 0xC3;
    return p - start;
}

// Constants: kPerFrame = a way or limit per frame (value * mult), kGapShare = a share of a gap per frame.
enum MoveConstKind : uint8_t { kPerFrame, kGapShare };
static struct MoveConst { uintptr_t constVa; float value; MoveConstKind kind; float now; } g_moveConst[] = {
    { 0x0163D2E8, 0.699999988f, kPerFrame, 0.699999988f },   // Raiden and a DLC character: way per frame
    { 0x0163DEC0, 0.349999994f, kPerFrame, 0.349999994f },   // DLC character
    { 0x0163CCE0, 0.00999999978f, kPerFrame, 0.00999999978f },   // soldiers: moved less than this in a frame = stopped
    { 0x0163B728, 0.100000001f, kGapShare, 0.100000001f },    // lean of an enemy
    { 0x0163CB1C, 0.25f, kGapShare, 0.25f },
};
static const struct { uintptr_t va; uint8_t index, op, modrm; } MOVE_CONSTS[] = {
    { 0x00B9A069, 0, 0xD9, 0x05 }, { 0x00BA808F, 0, 0xD9, 0x05 }, { 0x008AD94F, 0, 0xD9, 0x05 },
    { 0x0087F946, 1, 0xD9, 0x05 }, { 0x0087FAB4, 1, 0xD9, 0x05 },
    { 0x0062E14D, 2, 0xD9, 0x05 }, { 0x0072090D, 2, 0xD9, 0x05 }, { 0x00B425FD, 2, 0xD9, 0x05 },
    { 0x004FAF86, 3, 0xD8, 0x0D }, { 0x007EFF96, 3, 0xD8, 0x0D },
    { 0x004FB238, 4, 0xD8, 0x0D }, { 0x007F0248, 4, 0xD8, 0x0D },
};
// Blade Wolf leaving the ground at the end of a move: CALL D3DX(out = velocity, root motion, matrix)
static const uintptr_t VA_MOVE_ROTATE = 0x008B2F5B, VA_ROTATE = 0x01436F2C;
typedef float* (__stdcall *RotateFn)(float* out, const float* in, const float* matrix);
static RotateFn g_rotate = nullptr;
static float* __stdcall RotateToSpeed(float* out, const float* in, const float* matrix)
{
    float* r = g_rotate(out, in, matrix);
    for (int i = 0; i < 3; ++i) out[i] *= g_moveFactor[kInv];
    return r;
}

static void UpdateMoveSpeed()   // once per frame, after g_camScale
{
    const float m = g_camScale;
    auto keep = [m](float k) { return m == 1.0f ? 1.0f : (1.0f - powf(k, m)) / (1.0f - k); };   // the same way in the end as at 60 fps
    g_moveFactor[kInv] = 1.0f / m;
    g_moveFactor[kInv2] = 1.0f / (m * m);
    g_moveFactor[kMult] = m;
    g_moveFactor[kKeep70] = keep(0.7f);
    g_moveFactor[kKeep88] = keep(0.88f);
    g_moveFactor[kKeep92] = keep(0.92f);
    g_moveFactor[kKeep96] = keep(0.96f);
    for (MoveConst& c : g_moveConst) c.now = m == 1.0f ? c.value : c.kind == kGapShare ? 1.0f - powf(1.0f - c.value, m) : c.value * m;
}

static void InstallMoveSpeed(const char* ini)
{
    if (!GetPrivateProfileIntA("Fixes", "EnemyTimingFix", 1, ini) || !GetPrivateProfileIntA("Fixes", "MoveSpeedFix", 1, ini)) return;
    const size_t size = _countof(MOVE_SITES) * kMoveStub;
    uint8_t* code = static_cast<uint8_t*>(VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!code) return;
    memset(code, 0xCC, size);
    for (size_t i = 0; i < _countof(MOVE_SITES); ++i) BuildMoveStub(code + i * kMoveStub, MOVE_SITES[i]);
    DWORD old;
    if (!VirtualProtect(code, size, PAGE_EXECUTE_READ, &old)) return;
    FlushInstructionCache(GetCurrentProcess(), code, size);
    unsigned n = 0;
    for (size_t i = 0; i < _countof(MOVE_SITES); ++i) {
        const MoveSite& s = MOVE_SITES[i];
        uint8_t want[6] = { s.op, s.modrm };
        const uint32_t offset = s.offset;
        memcpy(want + 2, &offset, 4);
        if (Matches("MoveSpeed", s.va, want, sizeof want)) { WriteCall(s.va, code + i * kMoveStub, sizeof want); ++n; }
    }
    for (const auto& s : MOVE_CONSTS) {
        uint8_t bytes[6] = { s.op, s.modrm };
        uint32_t a = uint32_t(g_moveConst[s.index].constVa + g_delta);
        memcpy(bytes + 2, &a, 4);
        if (!Matches("MoveConst", s.va, bytes, sizeof bytes)) continue;
        a = uint32_t(reinterpret_cast<uintptr_t>(&g_moveConst[s.index].now));
        memcpy(bytes + 2, &a, 4);
        WriteBytes(s.va, bytes, sizeof bytes);
        ++n;
    }
    g_rotate = reinterpret_cast<RotateFn>(VA_ROTATE + g_delta);
    uint8_t call[5] = { 0xE8 };
    const int32_t rel = int32_t(VA_ROTATE - (VA_MOVE_ROTATE + 5));
    memcpy(call + 1, &rel, sizeof rel);
    if (Matches("MoveRotate", VA_MOVE_ROTATE, call, sizeof call)) { WriteCall(VA_MOVE_ROTATE, reinterpret_cast<const void*>(&RotateToSpeed), sizeof call); ++n; }
    Log("Moves too slow or too fast above 60 fps: %u of %u corrected.", n, unsigned(_countof(MOVE_SITES) + _countof(MOVE_CONSTS) + 1));
}
