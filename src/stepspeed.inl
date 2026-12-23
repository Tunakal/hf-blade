// Speeds that already contain the time step and are scaled by time again where they are used. Above 60 fps these moves are too
// slow (a quarter of the speed at 240 fps): boss Sam's lunge without his sword, Monsoon's wheel. RESEARCH sections 50 and 51.
extern "C" { float g_enemyJump = 1.0f; uintptr_t g_unitRateAddr = 0; }

// FLD [ESI+0x910]: the step without the frame multiplier. Keeps every register and the flags.
extern "C" __declspec(naked) void FldStepNoMult()
{
    __asm {
        fld   dword ptr [esi + 0x910]
        fdiv  dword ptr [g_camScale]
        ret
    }
}
extern "C" __declspec(naked) void FmulStepNoMult()   // FMUL [ESI+0x910]
{
    __asm {
        fmul  dword ptr [esi + 0x910]
        fdiv  dword ptr [g_camScale]
        ret
    }
}
extern "C" __declspec(naked) void EnemyJump()        // FMUL [ESI+0x920], ST0 = getRate(): upward speed of a jump
{
    __asm {
        fmul  dword ptr [esi + 0x920]
        fmul  dword ptr [g_enemyJump]
        ret
    }
}
// ADD [ESI+0x18A4], EDI (1): frames that Monsoon's wheel has touched the ground, compared with 5 (a sound) and 30 (it starts to roll).
// The first five stay single steps, so that the 5 is met exactly once; then 60 Hz ticks.
extern "C" __declspec(naked) void WheelGround()
{
    __asm {
        cmp   dword ptr [esi + 0x18A4], 6
        jl    one
        push  eax
        mov   eax, dword ptr [g_ticksSlow]
        add   dword ptr [esi + 0x18A4], eax
        pop   eax
        ret
    one:
        add   dword ptr [esi + 0x18A4], edi
        ret
    }
}
// CALL 0x00A92FF0 (getRate of the object's unit): the rate without the frame multiplier
extern "C" __declspec(naked) void UnitRateNoMult()
{
    __asm {
        call  dword ptr [g_unitRateAddr]
        fdiv  dword ptr [g_camScale]
        ret
    }
}
struct StepSpeedHook { uintptr_t va; uint8_t orig[6]; void (*stub)(); };
static const StepSpeedHook STEP_SPEED_HOOKS[] = {
    { 0x0042799B, { 0xD9, 0x86, 0x10, 0x09, 0x00, 0x00 }, &FldStepNoMult },    // boss Sam (em0020): dash, animation speed for the distance
    { 0x0042AF85, { 0xD9, 0x86, 0x10, 0x09, 0x00, 0x00 }, &FldStepNoMult },    // the same dash in a combo
    { 0x004303B9, { 0xD8, 0x8E, 0x10, 0x09, 0x00, 0x00 }, &FmulStepNoMult },   // lunge without his sword
    { 0x0053BA3D, { 0xD8, 0x8E, 0x10, 0x09, 0x00, 0x00 }, &FmulStepNoMult },   // Monsoon's wheel (MonYoyoObj): rolling
    { 0x0053BF63, { 0xD9, 0x86, 0x10, 0x09, 0x00, 0x00 }, &FldStepNoMult },    // ... and back to its start
    { 0x0053C58F, { 0x01, 0xBE, 0xA4, 0x18, 0x00, 0x00 }, &WheelGround },
};
static const uintptr_t VA_UNIT_RATE = 0x00A92FF0, VA_STAGE_SPIN = 0x009F8739;   // cScrObj: angle += speed * getRate() * getRate() / 60
static const uintptr_t VA_ENEMY_JUMP[] = { 0x005F75CB, 0x005F96AF };           // the player's jump (section 25) in an enemy class
static const uint8_t   kEnemyJumpOrig[] = { 0xD8, 0x8E, 0x20, 0x09, 0x00, 0x00 };

// Operands that point at a changing value. kPlain: a factor next to [ESI+0x910] that takes the multiplier out again; kKept: the same for a
// share that is kept per frame; kShare: a share of a gap per frame.
enum StepSpeedKind : uint8_t { kPlain, kKept, kShare };
struct StepSpeedConst { uintptr_t constVa; float value; StepSpeedKind kind; float now; };
static StepSpeedConst g_stepSpeed[] = {
    { 0x0163B728, 0.100000001f, kPlain, 0.100000001f },     // boss Sam pushed back
    { 0x01643668, -0.0299999993f, kPlain, -0.0299999993f }, // downward speed at the start of a fall
    { 0x0163BAD8, 0.800000012f, kKept, 0.800000012f },      // speed kept per frame: 0.8 ^ mult
    { 0x0163BAF8, 0.300000012f, kShare, 0.300000012f },    // Monsoon's wheel turning to the player
};
static const struct { uintptr_t va; uint8_t index, op, modrm; } STEP_SPEED_CONSTS[] = {
    { 0x0042FEAA, 0, 0xD8, 0x0D }, { 0x0043010A, 0, 0xD8, 0x0D },
    { 0x00637757, 1, 0xD8, 0x0D }, { 0x00729657, 1, 0xD8, 0x0D }, { 0x00B4B247, 1, 0xD8, 0x0D },
    { 0x004E4E7E, 2, 0xD8, 0x0D }, { 0x006E200E, 2, 0xD8, 0x0D }, { 0x007E7B0E, 2, 0xD8, 0x0D },
    { 0x0053B372, 3, 0xD9, 0x05 }, { 0x0053C0CF, 3, 0xD9, 0x05 },
};

static void UpdateStepSpeed()   // once per frame, after g_camScale
{
    const float m = g_camScale;
    for (StepSpeedConst& c : g_stepSpeed)
        c.now = m == 1.0f ? c.value : c.kind == kShare ? 1.0f - powf(1.0f - c.value, m) : (c.kind == kKept ? powf(c.value, m) : c.value) / m;
    g_enemyJump = m == 1.0f ? 1.0f : (2.0f + m) / (3.0f * m);   // as in JumpImpulseHook
}

static void InstallStepSpeed(const char* ini)
{
    unsigned n = 0, all = 0;
    if (GetPrivateProfileIntA("Fixes", "EnemyTimingFix", 1, ini)) {
        all += (unsigned)(_countof(STEP_SPEED_HOOKS) + _countof(STEP_SPEED_CONSTS)) + 1;
        g_unitRateAddr = VA_UNIT_RATE + g_delta;
        uint8_t call[5] = { 0xE8 };
        const int32_t rel = int32_t(VA_UNIT_RATE - (VA_STAGE_SPIN + 5));
        memcpy(call + 1, &rel, sizeof rel);
        if (Matches("StageSpin", VA_STAGE_SPIN, call, sizeof call)) { WriteCall(VA_STAGE_SPIN, reinterpret_cast<const void*>(&UnitRateNoMult), sizeof call); ++n; }
        for (const auto& h : STEP_SPEED_HOOKS)
            if (Matches("StepSpeed", h.va, h.orig, sizeof h.orig)) { WriteCall(h.va, reinterpret_cast<const void*>(h.stub), sizeof h.orig); ++n; }
        for (const auto& s : STEP_SPEED_CONSTS) {
            uint8_t code[6] = { s.op, s.modrm };
            uint32_t a = uint32_t(g_stepSpeed[s.index].constVa + g_delta);
            memcpy(code + 2, &a, 4);
            if (!Matches("StepSpeedConst", s.va, code, sizeof code)) continue;
            a = uint32_t(reinterpret_cast<uintptr_t>(&g_stepSpeed[s.index].now));
            memcpy(code + 2, &a, 4);
            WriteBytes(s.va, code, sizeof code);
            ++n;
        }
    }
    if (GetPrivateProfileIntA("Fixes", "JumpFix", 1, ini)) {
        all += (unsigned)_countof(VA_ENEMY_JUMP);
        for (uintptr_t va : VA_ENEMY_JUMP)
            if (Matches("EnemyJump", va, kEnemyJumpOrig, sizeof kEnemyJumpOrig)) { WriteCall(va, reinterpret_cast<const void*>(&EnemyJump), sizeof kEnemyJumpOrig); ++n; }
    }
    Log("Speeds with the step in them twice: %u of %u corrected.", n, all);
}
