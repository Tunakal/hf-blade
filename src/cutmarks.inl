// Blue "cut here" layers on kept pieces and bodies. See docs/RESEARCH.md section 14c.
// When an enemy's armour breaks, the game shows extra mesh layers named "..._EFD.._DEC" (one per limb, material
// cnm21) that draw the blue stripes meaning "you can cut this". Cut pieces and dead bodies inherit them. The original
// game deletes those soon after; kept ones would stay blue. Living enemies and Blade Mode itself are left alone.

static volatile bool g_worldSlow = false;   // the world runs slowed down (Blade Mode); set in PhysStepHook
static uint32_t      g_markFrame = 0;

// Object +0x320: mesh table, 0x70 bytes each (+0x38 flags, bit 0 = shown; +0x60 -> +0x40 name); +0x324: count.
// The game's own piece update hides the "_DEB0" meshes the same way (0x5ddd61).
static void HideCutMarks(uint8_t* obj)
{
    uint8_t* mesh = *reinterpret_cast<uint8_t**>(obj + 0x320);
    const int n = *reinterpret_cast<const int16_t*>(obj + 0x324);
    if (!mesh || n <= 0 || n > 512) return;
    for (int i = 0; i < n; ++i, mesh += 0x70) {
        uint32_t& flags = *reinterpret_cast<uint32_t*>(mesh + 0x38);
        if (!(flags & 1)) continue;
        const uint8_t* info = *reinterpret_cast<uint8_t* const*>(mesh + 0x60);
        const char* name = info ? *reinterpret_cast<const char* const*>(info + 0x40) : nullptr;
        if (name && strstr(name, "_EFD")) flags &= ~1u;
    }
}

// From a kept piece's own update; each piece looks every 16 frames.
static void PieceCutMarks(uint8_t* piece)
{
    if (!g_worldSlow && ((g_markFrame + (reinterpret_cast<uintptr_t>(piece) >> 5)) & 15) == 0) HideCutMarks(piece);
}

// Bodies: the body models (BehaviorEmBody) are separate objects that share the enemy's debris group (+0x83C). A group is
// done with when it has kept bodies (Em0010 +0x6BC = 1) and no living one. Entity table: {handle, entity}; entity +0x48.
static const uintptr_t VA_ENTITY_COUNT = 0x01BE9A60, VA_ENTITY_TABLE = 0x01BE9A70;
static const uintptr_t VA_EMBODY_VTABLE = 0x0166774C, VA_EM0010_VTABLE = 0x01675E54;

static void BodyCutMarks()   // once per frame, main thread
{
    if ((++g_markFrame & 15) != 0 || g_worldSlow) return;
    uint32_t dead[32], alive[128];
    int nDead = 0, nAlive = 0;
    const auto has = [](const uint32_t* a, int n, uint32_t v) { for (int i = 0; i < n; ++i) if (a[i] == v) return true; return false; };
    __try {
        const uint32_t count = *At<uint32_t>(VA_ENTITY_COUNT);
        uint8_t** table = *At<uint8_t**>(VA_ENTITY_TABLE);
        if (!table || count > 0x10000) return;
        for (int pass = 0; pass < 2; ++pass) {
            const uintptr_t want = (pass == 0 ? VA_EM0010_VTABLE : VA_EMBODY_VTABLE) + g_delta;
            for (uint32_t i = 0; i < count; ++i) {
                uint8_t* ent = table[i * 2 + 1];
                uint8_t* obj = ent ? *reinterpret_cast<uint8_t**>(ent + 0x48) : nullptr;
                if (!obj || *reinterpret_cast<uintptr_t*>(obj) != want) continue;
                const uint32_t group = *reinterpret_cast<uint32_t*>(obj + 0x83C);
                if (group == 0 || group == 0xFFFFFFFFu) continue;
                if (pass == 1) { if (has(dead, nDead, group) && !has(alive, nAlive, group)) HideCutMarks(obj); }
                else if (*reinterpret_cast<int32_t*>(obj + 0x6BC) != 0) { if (nDead < (int)_countof(dead)) dead[nDead++] = group; }
                else if (nAlive < (int)_countof(alive)) alive[nAlive++] = group;
                else return;   // too many to be sure
            }
            if (nDead == 0) return;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
