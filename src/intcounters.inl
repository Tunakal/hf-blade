// Whole-number frame counters of characters and enemies in real time ([Fixes] EnemyTimingFix). See docs/RESEARCH.md section 35.
// The game steps them by 1 per rendered frame. Each site becomes a CALL that steps by g_ticksSlow, the whole 60 Hz ticks of
// this frame (0 or 1 above 60 fps, 1 at 60 fps and with F9, up to 2 below).

// "MOV EAX, [ESI+off]; DEC EAX; MOV [ESI+off], EAX": the last MOV (6 bytes). EAX holds the old value minus 1 and must hold the
// stored value afterwards (some sites test it). No site uses the flags of the DEC after the MOV.
#define HFB_COUNTER_DOWN(name, off) \
    extern "C" __declspec(naked) void name() { __asm { \
        __asm inc  eax \
        __asm sub  eax, dword ptr [g_ticksSlow] \
        __asm jns  keep \
        __asm xor  eax, eax \
        __asm keep: \
        __asm mov  dword ptr [esi + off], eax \
        __asm ret } }
// "INC dword [ESI+off]" (6 bytes); a compare follows.
#define HFB_COUNTER_UP(name, off) \
    extern "C" __declspec(naked) void name() { __asm { \
        __asm push eax \
        __asm mov  eax, dword ptr [g_ticksSlow] \
        __asm add  dword ptr [esi + off], eax \
        __asm pop  eax \
        __asm ret } }
// "ADD dword [ESI+off], -3" (7 bytes); a JNS follows, so the flags of the SUB must survive (POP and RET keep them).
#define HFB_COUNTER_DOWN3(name, off) \
    extern "C" __declspec(naked) void name() { __asm { \
        __asm push eax \
        __asm mov  eax, dword ptr [g_ticksSlow] \
        __asm lea  eax, [eax + eax * 2] \
        __asm sub  dword ptr [esi + off], eax \
        __asm pop  eax \
        __asm ret } }

HFB_COUNTER_DOWN(CounterDown94C, 0x94C)     // Raiden, Sam: wait before a move can start again (15 or 20)
HFB_COUNTER_DOWN(CounterDown730, 0x730)     // every character: length of its own slow-down
HFB_COUNTER_DOWN(CounterDown734, 0x734)     //   delay before it
HFB_COUNTER_DOWN(CounterDown73C, 0x73C)     //   delays of two more
HFB_COUNTER_DOWN(CounterDown748, 0x748)
HFB_COUNTER_DOWN(CounterDown5464, 0x5464)   // DLC characters: input buffers (10)
HFB_COUNTER_DOWN(CounterDown5428, 0x5428)
HFB_COUNTER_DOWN(CounterDown5438, 0x5438)
HFB_COUNTER_DOWN(CounterDown543C, 0x543C)
HFB_COUNTER_DOWN(CounterDown55A4, 0x55A4)
HFB_COUNTER_DOWN(CounterDown55A8, 0x55A8)
HFB_COUNTER_UP(CounterUp940, 0x940)         // enemies: 30-frame wait before the next action
HFB_COUNTER_UP(CounterUp944, 0x944)
HFB_COUNTER_UP(CounterUp166C, 0x166C)       // bosses: gauge, +1 or -3 per frame, 0 to 120
HFB_COUNTER_UP(CounterUp1750, 0x1750)
HFB_COUNTER_DOWN3(CounterDown3_166C, 0x166C)
HFB_COUNTER_DOWN3(CounterDown3_1750, 0x1750)

// Section 42
// "DEC dword [ESI+off]" (6 bytes); a compare follows.
#define HFB_COUNTER_DEC(name, off) \
    extern "C" __declspec(naked) void name() { __asm { \
        __asm push eax \
        __asm mov  eax, dword ptr [g_ticksSlow] \
        __asm sub  dword ptr [esi + off], eax \
        __asm pop  eax \
        __asm ret } }
HFB_COUNTER_DOWN(CounterDownB90, 0xB90)     // Raiden, DLC characters: short window after a move (5 or 90)
HFB_COUNTER_DOWN(CounterDown2084, 0x2084)   // bosses: 10 frames without contact end a series of contact frames
HFB_COUNTER_DOWN(CounterDown1FA0, 0x1FA0)
HFB_COUNTER_UP(CounterUp2080, 0x2080)       //   the contact frames, compared with 2 and 3
HFB_COUNTER_UP(CounterUp1F9C, 0x1F9C)
HFB_COUNTER_DOWN(CounterDown8D4, 0x8D4)     // an object's wait
HFB_COUNTER_DOWN(CounterDown6F0, 0x6F0)     // camera: 15 frames before it lets go
HFB_COUNTER_DEC(CounterDec954, 0x954)       // em0130's end: explosions, then the end of the phase
// em0010's wait before its next action. "INC; CMP with the limit; JNE": the limit must be met exactly, so at most 1 per frame.
// A frame without a whole tick leaves the function like one that has not reached the limit (XOR EAX, EAX; POP ESI; RET).
extern "C" __declspec(naked) void CounterUp1ACC()
{
    __asm {
        cmp   dword ptr [g_ticksSlow], 0
        je    waits
        inc   dword ptr [esi + 0x1ACC]
        ret
    waits:
        add   esp, 4
        xor   eax, eax
        pop   esi
        ret
    }
}
// Player: frames in which the stick keeps its direction after the camera turned round. "DEC EAX; MOV [EBX+0x37E8], EAX".
// Only "> 0" is asked, so stopping at 0 instead of the game's -1 changes nothing.
extern "C" __declspec(naked) void CounterDown37E8()
{
    __asm {
        inc   eax
        sub   eax, dword ptr [g_ticksSlow]
        jns   keep
        xor   eax, eax
    keep:
        mov   dword ptr [ebx + 0x37E8], eax
        ret
    }
}

// Mission script of the RAY fight ("btl_ray02_2_end"): 120 frames, in which Raiden hits the tower, then the next part starts.
// The count is a local of the script: "INC dword [ESP+0x10]; XOR ESI, ESI" (here one return address higher). Section 48.
extern "C" __declspec(naked) void CounterScriptRay()
{
    __asm {
        mov   esi, dword ptr [g_ticksSlow]
        add   dword ptr [esp + 0x14], esi
        xor   esi, esi
        ret
    }
}
static const uintptr_t VA_SCRIPT_RAY = 0x00D60787;

// kind: 0 = MOV [ESI+off], EAX; 1 = INC [ESI+off]; 2 = ADD [ESI+off], -3; 3 = ADD [ESI+off], EBX (EBX = 1); 4 = DEC [ESI+off]; 5 = MOV [EBX+off], EAX
static const struct { uintptr_t va; uint32_t off; uint8_t kind; void (*stub)(); } VA_INT_COUNTERS[] = {
    { 0x00BC0A40, 0x94C, 0, &CounterDown94C }, { 0x00BA6EA6, 0x94C, 0, &CounterDown94C }, { 0x0087994A, 0x94C, 0, &CounterDown94C },
    { 0x00A8B811, 0x730, 0, &CounterDown730 }, { 0x00A8FBF1, 0x730, 0, &CounterDown730 }, { 0x00A99061, 0x730, 0, &CounterDown730 },
    { 0x00AA9D21, 0x730, 0, &CounterDown730 }, { 0x00ABB33C, 0x730, 0, &CounterDown730 },
    { 0x00A97F8E, 0x73C, 0, &CounterDown73C }, { 0x00A97FFC, 0x748, 0, &CounterDown748 }, { 0x00A9806A, 0x734, 0, &CounterDown734 },
    { 0x00B87282, 0x73C, 0, &CounterDown73C }, { 0x00B873F6, 0x748, 0, &CounterDown748 }, { 0x00B8756A, 0x734, 0, &CounterDown734 },
    { 0x008640C2, 0x73C, 0, &CounterDown73C }, { 0x008641DB, 0x748, 0, &CounterDown748 }, { 0x008642F4, 0x734, 0, &CounterDown734 },
    { 0x008A54BD, 0x73C, 0, &CounterDown73C }, { 0x008A5507, 0x748, 0, &CounterDown748 }, { 0x008A5551, 0x734, 0, &CounterDown734 },
    { 0x0085C72D, 0x5464, 0, &CounterDown5464 }, { 0x0085DBF5, 0x5428, 0, &CounterDown5428 }, { 0x0085DC06, 0x5438, 0, &CounterDown5438 },
    { 0x0085DC3A, 0x543C, 0, &CounterDown543C }, { 0x008A0D15, 0x55A4, 0, &CounterDown55A4 }, { 0x008A0D26, 0x55A8, 0, &CounterDown55A8 },
    { 0x00763F48, 0x940, 1, &CounterUp940 }, { 0x00B153D8, 0x940, 1, &CounterUp940 },
    { 0x0066EACF, 0x940, 3, &CounterUp940 }, { 0x0066ED46, 0x944, 3, &CounterUp944 },
    { 0x005B8254, 0x166C, 1, &CounterUp166C }, { 0x00848F14, 0x1750, 1, &CounterUp1750 },
    { 0x005B826F, 0x166C, 2, &CounterDown3_166C }, { 0x00848F2F, 0x1750, 2, &CounterDown3_1750 },
    { 0x00BF2A87, 0xB90, 0, &CounterDownB90 }, { 0x00AA23BF, 0xB90, 0, &CounterDownB90 },
    { 0x00818287, 0x2080, 1, &CounterUp2080 }, { 0x008182A4, 0x2084, 0, &CounterDown2084 },
    { 0x00AEB947, 0x1F9C, 1, &CounterUp1F9C }, { 0x00AEB964, 0x1FA0, 0, &CounterDown1FA0 },
    { 0x005CA371, 0x8D4, 0, &CounterDown8D4 }, { 0x00DD1EF2, 0x6F0, 0, &CounterDown6F0 },
    { 0x00613092, 0x954, 4, &CounterDec954 }, { 0x00B3B07B, 0x1ACC, 1, &CounterUp1ACC },
    { 0x00B93ACD, 0x37E8, 5, &CounterDown37E8 }, { 0x00A9A7B8, 0x37E8, 5, &CounterDown37E8 },
};

static void InstallIntCounters(const char* ini)
{
    if (!GetPrivateProfileIntA("Fixes", "EnemyTimingFix", 1, ini)) return;   // InstallTimeSteps logs it
    unsigned n = 0;
    for (const auto& c : VA_INT_COUNTERS) {
        static const uint8_t kHead[6][2] = { { 0x89, 0x86 }, { 0xFF, 0x86 }, { 0x83, 0x86 }, { 0x01, 0x9E }, { 0xFF, 0x8E }, { 0x89, 0x83 } };
        const uint8_t* p = At<uint8_t>(c.va);
        if (p[0] != kHead[c.kind][0] || p[1] != kHead[c.kind][1] || *reinterpret_cast<const uint32_t*>(p + 2) != c.off ||
            (c.kind == 2 && p[6] != 0xFD)) {
            Log("Signature mismatch at IntCounter (0x%08X): %02X %02X", (unsigned)(c.va + g_delta), p[0], p[1]);
            continue;
        }
        WriteCall(c.va, reinterpret_cast<const void*>(c.stub), c.kind == 2 ? 7 : 6);
        ++n;
    }
    static const uint8_t script[] = { 0xFF, 0x44, 0x24, 0x10, 0x33, 0xF6 };
    if (Matches("ScriptRay", VA_SCRIPT_RAY, script, sizeof script)) {
        WriteCall(VA_SCRIPT_RAY, &CounterScriptRay, sizeof script);
        Log("Counters: the scene after RAY's throw lasts as long as at 60 fps.");
    }
    Log("Counters: %u of %u whole-number character and enemy counters in real time.", n, (unsigned)_countof(VA_INT_COUNTERS));
}
