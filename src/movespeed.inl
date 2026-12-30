// Moves that were too slow or too fast above 60 fps. RESEARCH sections 52 and 56 to 59.
// Too slow: a way that already belongs to one frame (root motion, new place - old place) is kept as a speed and scaled by time again.
// Too fast: a speed that is added once per rendered frame. 60 fps, F9 and the game's own 30 fps mode keep the game's values.
enum MoveFactor : uint8_t { kInv, kInv2, kMult, kKeep70, kKeep88, kKeep92, kKeep96, kMoveFactors };
static float g_moveFactor[kMoveFactors] = { 1, 1, 1, 1, 1, 1, 1 };

// Every site is one x87 instruction of 6 bytes: op, modrm, 32-bit offset. It becomes a CALL to a stub of its own.
// kMoveBefore: ST0 *= factor, then the instruction. kMoveAfter: the other way round. kMoveKeep: FST with the factor, ST0 stays as it was.
// kMoveAdd: ST0 += field * factor. kMoveSub: ST0 -= field * factor.
enum MoveHow : uint8_t { kMoveBefore, kMoveAfter, kMoveKeep, kMoveAdd, kMoveSub };
struct MoveSite { uintptr_t va; uint8_t op, modrm; uint16_t offset; MoveHow how; MoveFactor factor; };
static const MoveSite MOVE_SITES[] = {
    // Blade Wolf's running jump: length of this frame's root motion, kept as a speed
    { 0x008AC6D3, 0xD9, 0x9E, 0x5454, kMoveBefore, kInv }, { 0x008AC76E, 0xD9, 0x9E, 0x5454, kMoveBefore, kInv },
    // em0220 and its copies following a path: root motion * step
    { 0x00572551, 0xD8, 0x8E, 0x0910, kMoveAfter, kInv }, { 0x00572601, 0xD8, 0x8E, 0x0910, kMoveAfter, kInv },
    { 0x00572739, 0xD8, 0x8E, 0x0910, kMoveAfter, kInv }, { 0x00572921, 0xD8, 0x8E, 0x0910, kMoveAfter, kInv },
    { 0x005729CB, 0xD8, 0x8E, 0x0910, kMoveAfter, kInv }, { 0x00574C27, 0xD8, 0x8E, 0x0910, kMoveAfter, kInv },
    { 0x00702587, 0xD8, 0x8E, 0x0910, kMoveAfter, kInv }, { 0x00839587, 0xD8, 0x8E, 0x0910, kMoveAfter, kInv },
    // em0040 and copies released in the air: root motion as a velocity (x and z)
    { 0x00B13580, 0xD9, 0x9E, 0x0890, kMoveBefore, kInv }, { 0x00B13595, 0xD9, 0x9E, 0x0898, kMoveBefore, kInv },
    { 0x00B26127, 0xD9, 0x9E, 0x0890, kMoveBefore, kInv }, { 0x00B2613C, 0xD9, 0x9E, 0x0898, kMoveBefore, kInv },
    { 0x007620F0, 0xD9, 0x9E, 0x0890, kMoveBefore, kInv }, { 0x00762105, 0xD9, 0x9E, 0x0898, kMoveBefore, kInv },
    { 0x00774497, 0xD9, 0x9E, 0x0890, kMoveBefore, kInv }, { 0x007744AC, 0xD9, 0x9E, 0x0898, kMoveBefore, kInv },
    { 0x0066AE70, 0xD9, 0x9E, 0x0890, kMoveBefore, kInv }, { 0x0066AE85, 0xD9, 0x9E, 0x0898, kMoveBefore, kInv },
    { 0x00679B97, 0xD9, 0x9E, 0x0890, kMoveBefore, kInv }, { 0x00679BAC, 0xD9, 0x9E, 0x0898, kMoveBefore, kInv },
    // GEKKO leaving a jump path: new place - old place as a velocity
    { 0x00B71FD0, 0xD9, 0x9E, 0x0890, kMoveBefore, kInv }, { 0x00B71FD8, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    { 0x00B71FDE, 0xD9, 0x9E, 0x0898, kMoveBefore, kInv }, { 0x00659FA0, 0xD9, 0x9E, 0x0890, kMoveBefore, kInv },
    { 0x00659FA8, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv }, { 0x00659FAE, 0xD9, 0x9E, 0x0898, kMoveBefore, kInv },
    { 0x0074EAE0, 0xD9, 0x9E, 0x0890, kMoveBefore, kInv }, { 0x0074EAE8, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    { 0x0074EAEE, 0xD9, 0x9E, 0x0898, kMoveBefore, kInv },
    // end of a flight path: new height - old height as a velocity
    { 0x0055F859, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv }, { 0x00564B66, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    { 0x00569320, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv }, { 0x0056A109, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    { 0x006EEB3B, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv }, { 0x006F7834, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    { 0x00824E49, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv }, { 0x0082A346, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    { 0x0082EA30, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv }, { 0x0082F819, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    { 0x0065E7AC, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv }, { 0x00668386, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    { 0x00752DEC, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv }, { 0x0075F7A6, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    { 0x00B03E6C, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv }, { 0x00B10C36, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    { 0x00693B7A, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv }, { 0x004CA587, 0xD9, 0x9E, 0x0920, kMoveBefore, kInv },
    { 0x00561642, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv }, { 0x006F11B2, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    { 0x00826D69, 0xD9, 0x9E, 0x0894, kMoveBefore, kInv },
    // the same, but the game goes on with the way of this frame
    { 0x00B24F62, 0xD9, 0x96, 0x0894, kMoveKeep, kInv }, { 0x00678924, 0xD9, 0x96, 0x0894, kMoveKeep, kInv }, { 0x007732D0, 0xD9, 0x96, 0x0894, kMoveKeep, kInv },
    // aim in front of the player: his way in this frame * step
    { 0x005624E5, 0xD9, 0x87, 0x0910, kMoveAfter, kInv2 }, { 0x006F21D5, 0xD9, 0x87, 0x0910, kMoveAfter, kInv2 },
    { 0x00827CE5, 0xD9, 0x87, 0x0910, kMoveAfter, kInv2 },
    // the same as a time: way * ticks / (multiplier / step)
    { 0x00B24B41, 0xD8, 0xB0, 0x0910, kMoveAfter, kMult },
    // Raiden thrown: velocity added once per frame
    { 0x00BC6387, 0xD9, 0x86, 0x0890, kMoveAfter, kMult }, { 0x00BC6393, 0xD9, 0x86, 0x0894, kMoveAfter, kMult },
    { 0x00BC639F, 0xD9, 0x86, 0x0898, kMoveAfter, kMult }, { 0x00BC6627, 0xD9, 0x86, 0x0890, kMoveAfter, kMult },
    { 0x00BC6633, 0xD9, 0x86, 0x0894, kMoveAfter, kMult }, { 0x00BC663F, 0xD9, 0x86, 0x0898, kMoveAfter, kMult },
    // projectiles of kinds 0x2D to 0x32 (drag and gravity have the step, the way did not)
    { 0x00AE77C7, 0xD9, 0x86, 0x10B0, kMoveAfter, kMult }, { 0x00AE77D3, 0xD9, 0x86, 0x10B4, kMoveAfter, kMult },
    { 0x00AE77DF, 0xD9, 0x86, 0x10B8, kMoveAfter, kMult }, { 0x00AE7DE8, 0xD8, 0x86, 0x10B0, kMoveAdd, kMult },
    { 0x00AE7DF4, 0xD8, 0x86, 0x10B4, kMoveAdd, kMult }, { 0x00AE7DFD, 0xD9, 0x86, 0x10B8, kMoveAfter, kMult },
    // projectiles: their own acceleration, added to the speed once per frame (the way and the drag beside it have the step)
    { 0x00AD24A3, 0xD9, 0x86, 0x0B94, kMoveAfter, kMult }, { 0x00AD3F43, 0xD9, 0x86, 0x0B94, kMoveAfter, kMult }, { 0x00AD689C, 0xD9, 0x86, 0x0B94, kMoveAfter, kMult },
    // "hardly moved": the way of this frame against a limit per 60 Hz frame (Monsoon, em0070 and copies)
    { 0x0051C4DA, 0xD9, 0x86, 0x1488, kMoveAfter, kMult }, { 0x004695FA, 0xD9, 0x86, 0x1144, kMoveAfter, kMult },
    { 0x006A466A, 0xD9, 0x86, 0x1224, kMoveAfter, kMult }, { 0x0079CDAA, 0xD9, 0x86, 0x1214, kMoveAfter, kMult },
    // seagulls: way and turn per frame (how long they fly straight has the step)
    { 0x00B78408, 0xD9, 0x86, 0x0B4C, kMoveAfter, kMult }, { 0x00B7849F, 0xD8, 0xA1, 0x0B50, kMoveSub, kMult }, { 0x00B784BA, 0xD9, 0x81, 0x0B50, kMoveAfter, kMult },
    // Blade Mode pose of Raiden, Sam and Blade Wolf: 5 frames before it fades out
    { 0x00BE262F, 0xD8, 0xAF, 0x0084, kMoveBefore, kMult }, { 0x00895F8E, 0xD8, 0xAE, 0x0084, kMoveBefore, kMult }, { 0x008CB0AE, 0xD8, 0xAE, 0x0084, kMoveBefore, kMult },
    // DLC character: slide that keeps 0.96 per frame
    { 0x0087FDD9, 0xD9, 0x86, 0x0920, kMoveAfter, kKeep96 },
    // Raiden steering the slider: its turn
    { 0x005919BF, 0xD8, 0x8E, 0x092C, kMoveAfter, kMult },
    // Monsoon: up and down, 0.92 kept per frame
    { 0x0054038D, 0xD9, 0x86, 0x0928, kMoveAfter, kKeep92 },
    // Monsoon: end of a dash, 0.88 kept per frame
    { 0x00540907, 0xD8, 0x86, 0x15B0, kMoveAdd, kKeep88 }, { 0x00540913, 0xD8, 0x86, 0x15B4, kMoveAdd, kKeep88 },
    // ... z
    { 0x0054091C, 0xD9, 0x86, 0x15B8, kMoveAfter, kKeep88 },
    // em0220 and copies flying back
    { 0x0056651F, 0xD9, 0x86, 0x0960, kMoveAfter, kMult }, { 0x0056652B, 0xD9, 0x86, 0x0964, kMoveAfter, kMult },
    { 0x00566537, 0xD9, 0x86, 0x0968, kMoveAfter, kMult }, { 0x00567F3F, 0xD9, 0x86, 0x0960, kMoveAfter, kMult },
    { 0x00567F4B, 0xD9, 0x86, 0x0964, kMoveAfter, kMult }, { 0x00567F57, 0xD9, 0x86, 0x0968, kMoveAfter, kMult },
    { 0x006F3A5F, 0xD9, 0x86, 0x0960, kMoveAfter, kMult }, { 0x006F3A6B, 0xD9, 0x86, 0x0964, kMoveAfter, kMult },
    { 0x006F3A77, 0xD9, 0x86, 0x0968, kMoveAfter, kMult }, { 0x006F56DF, 0xD9, 0x86, 0x0960, kMoveAfter, kMult },
    { 0x006F56EB, 0xD9, 0x86, 0x0964, kMoveAfter, kMult }, { 0x006F56F7, 0xD9, 0x86, 0x0968, kMoveAfter, kMult },
    { 0x0082B69F, 0xD9, 0x86, 0x0960, kMoveAfter, kMult }, { 0x0082B6AB, 0xD9, 0x86, 0x0964, kMoveAfter, kMult },
    { 0x0082B6B7, 0xD9, 0x86, 0x0968, kMoveAfter, kMult }, { 0x0082D31F, 0xD9, 0x86, 0x0960, kMoveAfter, kMult },
    { 0x0082D32B, 0xD9, 0x86, 0x0964, kMoveAfter, kMult }, { 0x0082D337, 0xD9, 0x86, 0x0968, kMoveAfter, kMult },
    // em0080 and copies pushed back, 0.7 kept per frame
    { 0x0049B2C1, 0xD9, 0x86, 0x1240, kMoveAfter, kKeep70 }, { 0x0049B2CD, 0xD9, 0x86, 0x1244, kMoveAfter, kKeep70 },
    { 0x0049B2D9, 0xD9, 0x86, 0x1248, kMoveAfter, kKeep70 }, { 0x006D692F, 0xD9, 0x86, 0x1310, kMoveAfter, kKeep70 },
    { 0x006D693B, 0xD9, 0x86, 0x1314, kMoveAfter, kKeep70 }, { 0x006D6947, 0xD9, 0x86, 0x1318, kMoveAfter, kKeep70 },
    { 0x007CA751, 0xD9, 0x86, 0x1310, kMoveAfter, kKeep70 }, { 0x007CA75D, 0xD9, 0x86, 0x1314, kMoveAfter, kKeep70 },
    { 0x007CA769, 0xD9, 0x86, 0x1318, kMoveAfter, kKeep70 },
    // em0180 turning on after a manoeuvre
    { 0x004F7BB9, 0xD8, 0x86, 0x0094, kMoveBefore, kMult }, { 0x004F8AD0, 0xD8, 0x86, 0x0094, kMoveBefore, kMult },
    { 0x004F92CC, 0xD8, 0x86, 0x0094, kMoveBefore, kMult },
    // RESEARCH 56. Slider (em0120 and copies) climbing and diving: a parameter added to the speed once per frame
    { 0x004DE48F, 0xD9, 0x86, 0x1180, kMoveAfter, kMult }, { 0x004DE5DE, 0xD9, 0x86, 0x1180, kMoveAfter, kMult },
    { 0x004DEDCB, 0xD9, 0x86, 0x1180, kMoveAfter, kMult }, { 0x004DF260, 0xD9, 0x86, 0x1180, kMoveAfter, kMult },
    { 0x004DF652, 0xD9, 0x86, 0x1180, kMoveAfter, kMult }, { 0x004DFA30, 0xD9, 0x86, 0x1180, kMoveAfter, kMult },
    { 0x004DFE2A, 0xD9, 0x86, 0x1180, kMoveAfter, kMult }, { 0x004E8D26, 0xD9, 0x86, 0x1180, kMoveAfter, kMult },
    { 0x006D9A0F, 0xD9, 0x86, 0x1250, kMoveAfter, kMult }, { 0x006D9B5E, 0xD9, 0x86, 0x1250, kMoveAfter, kMult },
    { 0x006D9D3F, 0xD9, 0x86, 0x1250, kMoveAfter, kMult }, { 0x006D9E90, 0xD9, 0x86, 0x1250, kMoveAfter, kMult },
    { 0x006DA68B, 0xD9, 0x86, 0x1250, kMoveAfter, kMult }, { 0x006DAB20, 0xD9, 0x86, 0x1250, kMoveAfter, kMult },
    { 0x006DAF12, 0xD9, 0x86, 0x1250, kMoveAfter, kMult }, { 0x006DB2F0, 0xD9, 0x86, 0x1250, kMoveAfter, kMult },
    { 0x006DB6EA, 0xD9, 0x86, 0x1250, kMoveAfter, kMult }, { 0x006E60B6, 0xD9, 0x86, 0x1250, kMoveAfter, kMult },
    { 0x007E085F, 0xD9, 0x86, 0x1250, kMoveAfter, kMult }, { 0x007E09AE, 0xD9, 0x86, 0x1250, kMoveAfter, kMult },
    { 0x007E119B, 0xD9, 0x86, 0x1250, kMoveAfter, kMult }, { 0x007E1630, 0xD9, 0x86, 0x1250, kMoveAfter, kMult },
    { 0x007E1A22, 0xD9, 0x86, 0x1250, kMoveAfter, kMult }, { 0x007E1E00, 0xD9, 0x86, 0x1250, kMoveAfter, kMult },
    { 0x007E220A, 0xD9, 0x86, 0x1250, kMoveAfter, kMult }, { 0x007EBA26, 0xD9, 0x86, 0x1250, kMoveAfter, kMult },
    // ... its attack from the air: speeding up and braking
    { 0x004E61C0, 0xD9, 0x83, 0x1190, kMoveAfter, kMult }, { 0x004E62F4, 0xD8, 0xA3, 0x1198, kMoveSub, kMult },
    { 0x004E63CA, 0xD8, 0xA3, 0x119C, kMoveSub, kMult },
    { 0x004E67FA, 0xD9, 0x83, 0x11B4, kMoveAfter, kMult }, { 0x004E692D, 0xD8, 0xA3, 0x11BC, kMoveSub, kMult },
    { 0x004E6A03, 0xD8, 0xA3, 0x11C0, kMoveSub, kMult },
    { 0x006E33F0, 0xD9, 0x83, 0x1260, kMoveAfter, kMult }, { 0x006E3524, 0xD8, 0xA3, 0x1268, kMoveSub, kMult },
    { 0x006E35FA, 0xD8, 0xA3, 0x126C, kMoveSub, kMult },
    { 0x006E3A2A, 0xD9, 0x83, 0x1284, kMoveAfter, kMult }, { 0x006E3B5D, 0xD8, 0xA3, 0x128C, kMoveSub, kMult },
    { 0x006E3C33, 0xD8, 0xA3, 0x1290, kMoveSub, kMult },
    { 0x007E8E80, 0xD9, 0x83, 0x1260, kMoveAfter, kMult }, { 0x007E8FB4, 0xD8, 0xA3, 0x1268, kMoveSub, kMult },
    { 0x007E908A, 0xD8, 0xA3, 0x126C, kMoveSub, kMult },
    { 0x007E94BA, 0xD9, 0x83, 0x1284, kMoveAfter, kMult }, { 0x007E95ED, 0xD8, 0xA3, 0x128C, kMoveSub, kMult },
    { 0x007E96C3, 0xD8, 0xA3, 0x1290, kMoveSub, kMult },
    // em0100 and copy: the same
    { 0x004AD128, 0xD9, 0x86, 0x0928, kMoveAfter, kMult }, { 0x004AD49A, 0xD9, 0x86, 0x0928, kMoveAfter, kMult },
    { 0x007D68D8, 0xD9, 0x86, 0x0928, kMoveAfter, kMult }, { 0x007D6C4A, 0xD9, 0x86, 0x0928, kMoveAfter, kMult },
    { 0x004AD629, 0xD8, 0xA6, 0x0928, kMoveSub, kMult }, { 0x007D6DD9, 0xD8, 0xA6, 0x0928, kMoveSub, kMult },
    // DLC character: a gauge filled by a value per 60 Hz frame
    { 0x008C69A8, 0xD9, 0x86, 0x55B8, kMoveAfter, kMult },
    // RESEARCH 57. Slider along a path and sideways: a parameter is the way of one frame
    { 0x004E569D, 0xD9, 0x86, 0x10B4, kMoveAfter, kMult }, { 0x006DCCDE, 0xD9, 0x86, 0x1184, kMoveAfter, kMult },
    { 0x006E289D, 0xD9, 0x86, 0x1184, kMoveAfter, kMult }, { 0x007E378E, 0xD9, 0x86, 0x1184, kMoveAfter, kMult },
    { 0x007E833D, 0xD9, 0x86, 0x1184, kMoveAfter, kMult }, { 0x004E468D, 0xD9, 0x86, 0x10B4, kMoveAfter, kMult },
    { 0x006E17FD, 0xD9, 0x86, 0x1184, kMoveAfter, kMult }, { 0x007E731D, 0xD9, 0x86, 0x1184, kMoveAfter, kMult },
    // playable Sam: slide that keeps 0.96 per frame (the other three moves: VA_SAM_SLIDE)
    { 0x0087B656, 0xD9, 0x86, 0x0920, kMoveAfter, kKeep96 },
    // a bullet that falls: its gravity has the step already
    { 0x00ADA3D7, 0xD8, 0x83, 0x0920, kMoveAdd, kMult }, { 0x00ADA3E0, 0xD9, 0x83, 0x0924, kMoveAfter, kMult },
    { 0x00ADA3EC, 0xD9, 0x83, 0x0928, kMoveAfter, kMult },
    // RESEARCH 58. Moves along a curve: "new t = advance(distance, t)", the distance is the way of one frame. Enemies on a path, 0.3 per frame
    { 0x004803D9, 0xD9, 0x86, 0x0928, kMoveAfter, kMult }, { 0x006BB9D9, 0xD9, 0x86, 0x0928, kMoveAfter, kMult },
    { 0x007B2659, 0xD9, 0x86, 0x0928, kMoveAfter, kMult },
    // ... 0.15 per frame
    { 0x00630078, 0xD9, 0x86, 0x0928, kMoveAfter, kMult }, { 0x00630160, 0xD9, 0x86, 0x0928, kMoveAfter, kMult },
    { 0x00721CB8, 0xD9, 0x86, 0x0928, kMoveAfter, kMult }, { 0x00721DA0, 0xD9, 0x86, 0x0928, kMoveAfter, kMult },
    { 0x00B439A8, 0xD9, 0x86, 0x0928, kMoveAfter, kMult }, { 0x00B43A90, 0xD9, 0x86, 0x0928, kMoveAfter, kMult },
    // ... boss Sam: 0.49 per frame, the value itself is kept for later; then a distance from 0x00418220, whose step is taken out (constant 33)
    { 0x00422C04, 0xD9, 0x86, 0x0924, kMoveBefore, kMult }, { 0x00422D2F, 0xD9, 0x86, 0x0924, kMoveBefore, kMult },
    { 0x00428A8F, 0xD9, 0x86, 0x1484, kMoveAfter, kMult }, { 0x00428C06, 0xD9, 0x86, 0x1484, kMoveAfter, kMult },
    { 0x004298B4, 0xD9, 0x86, 0x1484, kMoveAfter, kMult },
    // ... enemies running along a rail: speed, and a push after a hit that keeps 0.7 per frame
    { 0x00481B0E, 0xD9, 0x86, 0x1B84, kMoveAfter, kKeep70 }, { 0x00481B1A, 0xD8, 0x86, 0x0DF8, kMoveAdd, kMult },
    { 0x006BDF5E, 0xD9, 0x86, 0x1C54, kMoveAfter, kKeep70 }, { 0x006BDF6A, 0xD8, 0x86, 0x0EC8, kMoveAdd, kMult },
    { 0x007B3D9E, 0xD9, 0x86, 0x1C54, kMoveAfter, kKeep70 }, { 0x007B3DAA, 0xD8, 0x86, 0x0EC8, kMoveAdd, kMult },
    { 0x00481EBC, 0xD9, 0x86, 0x1B84, kMoveAfter, kKeep70 }, { 0x006BE30C, 0xD9, 0x86, 0x1C54, kMoveAfter, kKeep70 },
    { 0x007B414C, 0xD9, 0x86, 0x1C54, kMoveAfter, kKeep70 }, { 0x00482401, 0xD9, 0x86, 0x0DF8, kMoveAfter, kMult },
    { 0x0048240D, 0xD8, 0x86, 0x1B84, kMoveAdd, kKeep70 }, { 0x00491E2D, 0xD9, 0x86, 0x0DF8, kMoveAfter, kMult },
    { 0x00491E39, 0xD8, 0x86, 0x1B84, kMoveAdd, kKeep70 }, { 0x006BE851, 0xD9, 0x86, 0x0EC8, kMoveAfter, kMult },
    { 0x006BE85D, 0xD8, 0x86, 0x1C54, kMoveAdd, kKeep70 }, { 0x006CFFFD, 0xD9, 0x86, 0x0EC8, kMoveAfter, kMult },
    { 0x006D0009, 0xD8, 0x86, 0x1C54, kMoveAdd, kKeep70 }, { 0x007B4691, 0xD9, 0x86, 0x0EC8, kMoveAfter, kMult },
    { 0x007B469D, 0xD8, 0x86, 0x1C54, kMoveAdd, kKeep70 }, { 0x007C3EED, 0xD9, 0x86, 0x0EC8, kMoveAfter, kMult },
    { 0x007C3EF9, 0xD8, 0x86, 0x1C54, kMoveAdd, kKeep70 },
    // RESEARCH 59. GRAD moving along a curve: +928 = the largest change of its place in one frame while it starts, then added every frame.
    // One slow frame made the whole move too fast. Now it is the change per 60 Hz frame
    { 0x00510047, 0xD8, 0xA6, 0x092C, kMoveAfter, kInv }, { 0x00510101, 0xD9, 0x86, 0x0928, kMoveAfter, kMult },
    { 0x00801C37, 0xD8, 0xA6, 0x092C, kMoveAfter, kInv }, { 0x00801CF1, 0xD9, 0x86, 0x0928, kMoveAfter, kMult },
};
static const size_t kMoveStub = 20;

static size_t BuildMoveStub(uint8_t* p, const MoveSite& s)
{
    uint8_t* const start = p;
    const uint32_t offset = s.offset, factor = uint32_t(reinterpret_cast<uintptr_t>(&g_moveFactor[s.factor]));
    auto code = [&](uint8_t a, uint8_t b) { *p++ = a; *p++ = b; };
    auto field = [&](uint8_t op, uint8_t modrm) { code(op, modrm); memcpy(p, &offset, 4); p += 4; };
    auto scale = [&] { code(0xD8, 0x0D); memcpy(p, &factor, 4); p += 4; };   // FMUL [factor]
    switch (s.how) {
    case kMoveBefore: scale(); field(s.op, s.modrm); break;
    case kMoveAfter:  field(s.op, s.modrm); scale(); break;
    case kMoveKeep:   code(0xD9, 0xC0); scale(); field(0xD9, uint8_t(s.modrm | 0x08)); break;   // FLD ST0 ... FSTP
    case kMoveAdd:    field(0xD9, s.modrm); scale(); code(0xDE, 0xC1); break;                   // FLD ... FADDP
    case kMoveSub:    field(0xD9, uint8_t(s.modrm & 0xC7)); scale(); code(0xDE, 0xE9); break;   // FLD ... FSUBP
    }
    *p++ = 0xC3;
    return p - start;
}

// Constants: kPerFrame = a way or limit per frame (value * mult), kPerFrame2 = the square of one, kGapShare = a share of a gap per frame,
// kFrames = a number of 60 Hz frames multiplied by the way or the time of one rendered frame (value / mult).
enum MoveConstKind : uint8_t { kPerFrame, kPerFrame2, kGapShare, kFrames };
static struct MoveConst { uintptr_t constVa; float value; MoveConstKind kind; float now; } g_moveConst[] = {
    { 0x0163D2E8, 0.699999988f, kPerFrame, 0.699999988f },   // Raiden and a DLC character: way per frame
    { 0x0163DEC0, 0.349999994f, kPerFrame, 0.349999994f },   // DLC character
    { 0x0163CCE0, 0.00999999978f, kPerFrame, 0.00999999978f },   // soldiers: moved less than this in a frame = stopped
    { 0x0163B728, 0.100000001f, kGapShare, 0.100000001f },    // lean of an enemy
    { 0x0163CB1C, 0.25f, kGapShare, 0.25f },
    { 0x0163B958, 60.0f, kFrames, 60.0f },                   // 5: broken bridge: step / 60 * 60 added per button press
    { 0x0163D908, 0.0816666707f, kPerFrame, 0.0816666707f },   // 6: Raptor in its glass tank, let down
    { 0x0163B7D4, 0.200000003f, kPerFrame, 0.200000003f },   // 7: Raptor out of the tank: down by 1 in 5 frames
    { 0x0163D2D0, 0.0599999987f, kPerFrame, 0.0599999987f },   // 8: boss Sam thrown aside
    { 0x0163D2CC, 0.0299999993f, kPerFrame, 0.0299999993f },
    { 0x0163B7D4, 0.200000003f, kGapShare, 0.200000003f },   // 10: attacks that pull their target or attacker in
    { 0x0163CF84, 0.0799999982f, kGapShare, 0.0799999982f },   // 11: GRAD flying to its place, at most 0.25 per frame
    { 0x016407B0, 0.0625f, kPerFrame2, 0.0625f },
    { 0x0163DA14, 14.0f, kFrames, 14.0f },                   // 13: GRAD looks this many frames ahead for walls
    { 0x0163B618, 10.0f, kFrames, 10.0f },
    { 0x0163DBF8, -10.0f, kFrames, -10.0f },
    { 0x0164093C, -14.0f, kFrames, -14.0f },
    { 0x016481B0, 10.0f, kFrames, 10.0f },
    { 0x0163B728, 0.100000001f, kPerFrame, 0.100000001f },   // 18: Raiden's scripted jumps, height
    { 0x0163DB04, -0.0250000004f, kPerFrame, -0.0250000004f },   // 19: Raptor pushed back, its counter has the step already
    { 0x01643668, -0.0299999993f, kPerFrame, -0.0299999993f },   // 20: hovering vehicle (up: 9)
    { 0x0163CF84, 0.0799999982f, kPerFrame, 0.0799999982f },   // 21: Monsoon flying at Raiden: speed gained per frame, 0.97 kept with the step
    { 0x0163E13C, 0.00800000038f, kPerFrame, 0.00800000038f },   // 22: Monsoon hovering: way and phase
    { 0x0163DA10, 0.0174532924f, kPerFrame, 0.0174532924f },
    { 0x0163D194, 0.0500000007f, kPerFrame, 0.0500000007f },   // 24: Slider sideways; Raiden on narrow beams
    { 0x0163EEC4, -0.0500000007f, kPerFrame, -0.0500000007f },
    { 0x0163DAD0, 0.150000006f, kPerFrame, 0.150000006f },   // 26: narrow beams; stick let go this fast = quick turn
    { 0x0163BAF8, 0.300000012f, kGapShare, 0.300000012f },   // 27: only in PullHook
    { 0x0163DB54, 0.0399999991f, kGapShare, 0.0399999991f },   // 28: GRAD's turret
    { 0x0163D450, 0.0179999992f, kGapShare, 0.0179999992f },
    { 0x0163D8C4, 0.13962634f, kPerFrame, 0.13962634f },   // 30: what Monsoon throws: largest turn
    { 0x0163CB1C, 0.25f, kPerFrame, 0.25f },   // 31: Slider arriving along a curve
    { 0x0163DFA0, 0.00499999989f, kPerFrame, 0.00499999989f },   // 32: ... its roll back; rolling in has the step
    { 0x0163CF80, 0.49000001f, kFrames, 0.49000001f },   // 33: boss Sam's distance, multiplied by the step in 0x00418220
    { 0x0163F3E8, -0.150000006f, kPerFrame, -0.150000006f },   // 34: GRAD's height, largest way per frame down (up: 26, 18 and 36)
    { 0x0163CF10, -0.100000001f, kPerFrame, -0.100000001f },
    { 0x0163CFA0, 0.119999997f, kPerFrame, 0.119999997f },   // 36
    { 0x016409FC, -0.119999997f, kPerFrame, -0.119999997f },
};
static const struct { uintptr_t va; uint8_t index, op, modrm; } MOVE_CONSTS[] = {
    { 0x00B9A069, 0, 0xD9, 0x05 }, { 0x00BA808F, 0, 0xD9, 0x05 }, { 0x008AD94F, 0, 0xD9, 0x05 },
    { 0x0087F946, 1, 0xD9, 0x05 }, { 0x0087FAB4, 1, 0xD9, 0x05 },
    { 0x0062E14D, 2, 0xD9, 0x05 }, { 0x0072090D, 2, 0xD9, 0x05 }, { 0x00B425FD, 2, 0xD9, 0x05 },
    { 0x00AF2FC1, 18, 0xD9, 0x05 },   // RAY pulled towards Raiden (animation 0x98, 76 frames)
    { 0x00BB1A7E, 24, 0xD9, 0x05 },   // Raiden slipping off: forward (sideways is in timers2.inl)
    { 0x004FAF86, 3, 0xD8, 0x0D }, { 0x007EFF96, 3, 0xD8, 0x0D },
    { 0x004FB238, 4, 0xD8, 0x0D }, { 0x007F0248, 4, 0xD8, 0x0D },
    { 0x00BCBF93, 5, 0xD8, 0x0D },
    { 0x00447C51, 6, 0xD8, 0x0D }, { 0x0077E3D1, 6, 0xD8, 0x0D },
    { 0x00448023, 7, 0xD8, 0x0D }, { 0x0077E6E5, 7, 0xD8, 0x0D },
    { 0x0042A121, 8, 0xD9, 0x05 },
    { 0x0042A3CA, 9, 0xD9, 0x05 },
    { 0x0045AA97, 3, 0xD9, 0x05 }, { 0x00695FA7, 3, 0xD9, 0x05 }, { 0x0052D157, 3, 0xD9, 0x05 }, { 0x0052D3F7, 3, 0xD9, 0x05 },
    { 0x00540DA0, 3, 0xD9, 0x05 }, { 0x0058A16D, 3, 0xD9, 0x05 }, { 0x005B86CE, 3, 0xD9, 0x05 }, { 0x0064E7D6, 3, 0xD9, 0x05 },
    { 0x00741B36, 3, 0xD9, 0x05 }, { 0x008493F8, 3, 0xD9, 0x05 }, { 0x00B64006, 3, 0xD9, 0x05 },
    { 0x00527A34, 10, 0xD9, 0x05 },
    { 0x0050009B, 11, 0xD9, 0x05 }, { 0x007F48BB, 11, 0xD9, 0x05 },
    { 0x005000EF, 12, 0xD9, 0x05 }, { 0x007F490F, 12, 0xD9, 0x05 },
    { 0x00504CE2, 13, 0xD9, 0x05 }, { 0x00506B95, 13, 0xD9, 0x05 }, { 0x005101F3, 13, 0xD9, 0x05 }, { 0x007F80C2, 13, 0xD9, 0x05 },
    { 0x007F9F75, 13, 0xD9, 0x05 }, { 0x0080013D, 13, 0xD9, 0x05 }, { 0x0050D34D, 13, 0xD9, 0x05 }, { 0x00801DE3, 13, 0xD9, 0x05 },
    { 0x0050524B, 14, 0xD9, 0x05 }, { 0x005092DE, 14, 0xD9, 0x05 },
    { 0x005058B0, 15, 0xD9, 0x05 }, { 0x007F8C90, 15, 0xD9, 0x05 },
    { 0x005065BF, 16, 0xD9, 0x05 }, { 0x0050BA72, 16, 0xD9, 0x05 }, { 0x0050C01E, 16, 0xD9, 0x05 }, { 0x0050D929, 16, 0xD9, 0x05 },
    { 0x007F999F, 16, 0xD9, 0x05 }, { 0x007FE862, 16, 0xD9, 0x05 }, { 0x007FEE0E, 16, 0xD9, 0x05 }, { 0x00800719, 16, 0xD9, 0x05 },
    { 0x007F862B, 17, 0xD9, 0x05 }, { 0x007FC6AE, 17, 0xD9, 0x05 },
    // RESEARCH 57
    { 0x00BDFD6B, 18, 0xD8, 0x0D }, { 0x00BE086B, 18, 0xD8, 0x0D }, { 0x00BE0265, 18, 0xD8, 0x0D },
    { 0x00451B08, 19, 0xD9, 0x05 }, { 0x0068D388, 19, 0xD9, 0x05 }, { 0x007867A8, 19, 0xD9, 0x05 },
    { 0x005D066D, 9, 0xD9, 0x05 }, { 0x005D16BA, 9, 0xD9, 0x05 }, { 0x005D1B46, 9, 0xD9, 0x05 },
    { 0x005D06BB, 20, 0xD9, 0x05 }, { 0x005D16CF, 20, 0xD9, 0x05 }, { 0x005D1B5B, 20, 0xD9, 0x05 },
    { 0x0053FCE9, 21, 0xD9, 0x05 }, { 0x0053FD0B, 9, 0xD9, 0x05 },
    { 0x00522ABB, 22, 0xD8, 0x0D }, { 0x00522D19, 22, 0xD8, 0x0D }, { 0x00522AE6, 23, 0xD8, 0x0D }, { 0x00522D44, 23, 0xD8, 0x0D },
    { 0x004E43AF, 24, 0xD9, 0x05 }, { 0x006E151F, 24, 0xD9, 0x05 }, { 0x007E703F, 24, 0xD9, 0x05 },
    { 0x00BADC8F, 24, 0xD9, 0x05 }, { 0x00BADE62, 24, 0xD9, 0x05 }, { 0x00BAE023, 24, 0xD9, 0x05 }, { 0x00BAE1D7, 24, 0xD9, 0x05 },
    { 0x00BAE739, 24, 0xD9, 0x05 }, { 0x00BAEA01, 24, 0xD9, 0x05 }, { 0x00BAE8A6, 25, 0xD9, 0x05 }, { 0x00BAEB6A, 25, 0xD9, 0x05 },
    { 0x00BAF0D4, 26, 0xD9, 0x05 }, { 0x00BAF2A2, 26, 0xD9, 0x05 }, { 0x00BAF45C, 26, 0xD9, 0x05 }, { 0x00BAF61B, 26, 0xD9, 0x05 },
    { 0x00BDD7A7, 26, 0xD8, 0x1D },
    { 0x0046B72D, 3, 0xD9, 0x05 }, { 0x006A754D, 3, 0xD9, 0x05 }, { 0x0079EEDC, 3, 0xD9, 0x05 }, { 0x0078F4B5, 3, 0xD9, 0x05 },
    { 0x006289AE, 3, 0xD9, 0x05 }, { 0x0071AD1E, 3, 0xD9, 0x05 },
    { 0x00504593, 28, 0xD9, 0x05 }, { 0x007F7973, 28, 0xD9, 0x05 }, { 0x005045A6, 29, 0xD9, 0x05 }, { 0x007F7986, 29, 0xD9, 0x05 },
    { 0x0050FB03, 11, 0xD9, 0x05 }, { 0x008016F3, 11, 0xD9, 0x05 },
    { 0x0052E965, 30, 0xD9, 0x05 }, { 0x0052E978, 3, 0xD9, 0x05 },
    { 0x005381A3, 3, 0xD9, 0x05 }, { 0x005381E2, 3, 0xD9, 0x05 }, { 0x00538257, 3, 0xD9, 0x05 },
    // RESEARCH 58
    { 0x004E521C, 31, 0xD9, 0x05 }, { 0x006E23C0, 31, 0xD9, 0x05 }, { 0x007E7EC0, 31, 0xD9, 0x05 },
    { 0x004DB7C4, 32, 0xD8, 0x25 }, { 0x006DC898, 32, 0xD8, 0x25 }, { 0x007E33C8, 32, 0xD8, 0x25 },
    { 0x004E5323, 32, 0xD8, 0x25 }, { 0x006E24C7, 32, 0xD8, 0x25 }, { 0x007E7FC7, 32, 0xD8, 0x25 },
    { 0x00418258, 33, 0xD8, 0x0D },
    // RESEARCH 59: GRAD going up and down, the limit of its way per frame (the share of the gap has the step)
    { 0x004FD359, 26, 0xD9, 0x05 }, { 0x007F1B89, 26, 0xD9, 0x05 },
    { 0x004FD36A, 34, 0xD9, 0x05 }, { 0x007F1B9A, 34, 0xD9, 0x05 },
    { 0x004FF3C9, 18, 0xD9, 0x05 }, { 0x00507FA5, 18, 0xD9, 0x05 }, { 0x00508D7C, 18, 0xD9, 0x05 }, { 0x00509634, 18, 0xD9, 0x05 },
    { 0x0050971B, 18, 0xD9, 0x05 }, { 0x00509856, 18, 0xD9, 0x05 }, { 0x007F3BE9, 18, 0xD9, 0x05 }, { 0x007FB375, 18, 0xD9, 0x05 },
    { 0x007FC14C, 18, 0xD9, 0x05 }, { 0x007FCA04, 18, 0xD9, 0x05 }, { 0x007FCAEB, 18, 0xD9, 0x05 }, { 0x007FCC26, 18, 0xD9, 0x05 },
    { 0x004FF3DA, 35, 0xD9, 0x05 }, { 0x00507FB6, 35, 0xD9, 0x05 }, { 0x00508D91, 35, 0xD9, 0x05 }, { 0x00509645, 35, 0xD9, 0x05 },
    { 0x00509730, 35, 0xD9, 0x05 }, { 0x0050986B, 35, 0xD9, 0x05 }, { 0x007F3BFA, 35, 0xD9, 0x05 }, { 0x007FB386, 35, 0xD9, 0x05 },
    { 0x007FC161, 35, 0xD9, 0x05 }, { 0x007FCA15, 35, 0xD9, 0x05 }, { 0x007FCB00, 35, 0xD9, 0x05 }, { 0x007FCC3B, 35, 0xD9, 0x05 },
    { 0x0050A7E0, 36, 0xD9, 0x05 }, { 0x007FDBB0, 36, 0xD9, 0x05 },
    { 0x0050A7F5, 37, 0xD9, 0x05 }, { 0x007FDBC5, 37, 0xD9, 0x05 },
};
// Blade Wolf leaving the ground at the end of a move: CALL D3DX(out = velocity, root motion, matrix)
static const uintptr_t VA_MOVE_ROTATE = 0x008B2F5B, VA_ROTATE = 0x01436F2C;
typedef float* (__stdcall *RotateFn)(float* out, const float* in, const float* matrix);
static RotateFn g_rotate = nullptr;
static float* __stdcall RotateToSpeed(float* out, const float* in, const float* matrix)
{
    float* r = g_rotate(out, in, matrix);
    for (int i = 0; i < 3; ++i) out[i] *= g_moveFactor[kInv];
    return r;
}

// Slider sinking to a height at a fixed way per frame; rising already has the step. "FSTP ST(1); FLDZ; FST [ESP]", ST0 = the way.
static const uintptr_t VA_SLIDER_SINK[] = { 0x004DB8DE, 0x006D6EDE, 0x007DDCDE };
static __declspec(naked) void SliderSinkHook()
{
    __asm {
        fstp  st(1)
        fmul  dword ptr [g_moveFactor + 8]   // kMult
        fldz
        fst   dword ptr [esp + 4]
        ret
    }
}
static_assert(kMult == 2, "SliderSinkHook");

// RESEARCH 57. Places that need more than a factor. EAX, ECX and EDX are free unless a hook keeps them.
static float __cdecl PathShare(float k) { return g_camScale == 1.0f ? k : k >= 1.0f ? 1.0f : k <= 0.0f ? 0.0f : 1.0f - powf(1.0f - k, g_camScale); }
static float __cdecl SlideKeep(float k) { return g_camScale == 1.0f ? 1.0f : k >= 1.0f || k <= 0.0f ? g_camScale : (1.0f - powf(k, g_camScale)) / (1.0f - k); }

// Raiden's scripted jumps go to their end by a share of the gap (time / duration) per frame: "FLD [ESP+n]; MOV EDX,[EDX+70]"
static __declspec(naked) void JumpShareHook1C()
{
    __asm {
        mov   edx, dword ptr [edx + 70h]
        push  edx
        push  dword ptr [esp + 24h]
        call  PathShare
        add   esp, 4
        pop   edx
        ret
    }
}
static __declspec(naked) void JumpShareHook0C()
{
    __asm {
        mov   edx, dword ptr [edx + 70h]
        push  edx
        push  dword ptr [esp + 14h]
        call  PathShare
        add   esp, 4
        pop   edx
        ret
    }
}
// Playable Sam, three slides: +920 is the way of a frame, +541C (0.84 or a parameter) what is left of it after one. "FLD [ESI+920]"
static __declspec(naked) void SamSlideHook()
{
    __asm {
        push  dword ptr [esi + 541Ch]
        call  SlideKeep
        add   esp, 4
        fmul  dword ptr [esi + 920h]
        ret
    }
}
// Raiden standing or walking on a narrow beam: the way per frame is also the distance of his ray casts. "FLD [ESP+14]; FMUL ST(1),ST"
static __declspec(naked) void BeamHook()
{
    __asm {
        fld   dword ptr [esp + 18h]
        fmul  dword ptr [g_moveFactor + 8]
        fmul  st(1), st(0)
        ret
    }
}
// Raiden pulled to his target, 0.3 of the gap; the same 0.3 goes to a turn that has the step. "FLD 0.3; FMUL ST(2),ST; FMUL ST(1),ST"
static float g_pullShare = 0.300000012f, g_pullTurn = 0.300000012f;
static __declspec(naked) void PullHook()
{
    __asm {
        fld   dword ptr [g_pullShare]
        fmul  st(2), st(0)
        fmul  st(1), st(0)
        fstp  st(0)
        fld   dword ptr [g_pullTurn]
        ret
    }
}
// Raiden's attack in the air: with a target +1024 is written new every frame, without one +BE4 is added to it every frame.
static float g_airRange = 90000.0f;
static uint8_t g_airNoTarget = 0;
static __declspec(naked) void AirNoTargetHook()   // "FLD 90000", only without a target
{
    __asm {
        mov   byte ptr [g_airNoTarget], 1
        fld   dword ptr [g_airRange]
        ret
    }
}
static __declspec(naked) void AirRiseHook()   // "FADD [ESI+BE4]"
{
    __asm {
        fld   dword ptr [esi + 0BE4h]
        cmp   byte ptr [g_airNoTarget], 0
        je    plain
        fmul  dword ptr [g_moveFactor + 8]
        mov   byte ptr [g_airNoTarget], 0
    plain:
        faddp st(1), st(0)
        ret
    }
}
// constVa: the address in the bytes from offset 2 on, 0 = none
static const struct { uintptr_t va; void (*hook)(); uint8_t size; uint8_t bytes[10]; uintptr_t constVa; } MOVE_HOOKS[] = {
    { 0x00BDFD7C, &JumpShareHook1C, 7, { 0xD9, 0x44, 0x24, 0x1C, 0x8B, 0x52, 0x70 }, 0 },
    { 0x00BE087C, &JumpShareHook1C, 7, { 0xD9, 0x44, 0x24, 0x1C, 0x8B, 0x52, 0x70 }, 0 },
    { 0x00BE0276, &JumpShareHook0C, 7, { 0xD9, 0x44, 0x24, 0x0C, 0x8B, 0x52, 0x70 }, 0 },
    { 0x0087AC56, &SamSlideHook, 6, { 0xD9, 0x86, 0x20, 0x09, 0x00, 0x00 }, 0 },
    { 0x0087B3D7, &SamSlideHook, 6, { 0xD9, 0x86, 0x20, 0x09, 0x00, 0x00 }, 0 },
    { 0x0087BD36, &SamSlideHook, 6, { 0xD9, 0x86, 0x20, 0x09, 0x00, 0x00 }, 0 },
    { 0x00BAD4D6, &BeamHook, 6, { 0xD9, 0x44, 0x24, 0x14, 0xDC, 0xC9 }, 0 },
    { 0x00BAD6A1, &BeamHook, 6, { 0xD9, 0x44, 0x24, 0x14, 0xDC, 0xC9 }, 0 },
    { 0x00BAD856, &BeamHook, 6, { 0xD9, 0x44, 0x24, 0x14, 0xDC, 0xC9 }, 0 },
    { 0x00BADA11, &BeamHook, 6, { 0xD9, 0x44, 0x24, 0x14, 0xDC, 0xC9 }, 0 },
    { 0x00B985ED, &PullHook, 10, { 0xD9, 0x05, 0, 0, 0, 0, 0xDC, 0xCA, 0xDC, 0xC9 }, 0x0163BAF8 },
    { 0x00B98C80, &PullHook, 10, { 0xD9, 0x05, 0, 0, 0, 0, 0xDC, 0xCA, 0xDC, 0xC9 }, 0x0163BAF8 },
    { 0x00BA1336, &AirNoTargetHook, 6, { 0xD9, 0x05, 0, 0, 0, 0 }, 0x016456A4 },
    { 0x00BA138D, &AirRiseHook, 6, { 0xD8, 0x86, 0xE4, 0x0B, 0x00, 0x00 }, 0 },
};

static void UpdateMoveSpeed()   // once per frame, after g_camScale
{
    const float m = g_camScale;
    auto keep = [m](float k) { return m == 1.0f ? 1.0f : (1.0f - powf(k, m)) / (1.0f - k); };   // the same way in the end as at 60 fps
    g_moveFactor[kInv] = 1.0f / m;
    g_moveFactor[kInv2] = 1.0f / (m * m);
    g_moveFactor[kMult] = m;
    g_moveFactor[kKeep70] = keep(0.7f);
    g_moveFactor[kKeep88] = keep(0.88f);
    g_moveFactor[kKeep92] = keep(0.92f);
    g_moveFactor[kKeep96] = keep(0.96f);
    for (MoveConst& c : g_moveConst) c.now = m == 1.0f ? c.value : c.kind == kGapShare ? 1.0f - powf(1.0f - c.value, m) : c.kind == kFrames ? c.value / m :
        c.kind == kPerFrame2 ? c.value * m * m : c.value * m;
    g_pullShare = g_moveConst[27].now;
}

static void InstallMoveSpeed(const char* ini)
{
    if (!GetPrivateProfileIntA("Fixes", "EnemyTimingFix", 1, ini) || !GetPrivateProfileIntA("Fixes", "MoveSpeedFix", 1, ini)) return;
    const size_t size = _countof(MOVE_SITES) * kMoveStub;
    uint8_t* code = static_cast<uint8_t*>(VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!code) return;
    memset(code, 0xCC, size);
    for (size_t i = 0; i < _countof(MOVE_SITES); ++i) BuildMoveStub(code + i * kMoveStub, MOVE_SITES[i]);
    DWORD old;
    if (!VirtualProtect(code, size, PAGE_EXECUTE_READ, &old)) return;
    FlushInstructionCache(GetCurrentProcess(), code, size);
    unsigned n = 0;
    for (size_t i = 0; i < _countof(MOVE_SITES); ++i) {
        const MoveSite& s = MOVE_SITES[i];
        uint8_t want[6] = { s.op, s.modrm };
        const uint32_t offset = s.offset;
        memcpy(want + 2, &offset, 4);
        if (Matches("MoveSpeed", s.va, want, sizeof want)) { WriteCall(s.va, code + i * kMoveStub, sizeof want); ++n; }
    }
    for (const auto& s : MOVE_CONSTS) {
        uint8_t bytes[6] = { s.op, s.modrm };
        uint32_t a = uint32_t(g_moveConst[s.index].constVa + g_delta);
        memcpy(bytes + 2, &a, 4);
        if (!Matches("MoveConst", s.va, bytes, sizeof bytes)) continue;
        a = uint32_t(reinterpret_cast<uintptr_t>(&g_moveConst[s.index].now));
        memcpy(bytes + 2, &a, 4);
        WriteBytes(s.va, bytes, sizeof bytes);
        ++n;
    }
    g_rotate = reinterpret_cast<RotateFn>(VA_ROTATE + g_delta);
    uint8_t call[5] = { 0xE8 };
    const int32_t rel = int32_t(VA_ROTATE - (VA_MOVE_ROTATE + 5));
    memcpy(call + 1, &rel, sizeof rel);
    if (Matches("MoveRotate", VA_MOVE_ROTATE, call, sizeof call)) { WriteCall(VA_MOVE_ROTATE, reinterpret_cast<const void*>(&RotateToSpeed), sizeof call); ++n; }
    static const uint8_t SINK[7] = { 0xDD, 0xD9, 0xD9, 0xEE, 0xD9, 0x14, 0x24 };
    for (uintptr_t va : VA_SLIDER_SINK)
        if (Matches("SliderSink", va, SINK, sizeof SINK)) { WriteCall(va, reinterpret_cast<const void*>(&SliderSinkHook), sizeof SINK); ++n; }
    for (const auto& h : MOVE_HOOKS) {
        uint8_t want[10];
        memcpy(want, h.bytes, sizeof want);
        const uint32_t a = uint32_t(h.constVa + g_delta);
        if (h.constVa) memcpy(want + 2, &a, 4);
        if (Matches("MoveHook", h.va, want, h.size)) { WriteCall(h.va, reinterpret_cast<const void*>(h.hook), h.size); ++n; }
    }
    Log("Moves too slow or too fast above 60 fps: %u of %u corrected.", n, unsigned(_countof(MOVE_SITES) + _countof(MOVE_CONSTS) + 1 + _countof(VA_SLIDER_SINK) + _countof(MOVE_HOOKS)));
}
