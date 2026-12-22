// Blade Mode slow-motion ramps of the world and the player (0x00BC285A, 0x00BC287C). See docs/RESEARCH.md sections 13 and 43.
// The game moves the value by (target - value) * [ESI+0x3430] per frame. Real time: 1 - (1 - k) ^ mult instead of k.
extern "C" float __cdecl SlowRamp(float k)
{
    const float m = *reinterpret_cast<const float*>(g_multPtr);
    return (m > 0.0f && k > 0.0f && k < 1.0f) ? 1.0f - powf(1.0f - k, m) : k;
}
#define HFB_SLOW_RAMP(name, resume) \
    extern "C" __declspec(naked) void name() { __asm { \
        __asm push eax \
        __asm push ecx \
        __asm push edx \
        __asm push dword ptr [esi + 0x3430] \
        __asm call SlowRamp \
        __asm add  esp, 4 \
        __asm fmulp st(1), st \
        __asm pop  edx \
        __asm pop  ecx \
        __asm pop  eax \
        __asm jmp  dword ptr [resume] } }
HFB_SLOW_RAMP(LerpWorldHook, g_lerpWorldResume)
HFB_SLOW_RAMP(LerpPlayerHook, g_lerpPlayerResume)
