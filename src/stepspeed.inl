// Speeds that already contain the time step and are scaled by time again where they are used. Above 60 fps these moves are too
// slow (a quarter of the speed at 240 fps). Boss Sam's lunge without his sword is one of them. RESEARCH section 50.
extern "C" { float g_enemyJump = 1.0f; }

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
struct StepSpeedHook { uintptr_t va; uint8_t orig[6]; void (*stub)(); };
static const StepSpeedHook STEP_SPEED_HOOKS[] = {
    { 0x0042799B, { 0xD9, 0x86, 0x10, 0x09, 0x00, 0x00 }, &FldStepNoMult },    // boss Sam (em0020): dash, animation speed for the distance
    { 0x0042AF85, { 0xD9, 0x86, 0x10, 0x09, 0x00, 0x00 }, &FldStepNoMult },    // the same dash in a combo
    { 0x004303B9, { 0xD8, 0x8E, 0x10, 0x09, 0x00, 0x00 }, &FmulStepNoMult },   // lunge without his sword
};
static const uintptr_t VA_ENEMY_JUMP[] = { 0x005F75CB, 0x005F96AF };           // the player's jump (section 25) in an enemy class
static const uint8_t   kEnemyJumpOrig[] = { 0xD8, 0x8E, 0x20, 0x09, 0x00, 0x00 };

// FMUL [constant] right after FLD [ESI+0x910]: the operand points at a value that takes the multiplier out again.
struct StepSpeedConst { uintptr_t constVa; float value; bool keep; float now; };
static StepSpeedConst g_stepSpeed[] = {
    { 0x0163B728, 0.100000001f, false, 0.100000001f },     // boss Sam pushed back
    { 0x01643668, -0.0299999993f, false, -0.0299999993f }, // downward speed at the start of a fall
    { 0x0163BAD8, 0.800000012f, true, 0.800000012f },      // speed kept per frame: 0.8 ^ mult
};
static const struct { uintptr_t va; uint8_t index; } STEP_SPEED_CONSTS[] = {
    { 0x0042FEAA, 0 }, { 0x0043010A, 0 }, { 0x00637757, 1 }, { 0x00729657, 1 }, { 0x00B4B247, 1 },
    { 0x004E4E7E, 2 }, { 0x006E200E, 2 }, { 0x007E7B0E, 2 },
};

static void UpdateStepSpeed()   // once per frame, after g_camScale
{
    const float m = g_camScale;
    for (StepSpeedConst& c : g_stepSpeed) c.now = m == 1.0f ? c.value : (c.keep ? powf(c.value, m) : c.value) / m;
    g_enemyJump = m == 1.0f ? 1.0f : (2.0f + m) / (3.0f * m);   // as in JumpImpulseHook
}

static void InstallStepSpeed(const char* ini)
{
    unsigned n = 0, all = 0;
    if (GetPrivateProfileIntA("Fixes", "EnemyTimingFix", 1, ini)) {
        all += (unsigned)(_countof(STEP_SPEED_HOOKS) + _countof(STEP_SPEED_CONSTS));
        for (const auto& h : STEP_SPEED_HOOKS)
            if (Matches("StepSpeed", h.va, h.orig, sizeof h.orig)) { WriteCall(h.va, reinterpret_cast<const void*>(h.stub), sizeof h.orig); ++n; }
        for (const auto& s : STEP_SPEED_CONSTS) {
            uint8_t code[6] = { 0xD8, 0x0D };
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
    Log("Enemy speeds: %u of %u without the frame multiplier.", n, all);
}
