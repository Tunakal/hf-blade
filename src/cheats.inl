// ---------------------------------------------------------------------------
// Cheats ([Cheats] in hfblade.ini). See docs/RESEARCH.md section 22.
// Included into dllmain.cpp after the patching helpers; uses Log/At/WriteJmp/Matches/g_delta/g_ini.
//
//  - Infinite health: the player's HP [pl+0x870] is set to its maximum every frame. The maximum comes
//    from the game's own getter 0xb7c980 (thiscall), the one the Repair Unit uses (0xb877b0).
//    The game decides death inside the hit (0xc04e2c), before that refill, so one hit bigger than the
//    whole health killed. While the cheat is on, 0xb87840 (the only code that takes damage off the
//    player's HP) leaves at least 1 HP. Scripted kills (damage 30000) and always-deadly hits such as
//    the bottom of a pit (bit 4 at hit+0x8C: HP = -1) still kill.
//  - No damage: the hit code of Raiden, Sam and Blade Wolf first tries the parry, then asks 0xa8ef10 whether
//    the player is invincible right now. With the cheat on the answer is yes, so hits pass as they do
//    in the game's own invincible moments (parrying works, always-deadly hits still kill). Damage from
//    other places (throws) is taken off as 0.
//  - Infinite fuel cells: every cell (24-byte entries at [pl+0x3820], count [pl+0x3828], value +4,
//    max +0xC, +0x14 != 0 = unusable) is set to its maximum every frame. In the single-bar mode
//    (bit 31 of 0x1bea090) the bar is [pl+0x3830] with max [pl+0x3834].
//  - Infinite Repair Units / Electrolyte packs: the item consume function 0x94d8d0 (DEC [ECX+0x54])
//    skips these two items (item id at +0x10: 0x23a6f56d = Repair Unit, 0x0d92bb0f = Electrolyte).
//  All of them are gated by flags read live from the ini (checked about once a second), so turning a
//  cheat off in the launcher takes it out of the running game: nothing is written any more and items
//  are used up again. Nothing is saved by the mod; the game only saves what it already holds.
// ---------------------------------------------------------------------------
static const uintptr_t VA_CH_PLAYER    = 0x01DC14C8;   // player object pointer
static const uintptr_t VA_CH_GAMEFLAGS = 0x01BEA090;   // bit 31: single-bar mode
static const uintptr_t VA_CH_MAXHP     = 0x00B7C980;   // int __thiscall maxHp(player, int unused): RET 4
static const uintptr_t VA_CH_CONSUME   = 0x0094D8D0;   // item consume: DEC [ECX+0x54]; MOV EAX,[ECX+0x54]
static const uintptr_t VA_CH_HIT       = 0x00B87840;   // void __thiscall takeDamage(player, int damage): CMP [ECX+0x3828],0
static const uint8_t   kChHitOrig[]    = { 0x83, 0xB9, 0x28, 0x38, 0x00, 0x00, 0x00 };
static const struct { uintptr_t va; uint8_t orig[5]; } kChInvSites[] = {   // CALL 0xa8ef10 (ECX = player)
    { 0x00C044AA, { 0xE8, 0x61, 0xAA, 0xE8, 0xFF } },   // Raiden (Pl0000)
    { 0x00893C2A, { 0xE8, 0xE1, 0xB2, 0x1F, 0x00 } },   // Sam (Pl1400)
    { 0x008C7E95, { 0xE8, 0x76, 0x70, 0x1C, 0x00 } },   // Blade Wolf (Pl1500)
};
static const uintptr_t VA_CH_INVTIME  = 0x8D8;        // float at player+0x8D8: invincible while above 0
static const uint8_t   kChMaxHpOrig[]  = { 0x56, 0x57, 0x8B, 0xF1 };
static const uint8_t   kChConsumeOrig[] = { 0xFF, 0x49, 0x54, 0x8B, 0x41, 0x54 };
typedef int (__thiscall* MaxHpFn)(void*, int);   // the game calls it with 0 (0xb877b0)
static MaxHpFn g_chMaxHp = nullptr;
static int     g_chHealth = 0, g_chFuel = 0, g_chReady = 0;
static FILETIME g_chIniTime = {};

extern "C" {
    volatile LONG g_chItems = 0;
    uintptr_t g_chConsumeCont = 0;
    volatile LONG g_chNoKill = 0;      // infinite health is on
    volatile LONG g_chNoDamage = 0;    // no damage is on
    uintptr_t g_chHitCont = 0;
    uint8_t** g_chPlayer = nullptr;    // where the game keeps the player pointer
}

// In place of 0xa8ef10 in the three hit handlers: is the player invincible right now?
static int __fastcall CheatInvincible(uint8_t* pl)
{
    if (g_chNoDamage && pl == *g_chPlayer) return 1;
    return *reinterpret_cast<float*>(pl + VA_CH_INVTIME) > 0.0f;
}

// Entry detour of 0xb87840 (thiscall, ECX = player, [ESP+4] = damage after armour, RET 4). Its only caller is
// 0xb94640, which has pushed ESI before the call: [ESP+0x10] is that function's own argument, the damage before armour.
extern "C" __declspec(naked) void CheatHitHook()
{
    __asm {
        cmp   dword ptr [g_chNoKill], 0
        jne   on
        cmp   dword ptr [g_chNoDamage], 0
        je    orig
    on:
        cmp   dword ptr [esp + 0x10], 0x7530       // scripted kill (0xb7ce20, 0xb7ce60)
        je    orig
        push  eax
        mov   eax, dword ptr [g_chPlayer]
        cmp   dword ptr [eax], ecx
        jne   done
        xor   eax, eax
        cmp   dword ptr [g_chNoDamage], 0
        jne   take                                 // takes nothing
        mov   eax, dword ptr [ecx + 0x870]
        dec   eax                                  // the most this hit may take
        js    done                                 // already at 0
        cmp   dword ptr [esp + 8], eax
        jle   done
    take:
        mov   dword ptr [esp + 8], eax
    done:
        pop   eax
    orig:
        cmp   dword ptr [ecx + 0x3828], 0          // the replaced instruction; the game's JE follows
        jmp   dword ptr [g_chHitCont]
    }
}

// Entry detour of the item consume function (thiscall, ECX = item, plain RET).
extern "C" __declspec(naked) void CheatConsumeHook()
{
    __asm {
        cmp   dword ptr [g_chItems], 0
        je    orig
        cmp   dword ptr [ecx + 0x10], 0x23A6F56D   // Repair Unit
        je    keep
        cmp   dword ptr [ecx + 0x10], 0x0D92BB0F   // Electrolyte pack
        je    keep
    orig:
        dec   dword ptr [ecx + 0x54]
        mov   eax, dword ptr [ecx + 0x54]
        jmp   dword ptr [g_chConsumeCont]
    keep:
        mov   eax, dword ptr [ecx + 0x54]
        ret
    }
}

static void CheatReadIni(bool log)
{
    const int health = GetPrivateProfileIntA("Cheats", "InfiniteHealth", 0, g_ini);
    const int nodamage = GetPrivateProfileIntA("Cheats", "NoDamage", 0, g_ini);
    const int fuel = GetPrivateProfileIntA("Cheats", "InfiniteFuelCells", 0, g_ini);
    const int items = GetPrivateProfileIntA("Cheats", "InfiniteRepairItems", 0, g_ini);
    if (log || health != g_chHealth || (nodamage != 0) != (g_chNoDamage != 0) || fuel != g_chFuel || items != (int)g_chItems)
        Log("Cheats: health %s, no damage %s, fuel cells %s, repair items %s.", health ? "on" : "off", nodamage ? "on" : "off", fuel ? "on" : "off", items ? "on" : "off");
    g_chHealth = health;
    g_chNoKill = health != 0;
    g_chNoDamage = nodamage != 0;
    g_chFuel = fuel;
    g_chItems = g_chReady ? items : 0;
}

// Once per frame from LimiterHook (main thread).
static void CheatTick()
{
    if (!g_chReady) return;
    static DWORD lastCheck = 0;
    const DWORD now = GetTickCount();
    if (now - lastCheck > 1000) {   // the launcher may have changed the ini while the game runs
        lastCheck = now;
        WIN32_FILE_ATTRIBUTE_DATA fa;
        if (GetFileAttributesExA(g_ini, GetFileExInfoStandard, &fa) && CompareFileTime(&fa.ftLastWriteTime, &g_chIniTime) != 0) {
            g_chIniTime = fa.ftLastWriteTime;
            CheatReadIni(false);
            ShakeReadIni(false);
        }
    }
    if (!g_chHealth && !g_chFuel) return;
    uint8_t* pl = *At<uint8_t*>(VA_CH_PLAYER);
    if (!pl || *reinterpret_cast<int*>(pl + 0x4E4) != 0) return;   // no player, or dying
    if (g_chHealth) {
        const int maxHp = g_chMaxHp(pl, 0);
        int& hp = *reinterpret_cast<int*>(pl + 0x870);
        if (maxHp > 0 && hp < maxHp) hp = maxHp;   // also when a hit took it to 0 this frame
    }
    if (g_chFuel) {
        if (*At<uint32_t>(VA_CH_GAMEFLAGS) & 0x80000000u) {
            float* bar = reinterpret_cast<float*>(pl + 0x3830);
            if (bar[1] > 0 && bar[0] < bar[1]) bar[0] = bar[1];
        } else {
            uint8_t* cells = *reinterpret_cast<uint8_t**>(pl + 0x3820);
            const int n = *reinterpret_cast<int*>(pl + 0x3828);
            if (cells && n > 0 && n <= 16)
                for (int i = 0; i < n; ++i) {
                    uint8_t* c = cells + i * 0x18;
                    float& v = *reinterpret_cast<float*>(c + 4);
                    const float m = *reinterpret_cast<float*>(c + 0xC);
                    if (*reinterpret_cast<int*>(c + 0x14) == 0 && m > 0 && v < m) v = m;
                }
        }
    }
}

static void InstallCheats()
{
    if (!Matches("ChMaxHp", VA_CH_MAXHP, kChMaxHpOrig, sizeof kChMaxHpOrig) ||
        !Matches("ChConsume", VA_CH_CONSUME, kChConsumeOrig, sizeof kChConsumeOrig)) {
        Log("Cheats: signatures do not match. Not available.");
        return;
    }
    g_chMaxHp = reinterpret_cast<MaxHpFn>(VA_CH_MAXHP + g_delta);
    g_chConsumeCont = VA_CH_CONSUME + g_delta + sizeof kChConsumeOrig;
    WriteJmp(VA_CH_CONSUME, &CheatConsumeHook, sizeof kChConsumeOrig);
    if (Matches("ChHit", VA_CH_HIT, kChHitOrig, sizeof kChHitOrig)) {
        g_chPlayer = At<uint8_t*>(VA_CH_PLAYER);
        g_chHitCont = VA_CH_HIT + g_delta + sizeof kChHitOrig;
        WriteJmp(VA_CH_HIT, &CheatHitHook, sizeof kChHitOrig);
        for (const auto& s : kChInvSites)
            if (Matches("ChInvincible", s.va, s.orig, sizeof s.orig)) WriteCall(s.va, &CheatInvincible, sizeof s.orig);
            else Log("Cheats: hit code 0x%08X does not match. With no damage, hits there still push the player.", (unsigned)s.va);
    } else Log("Cheats: the damage function does not match. Very strong hits still kill with infinite health, and NoDamage does nothing.");
    g_chReady = 1;
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (GetFileAttributesExA(g_ini, GetFileExInfoStandard, &fa)) g_chIniTime = fa.ftLastWriteTime;
    CheatReadIni(true);
}
