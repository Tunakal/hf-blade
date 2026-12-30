// Installs the tables of timers2.inl. See docs/RESEARCH.md section 44.
#include "timers2.inl"

// Dice rolls. In many enemy states the game rolls "attack now?" again on every rendered frame, so at 240 fps an enemy tried four
// times as often. A roll of the same call site and the same object (ESI) in the same 60 Hz tick now gives the same result.
// Only the calls in VA_DICE are redirected; every other random number (directions, effects, sounds) stays as it is.
struct DiceEntry {
    uint32_t site, object, tick, frame;
    uint8_t  next, count;                       // rolls of this site and object in this frame / stored in this tick
    struct { uint32_t lo, hi, value; } roll[8]; // several in one frame: a loop, or one place in a shared helper
};
static DiceEntry g_dice[1024];
static uint32_t  g_diceFrame = 1, g_diceTick = 1, g_diceRepeats = 0;
static DWORD     g_diceThread = 0;
typedef int32_t (__fastcall* DiceIntFn)(void* gen, void* edx, int32_t lo, int32_t hi);
typedef float   (__fastcall* DiceFloatFn)(void* gen, void* edx, float lo, float hi);
static uintptr_t g_diceIntAddr = 0, g_diceFloatAddr = 0;

// The stored value of this roll, or nullptr and the place for a new one in *store (nullptr: do not store).
static const uint32_t* DiceLookup(uint32_t site, uint32_t object, uint32_t lo, uint32_t hi, uint32_t** store)
{
    *store = nullptr;
    if (!g_hfrOn || g_camScale >= 1.0f || GetCurrentThreadId() != g_diceThread) return nullptr;
    uint32_t h = (site * 0x9E3779B1u) ^ (object * 0x85EBCA6Bu);
    h ^= h >> 15;
    DiceEntry* e = nullptr;
    for (uint32_t i = 0; i < 16 && !e; ++i) {
        DiceEntry& c = g_dice[(h + i) & (_countof(g_dice) - 1)];
        if (c.tick == g_diceTick && c.site == site && c.object == object) e = &c;
        else if (c.tick != g_diceTick) {   // free or old. A match further on would have been made this tick, before this one got old
            e = &c;
            e->site = site; e->object = object; e->tick = g_diceTick; e->frame = g_diceFrame; e->next = e->count = 0;
        }
    }
    if (!e) return nullptr;
    if (e->frame != g_diceFrame) { e->frame = g_diceFrame; e->next = 0; }
    if (e->next >= _countof(e->roll)) return nullptr;
    auto& r = e->roll[e->next++];
    if (e->next <= e->count && r.lo == lo && r.hi == hi) { ++g_diceRepeats; return &r.value; }
    e->count = e->next;   // new, or not the same roll as before: what follows is new too
    r.lo = lo; r.hi = hi;
    *store = &r.value;
    return nullptr;
}
extern "C" int32_t __fastcall DiceIntImpl(void* gen, uint32_t object, int32_t lo, int32_t hi)
{
    uint32_t* store;
    if (const uint32_t* v = DiceLookup(uint32_t(reinterpret_cast<uintptr_t>(_ReturnAddress())), object, uint32_t(lo), uint32_t(hi), &store)) return int32_t(*v);
    const int32_t v = reinterpret_cast<DiceIntFn>(g_diceIntAddr)(gen, nullptr, lo, hi);
    if (store) *store = uint32_t(v);
    return v;
}
extern "C" float __fastcall DiceFloatImpl(void* gen, uint32_t object, float lo, float hi)
{
    uint32_t a, b, *store;
    memcpy(&a, &lo, 4); memcpy(&b, &hi, 4);
    float v;
    if (const uint32_t* s = DiceLookup(uint32_t(reinterpret_cast<uintptr_t>(_ReturnAddress())), object, a, b, &store)) { memcpy(&v, s, 4); return v; }
    v = reinterpret_cast<DiceFloatFn>(g_diceFloatAddr)(gen, nullptr, lo, hi);
    if (store) memcpy(store, &v, 4);
    return v;
}
// The generators are __thiscall with two arguments. EDX is free there, so it brings the object along.
extern "C" __declspec(naked) void DiceInt() { __asm { __asm mov edx, esi __asm jmp DiceIntImpl } }
extern "C" __declspec(naked) void DiceFloat() { __asm { __asm mov edx, esi __asm jmp DiceFloatImpl } }
static const uintptr_t VA_DICE_INT = 0x00DDE2D0, VA_DICE_FLOAT = 0x00DDE300;

static void UpdateMoreSteps()   // once per frame, last
{
    for (TimeStep& t : g_moreSteps) ScaleStep(t);
    g_diceThread = GetCurrentThreadId();
    ++g_diceFrame;
    if (g_ticksSlow > 0) ++g_diceTick;
}

// Copies the stubs into executable memory and fills their holes. Returns the start of the copy.
static const uint8_t* BuildStubs()
{
    uint8_t* code = static_cast<uint8_t*>(VirtualAlloc(nullptr, sizeof STUB_CODE, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!code) return nullptr;
    memcpy(code, STUB_CODE, sizeof STUB_CODE);
    const uintptr_t vars[] = { reinterpret_cast<uintptr_t>(&g_ticksSlow), reinterpret_cast<uintptr_t>(&g_counterStep),
                               reinterpret_cast<uintptr_t>(&g_camScale), reinterpret_cast<uintptr_t>(&g_uiScale) };
    for (const auto& h : STUB_HOLES) {
        const uint32_t v = h.kind < 4 ? uint32_t(vars[h.kind]) : h.kind == 4 ? uint32_t(h.va + g_delta)
                                      : uint32_t(h.va + g_delta - (reinterpret_cast<uintptr_t>(code) + h.at + 4));
        memcpy(code + h.at, &v, sizeof v);
    }
    DWORD old;
    if (!VirtualProtect(code, sizeof STUB_CODE, PAGE_EXECUTE_READ, &old)) return nullptr;
    FlushInstructionCache(GetCurrentProcess(), code, sizeof STUB_CODE);
    return code;
}
static bool IsMenuCode(uintptr_t va) { return (va >= 0x00C80000 && va < 0x00DA0000) || (va >= 0x00980000 && va < 0x009D0000); }

// Playable Sam's stored button press: 10 frames, and the game waits for exactly 0. In real time it went past 0 and stayed for ever, so an old
// press could start a move by itself. Stops at 0 now. "FSUB [1.0]", EAX is loaded again behind it.
extern "C" __declspec(naked) void SamBufferHook()
{
    __asm {
        fsub  dword ptr [g_camScale]
        fldz
        fcomp st(1)
        fnstsw ax
        test  ah, 1            // 0 < the rest
        jnz   done
        fstp  st(0)
        fldz
    done:
        ret
    }
}
static const uintptr_t VA_SAM_BUFFER = 0x0085DC23, VA_SAM_BUFFER_ONE = 0x0163B5E0;
// A soldier of the Sam DLC (EmC010) waits until his counter IS the limit. At 30 fps it goes up by 2 and could step over it: "is or is past" now (JNE -> JL).
static const uintptr_t VA_WAIT_EQUAL = 0x0070A3E7;
static const uint8_t   kWaitEqualOrig[] = { 0x75, 0x0C, 0x81, 0xA6, 0xA4, 0x0E, 0x00, 0x00 };

static void InstallMoreSteps(const char* ini)
{
    // MoreTimingFix and EnemyDecisionFix: to find a fault without switching off the older fixes too
    const bool more = GetPrivateProfileIntA("Fixes", "MoreTimingFix", 1, ini) != 0, old = GetPrivateProfileIntA("Fixes", "EnemyTimingFix", 1, ini) != 0;
    const bool game = more && old, ui = more && GetPrivateProfileIntA("General", "CounterFix", 1, ini) != 0;
    const bool decide = old && GetPrivateProfileIntA("Fixes", "EnemyDecisionFix", 1, ini) != 0;
    unsigned steps = 0, stubs = 0, dice = 0;
    for (const auto& s : VA_MORE_STEPS) {
        const TimeStep& t = g_moreSteps[s.step];
        if (!(IsMenuCode(s.va) ? ui : game)) continue;
        const uint8_t* p = At<uint8_t>(s.va);
        uint32_t operand;
        memcpy(&operand, p + 2, sizeof operand);
        if (p[0] != s.op || p[1] != s.modrm || operand != uint32_t(t.constVa + g_delta)) {
            Log("Signature mismatch at MoreStep (0x%08X): %02X %02X %08X", (unsigned)(s.va + g_delta), p[0], p[1], operand);
            continue;
        }
        uint8_t now[6] = { uint8_t(s.op == 0xDC ? 0xD8 : s.op), s.modrm };
        const uint32_t addr = uint32_t(reinterpret_cast<uintptr_t>(&t.now));
        memcpy(now + 2, &addr, sizeof addr);
        WriteBytes(s.va, now, sizeof now);
        ++steps;
    }
    if (const uint8_t* code = (game || ui) ? BuildStubs() : nullptr) {
        for (const auto& s : STUB_SITES) {
            if (!(IsMenuCode(s.va) ? ui : game)) continue;
            uint8_t want[sizeof s.orig];
            memcpy(want, s.orig, sizeof want);
            if (s.reloc != 255) { uint32_t a; memcpy(&a, want + s.reloc, 4); a += uint32_t(g_delta); memcpy(want + s.reloc, &a, 4); }
            if (!Matches("MoreCounter", s.va, want, s.len)) continue;
            WriteCall(s.va, code + s.stub, s.len);
            ++stubs;
        }
    }
    if (game) {
        uint8_t want[6] = { 0xD8, 0x25 };
        const uint32_t one = uint32_t(VA_SAM_BUFFER_ONE + g_delta);
        memcpy(want + 2, &one, sizeof one);
        if (Matches("SamBuffer", VA_SAM_BUFFER, want, sizeof want)) WriteCall(VA_SAM_BUFFER, reinterpret_cast<const void*>(&SamBufferHook), sizeof want);
        const uint8_t less = 0x7C;
        if (Matches("WaitEqual", VA_WAIT_EQUAL, kWaitEqualOrig, sizeof kWaitEqualOrig)) WriteBytes(VA_WAIT_EQUAL, &less, 1);
    }
    if (decide) {
        g_diceIntAddr = VA_DICE_INT + g_delta;
        g_diceFloatAddr = VA_DICE_FLOAT + g_delta;
        for (uint32_t va : VA_DICE) {
            const uint8_t* p = At<uint8_t>(va);
            int32_t rel;
            memcpy(&rel, p + 1, sizeof rel);
            const uintptr_t target = va + 5 + rel;
            if (p[0] != 0xE8 || (target != VA_DICE_INT && target != VA_DICE_FLOAT)) { Log("Signature mismatch at Dice (0x%08X).", (unsigned)(va + g_delta)); continue; }
            WriteCall(va, target == VA_DICE_INT ? reinterpret_cast<const void*>(&DiceInt) : reinterpret_cast<const void*>(&DiceFloat), 5);
            ++dice;
        }
    }
    Log("More timers: %u of %u steps, %u of %u counters, %u of %u enemy decisions in real time.", steps, (unsigned)_countof(VA_MORE_STEPS),
        stubs, (unsigned)_countof(STUB_SITES), dice, (unsigned)_countof(VA_DICE));
}
