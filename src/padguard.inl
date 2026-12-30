// Guard for the game's list of DirectInput game controllers. See docs/RESEARCH.md section 64.
// At start (0x00DDB140) the game lists every attached device that Windows calls a game controller, but it has room for four: pointers at
// [0x01DD05A8 + 4 n], and "its name contains XBOX 360" flags just before them, at [0x01DD0598 + 4 n]. Its callback 0x00DDA170 does not check n,
// so the flag of the fifth device lands on the pointer of the first one. Flag 1 (an XBOX 360 pad, real or virtual): the game crashes at
// 0x00DDB19C reading address 1. Flag 0: it takes the list for empty and drops every controller in it. Here the listing stops after four.
static const uintptr_t VA_PAD_LIST = 0x00DDA170, VA_PAD_COUNT = 0x01DD0808;
static const uint8_t kPadListOrig[]  = { 0x8B, 0x15 };                  // MOV EDX,[count], relocated operand
static const uint8_t kPadListOrig2[] = { 0xA1 };                        // MOV EAX,[IDirectInput8]
static const uint8_t kPadListOrig3[] = { 0x8B, 0x08, 0x56, 0x8B, 0x74, 0x24, 0x08, 0x6A, 0x00, 0x8D, 0x14, 0x95 };
extern "C" {
    uintptr_t g_padListCount = 0, g_padListBack = 0;
    extern int32_t g_padListFull;                                        // the listing was stopped: more than four devices
}
extern "C" __declspec(naked) void PadListHook()                          // BOOL CALLBACK (const DIDEVICEINSTANCEA*, void*)
{
    __asm {
        mov   edx, dword ptr [g_padListCount]
        mov   edx, dword ptr [edx]
        cmp   edx, 4
        jae   full
        jmp   dword ptr [g_padListBack]
    full:
        mov   dword ptr [g_padListFull], 1
        xor   eax, eax                                                   // DIENUM_STOP
        ret   8
    }
}

static void InstallPadGuard()
{
    bool ok = Matches("PadList", VA_PAD_LIST, kPadListOrig, sizeof kPadListOrig);
    ok &= Matches("PadList2", VA_PAD_LIST + 6, kPadListOrig2, sizeof kPadListOrig2);
    ok &= Matches("PadList3", VA_PAD_LIST + 11, kPadListOrig3, sizeof kPadListOrig3);
    ok = ok && *At<uint32_t>(VA_PAD_LIST + 2) == uint32_t(VA_PAD_COUNT + g_delta);
    if (ok) {
        g_padListCount = VA_PAD_COUNT + g_delta;
        g_padListBack = VA_PAD_LIST + g_delta + 6;
        WriteJmp(VA_PAD_LIST, &PadListHook, 6);
    }
    Log(ok ? "Crash guard: the game lists at most four game controllers." : "Crash guard: controller list signature not matched, not applied.");
}
