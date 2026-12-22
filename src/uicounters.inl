// Whole-number frame counters of menus and HUD screens in real time ([General] CounterFix). See docs/RESEARCH.md section 36.
// They step by g_counterStep, the original UI frames in this frame (30 Hz in the game's 30 fps mode, else 60 Hz).

// "INC dword [ESI+off]" (6 bytes); a compare follows.
#define HFB_UI_COUNTER(name, off) \
    extern "C" __declspec(naked) void name() { __asm { \
        __asm push eax \
        __asm mov  eax, dword ptr [g_counterStep] \
        __asm add  dword ptr [esi + off], eax \
        __asm pop  eax \
        __asm ret } }
// "MOV EAX, [reg+off]; INC EAX; MOV [reg+off], EAX": the last MOV (6 bytes). EAX holds the old value plus 1 and is compared
// afterwards, for some with "== limit", so the step is never more than 1.
#define HFB_UI_STORE(name, reg, off) \
    extern "C" __declspec(naked) void name() { __asm { \
        __asm cmp  dword ptr [g_counterStep], 0 \
        __asm jne  keep \
        __asm dec  eax \
        __asm keep: \
        __asm mov  dword ptr [reg + off], eax \
        __asm ret } }

HFB_UI_COUNTER(UiCounter1B8, 0x1B8)
HFB_UI_COUNTER(UiCounter1DC, 0x1DC)
HFB_UI_COUNTER(UiCounter220, 0x220)
HFB_UI_COUNTER(UiCounter350, 0x350)
HFB_UI_COUNTER(UiCounterB4, 0xB4)
HFB_UI_COUNTER(UiCounterB0, 0xB0)
HFB_UI_COUNTER(UiCounter90, 0x90)
HFB_UI_COUNTER(UiCounter1F4, 0x1F4)
HFB_UI_COUNTER(UiCounter14C, 0x14C)
HFB_UI_COUNTER(UiCounter140, 0x140)
HFB_UI_STORE(UiStore1D8, esi, 0x1D8)
HFB_UI_STORE(UiStore46C, esi, 0x46C)
HFB_UI_STORE(UiStore370, esi, 0x370)

// op: the first two bytes (FF 86 = INC [ESI+off], 89 86 = MOV [ESI+off], EAX, 01 86 / 01 8E = ADD [ESI+off], EAX / ECX, which hold 1)
// Not 0x009B854F: [EDI+0x548] is the selected row of the options menu, stepped once per press.
static const struct { uintptr_t va; uint8_t op[2]; uint32_t off; void (*stub)(); } VA_UI_COUNTERS[] = {
    { 0x009AD8A8, { 0xFF, 0x86 }, 0x1B8, &UiCounter1B8 }, { 0x009AE2EA, { 0xFF, 0x86 }, 0x1DC, &UiCounter1DC },
    { 0x00CECD58, { 0xFF, 0x86 }, 0x220, &UiCounter220 }, { 0x00D068F8, { 0xFF, 0x86 }, 0x350, &UiCounter350 },
    { 0x00D152BD, { 0xFF, 0x86 }, 0xB4, &UiCounterB4 },   { 0x00D2B795, { 0xFF, 0x86 }, 0xB0, &UiCounterB0 },
    { 0x00D3C94E, { 0xFF, 0x86 }, 0x90, &UiCounter90 },   { 0x00D3F521, { 0xFF, 0x86 }, 0x1F4, &UiCounter1F4 },
    { 0x00D4BEA1, { 0xFF, 0x86 }, 0x14C, &UiCounter14C }, { 0x00D4C094, { 0xFF, 0x86 }, 0x14C, &UiCounter14C },
    { 0x00D4C183, { 0xFF, 0x86 }, 0x14C, &UiCounter14C }, { 0x00D5EF20, { 0xFF, 0x86 }, 0x14C, &UiCounter14C },
    { 0x00D5F26E, { 0xFF, 0x86 }, 0x14C, &UiCounter14C }, { 0x00D5F347, { 0xFF, 0x86 }, 0x14C, &UiCounter14C },
    { 0x00D5AAD2, { 0xFF, 0x86 }, 0x140, &UiCounter140 },
    { 0x009AFA52, { 0x89, 0x86 }, 0x1D8, &UiStore1D8 },
    { 0x009BC222, { 0x89, 0x86 }, 0x46C, &UiStore46C },   { 0x009C38F4, { 0x89, 0x86 }, 0x370, &UiStore370 },
    { 0x00CECBB2, { 0x01, 0x86 }, 0x220, &UiCounter220 }, { 0x00CCEFCF, { 0x01, 0x8E }, 0xB0, &UiCounterB0 },   // BP wait; texts shown letter by letter
};

static void InstallUiCounters(const char* ini)
{
    if (!GetPrivateProfileIntA("General", "CounterFix", 1, ini)) return;
    unsigned n = 0;
    for (const auto& c : VA_UI_COUNTERS) {
        const uint8_t* p = At<uint8_t>(c.va);
        if (p[0] != c.op[0] || p[1] != c.op[1] || *reinterpret_cast<const uint32_t*>(p + 2) != c.off) {
            Log("Signature mismatch at UiCounter (0x%08X): %02X %02X", (unsigned)(c.va + g_delta), p[0], p[1]);
            continue;
        }
        WriteCall(c.va, reinterpret_cast<const void*>(c.stub), 6);
        ++n;
    }
    Log("Menus: %u of %u whole-number counters in real time.", n, (unsigned)_countof(VA_UI_COUNTERS));
}
