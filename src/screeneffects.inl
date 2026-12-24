// Switches for screen effects of the game ([Display]). RESEARCH section 55. 1 = as in the game.

// Film grain: the last full-screen pass (0x00A20B10) uses the shader FilterShaderGatherNoise, or FilterShaderGather when the player
// asks for it. Both do the same colours, bloom and brightness; only the first multiplies the picture by the noise texture.
static const uintptr_t VA_GRAIN_SHADER = 0x00A20C59;                                    // MOV ESI, shader object
static const uintptr_t VA_SHADER_GRAIN = 0x01EDCEA8, VA_SHADER_PLAIN = 0x01EDCE10;

static void InstallFilmGrain(const char* ini)
{
    if (GetPrivateProfileIntA("Display", "FilmGrain", cfg::kFilmGrain, ini)) return;
    uint8_t bytes[5] = { 0xBE };
    uint32_t a = uint32_t(VA_SHADER_GRAIN + g_delta);
    memcpy(bytes + 1, &a, 4);
    if (!Matches("FilmGrain", VA_GRAIN_SHADER, bytes, sizeof bytes)) return;
    a = uint32_t(VA_SHADER_PLAIN + g_delta);
    memcpy(bytes + 1, &a, 4);
    WriteBytes(VA_GRAIN_SHADER, bytes, sizeof bytes);
    Log("Film grain: off (FilmGrain=0).");
}

// The red picture edges of Ripper Mode and the blue frame of Blade Mode are full-screen entries of two particle effects. 0x00F12490
// creates the entries of an effect and already leaves out those that are switched off in the data; ours are left out the same way.
//  - Ripper Mode: package 0x10010, effect 100. Its other entries are the sparks and fire on Raiden's body and stay.
//  - Blade Mode: package 0, effects 0 (also in Ripper Mode and in timed slow motion) and 2.
static const uintptr_t VA_EFFECT_ENTRY = 0x00F12586, VA_EFFECT_ENTRY_ON = 0x00F12593, VA_EFFECT_ENTRY_SKIP = 0x00F12894;
static const uint8_t kEffectEntryOrig[] = { 0xF7, 0x43, 0x04, 0x00, 0x00, 0x00, 0x20, 0x0F, 0x85, 0x01, 0x03, 0x00, 0x00 };
extern "C" { uintptr_t g_effectEntryOn = 0, g_effectEntrySkip = 0; }
static bool g_hideRipperGlow = false, g_hideBladeGlow = false;

extern "C" int __cdecl SkipEffectEntry(const uint8_t* emitter, const uint8_t* part)     // may run on several threads
{
    if (*reinterpret_cast<const uint32_t*>(part + 4) & 0x20000000) return 1;            // the game's own test
    if (*reinterpret_cast<const int16_t*>(part + 0x0E) != -3) return 0;                 // not a full-screen entry
    const uint32_t package = *reinterpret_cast<const uint32_t*>(emitter + 0x60), effect = *reinterpret_cast<const uint32_t*>(emitter + 0x68);
    const bool red = package == 0x10010 && effect == 100, blue = package == 0 && (effect == 0 || effect == 2);
    if (!(red && g_hideRipperGlow) && !(blue && g_hideBladeGlow)) return 0;
    static volatile LONG logged[2] = {};
    if (!InterlockedExchange(&logged[red ? 0 : 1], 1)) Log("Screen effects: %s left out.", red ? "red edges of Ripper Mode" : "blue frame of Blade Mode");
    return 1;
}

extern "C" __declspec(naked) void EffectEntryHook()     // EBX = entry data, ESI = emitter; EAX, ECX, EDX are loaded again on both paths
{
    __asm {
        push  ebx
        push  esi
        call  SkipEffectEntry
        add   esp, 8
        test  eax, eax
        jne   skip
        jmp   dword ptr [g_effectEntryOn]
    skip:
        jmp   dword ptr [g_effectEntrySkip]
    }
}

static void InstallScreenEffects(const char* ini)
{
    InstallFilmGrain(ini);
    g_hideRipperGlow = !GetPrivateProfileIntA("Display", "RipperGlow", cfg::kRipperGlow, ini);
    g_hideBladeGlow = !GetPrivateProfileIntA("Display", "BladeModeGlow", cfg::kBladeModeGlow, ini);
    if (!g_hideRipperGlow && !g_hideBladeGlow) return;
    if (!Matches("EffectEntry", VA_EFFECT_ENTRY, kEffectEntryOrig, sizeof kEffectEntryOrig)) return;
    g_effectEntryOn = VA_EFFECT_ENTRY_ON + g_delta;
    g_effectEntrySkip = VA_EFFECT_ENTRY_SKIP + g_delta;
    WriteJmp(VA_EFFECT_ENTRY, &EffectEntryHook, sizeof kEffectEntryOrig);
    Log("Screen effects: Ripper Mode glow %s, Blade Mode glow %s.", g_hideRipperGlow ? "off" : "on", g_hideBladeGlow ? "off" : "on");
}
