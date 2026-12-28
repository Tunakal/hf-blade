// [General] SkipTitleEye and SkipCredits, both off by default. See docs/RESEARCH.md section 61.

// Title screen: Raiden (Pl0110) plays animation "0001" once, opening his eye, then the idle "0000"; only when that has begun does he set the
// flag [0x01B3920C] the menu waits for. The game can start him in "0000" at once (0x005F0BA0), as it does when it comes back from another
// screen. Here it always does, and the menu sets the flag itself as soon as the title has loaded.
static const uintptr_t VA_EYE_START = 0x005F1197;    // JE over CALL 0x005F0BA0 (the test before it: "coming back?")
static const uintptr_t VA_EYE_WAIT  = 0x009A7249;    // cTitleStart, state 1: CMP [0x01B3920C],0; JE out
static const uintptr_t VA_EYE_FLAG  = 0x01B3920C;
static const uint8_t kEyeStartOrig[] = { 0x74, 0x07, 0x8B, 0xCF, 0xE8, 0x00, 0xFA, 0xFF, 0xFF, 0x5F, 0x5E, 0xB8, 0x01, 0x00, 0x00, 0x00 };
static const uint8_t kEyeStartSkip[] = { 0x90, 0x90 };
static const uint8_t kEyeWaitOrig[]  = { 0x83, 0x3D };                                     // ... address of the flag, relocated ...
static const uint8_t kEyeWaitOrig2[] = { 0x00, 0x0F, 0x84, 0x3D, 0x02, 0x00, 0x00 };
static const uint8_t kEyeWaitSkip[]  = { 0xC7, 0x05 };                                     // MOV [flag],1
static const uint8_t kEyeWaitSkip2[] = { 0x01, 0x00, 0x00, 0x00, 0x90, 0x90, 0x90 };

// Credits: phases F09 (story) and F32 / F34 (the two DLC campaigns) create the rolling text (cCredit) when they start. Without it (the game
// allows for a failed allocation) they go straight on to the fade, the title logo and the results.
static const uintptr_t VA_CREDITS_STORY = 0x00D5F6C6, VA_CREDITS_DLC = 0x00D65BB6;         // CALL 0x00D421B0: EAX = new cCredit or 0
static const uint8_t kCreditsStoryOrig[] = { 0xE8, 0xE5, 0x2A, 0xFE, 0xFF, 0x8D, 0x8C, 0x24, 0x90, 0x00, 0x00, 0x00, 0x89, 0x87, 0x1C, 0x01, 0x00, 0x00 };
static const uint8_t kCreditsDlcOrig[]   = { 0xE8, 0xF5, 0xC5, 0xFD, 0xFF, 0x8D, 0x8C, 0x24, 0x90, 0x00, 0x00, 0x00, 0x89, 0x87, 0x1C, 0x01, 0x00, 0x00 };
static const uint8_t kCreditsSkip[]      = { 0x31, 0xC0, 0x90, 0x90, 0x90 };               // XOR EAX,EAX

static void InstallSkips(const char* ini)
{
    if (GetPrivateProfileIntA("General", "SkipTitleEye", cfg::kSkipTitleEye, ini)) {
        bool ok = Matches("EyeStart", VA_EYE_START, kEyeStartOrig, sizeof kEyeStartOrig);
        ok &= Matches("EyeWait", VA_EYE_WAIT, kEyeWaitOrig, sizeof kEyeWaitOrig);
        ok &= Matches("EyeWait2", VA_EYE_WAIT + 6, kEyeWaitOrig2, sizeof kEyeWaitOrig2);
        ok &= *At<uint32_t>(VA_EYE_WAIT + 2) == VA_EYE_FLAG + g_delta;
        if (ok) {
            WriteBytes(VA_EYE_START, kEyeStartSkip, sizeof kEyeStartSkip);
            WriteBytes(VA_EYE_WAIT, kEyeWaitSkip, sizeof kEyeWaitSkip);
            WriteBytes(VA_EYE_WAIT + 6, kEyeWaitSkip2, sizeof kEyeWaitSkip2);
        }
        Log(ok ? "Title screen: eye opening skipped (SkipTitleEye=1)." : "Title screen: signatures do not match, SkipTitleEye not applied.");
    }
    if (GetPrivateProfileIntA("General", "SkipCredits", cfg::kSkipCredits, ini)) {
        bool ok = Matches("CreditsStory", VA_CREDITS_STORY, kCreditsStoryOrig, sizeof kCreditsStoryOrig);
        ok &= Matches("CreditsDlc", VA_CREDITS_DLC, kCreditsDlcOrig, sizeof kCreditsDlcOrig);
        if (ok) {
            WriteBytes(VA_CREDITS_STORY, kCreditsSkip, sizeof kCreditsSkip);
            WriteBytes(VA_CREDITS_DLC, kCreditsSkip, sizeof kCreditsSkip);
        }
        Log(ok ? "Credits: skipped (SkipCredits=1)." : "Credits: signatures do not match, SkipCredits not applied.");
    }
}
