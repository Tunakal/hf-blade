// GAME RESULT and RANKING RESULT at their original speed ([General] CounterFix, GitHub issue 24). See docs/RESEARCH.md section 71.
// Opened from the chapter menu they wait 3 frames and fade in (the fade is in timesteps.inl). Elsewhere they fill up row by row:
// Three functions build the rows step by step, one step per drawn frame, with 8 and 16 bit counters that the earlier sweeps did not look for.
// In the menus the game draws 30 frames a second, so at 360 fps the lists were there 12 times too fast. They run once per original frame now.
extern "C" { uintptr_t g_resultRowsResume = 0, g_rankRowResume = 0, g_rankBarsResume = 0, g_menuWaitResume = 0; }
static const uintptr_t VA_RESULT_ROWS = 0x00D09750, VA_RANK_ROW = 0x00D37800, VA_RANK_BARS = 0x00CC5290, VA_MENU_WAIT = 0x009ACFC4, VA_MENU_WAIT_END = 0x009AD74F;
static const uint8_t kResultRowsOrig[] = { 0x81, 0xEC, 0x6C, 0x01, 0x00, 0x00 };         // SUB ESP, 0x16C
static const uint8_t kRankRowOrig[]    = { 0x83, 0xEC, 0x68, 0x56, 0x8B, 0xF1 };         // SUB ESP, 0x68; PUSH ESI; MOV ESI, ECX
static const uint8_t kRankBarsOrig[]   = { 0x80, 0xB9, 0xD9, 0x00, 0x00, 0x00, 0x00 };   // CMP BYTE [ECX+0xD9], 0
extern "C" __declspec(naked) void ResultRowsHook()
{
    __asm {
        cmp   dword ptr [g_counterStep], 0
        je    skip
        sub   esp, 0x16C
        jmp   dword ptr [g_resultRowsResume]
    skip:
        ret
    }
}
extern "C" __declspec(naked) void RankRowHook()
{
    __asm {
        cmp   dword ptr [g_counterStep], 0
        je    skip
        sub   esp, 0x68
        push  esi
        mov   esi, ecx
        jmp   dword ptr [g_rankRowResume]
    skip:
        ret
    }
}
extern "C" __declspec(naked) void RankBarsHook()
{
    __asm {
        cmp   dword ptr [g_counterStep], 0
        je    skip
        cmp   byte ptr [ecx + 0xD9], 0
        jmp   dword ptr [g_rankBarsResume]
    skip:
        ret
    }
}
static const uint8_t kMenuWaitOrig[]   = { 0x40, 0x89, 0x45, 0x68, 0xE9, 0x82, 0x07, 0x00, 0x00 };   // INC EAX; MOV [EBP+0x68], EAX; JMP 0x009AD74F
extern "C" __declspec(naked) void MenuWaitHook()
{
    __asm {
        add   eax, dword ptr [g_counterStep]
        mov   dword ptr [ebp + 0x68], eax
        jmp   dword ptr [g_menuWaitResume]
    }
}
static void InstallResultScreens(const char* ini)
{
    if (!GetPrivateProfileIntA("General", "CounterFix", 1, ini)) return;
    if (!Matches("ResultRows", VA_RESULT_ROWS, kResultRowsOrig, sizeof kResultRowsOrig) || !Matches("RankRow", VA_RANK_ROW, kRankRowOrig, sizeof kRankRowOrig)
        || !Matches("RankBars", VA_RANK_BARS, kRankBarsOrig, sizeof kRankBarsOrig) || !Matches("MenuWait", VA_MENU_WAIT, kMenuWaitOrig, sizeof kMenuWaitOrig)) { Log("Result screens: signatures do not match, not changed."); return; }
    g_resultRowsResume = reinterpret_cast<uintptr_t>(At<uint8_t>(VA_RESULT_ROWS + sizeof kResultRowsOrig));
    g_rankRowResume    = reinterpret_cast<uintptr_t>(At<uint8_t>(VA_RANK_ROW + sizeof kRankRowOrig));
    g_rankBarsResume   = reinterpret_cast<uintptr_t>(At<uint8_t>(VA_RANK_BARS + sizeof kRankBarsOrig));
    g_menuWaitResume   = reinterpret_cast<uintptr_t>(At<uint8_t>(VA_MENU_WAIT_END));
    WriteJmp(VA_RESULT_ROWS, reinterpret_cast<const void*>(&ResultRowsHook), sizeof kResultRowsOrig);
    WriteJmp(VA_RANK_ROW, reinterpret_cast<const void*>(&RankRowHook), sizeof kRankRowOrig);
    WriteJmp(VA_RANK_BARS, reinterpret_cast<const void*>(&RankBarsHook), sizeof kRankBarsOrig);
    WriteJmp(VA_MENU_WAIT, reinterpret_cast<const void*>(&MenuWaitHook), sizeof kMenuWaitOrig);
    Log("Result screens: lists fill up in real time.");
}
