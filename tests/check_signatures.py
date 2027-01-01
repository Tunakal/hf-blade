"""Start the game exe SUSPENDED (no game code runs), read the relocated image and check the
patch-site signatures exactly as the DLL does, then terminate the process.

Usage: py -3 tests/check_signatures.py "<path to METAL GEAR RISING REVENGEANCE.exe>"
"""
import ctypes, struct, sys
from ctypes import wintypes as w

k32 = ctypes.WinDLL("kernel32", use_last_error=True)
ntdll = ctypes.WinDLL("ntdll")

class STARTUPINFO(ctypes.Structure):
    _fields_ = [("cb", w.DWORD), ("r", w.LPWSTR), ("d", w.LPWSTR), ("t", w.LPWSTR)] + \
               [(n, w.DWORD) for n in ("x", "y", "xs", "ys", "xc", "yc", "fa", "fl")] + \
               [("sw", w.WORD), ("cb2", w.WORD), ("r2", ctypes.c_void_p),
                ("i", w.HANDLE), ("o", w.HANDLE), ("e", w.HANDLE)]

class PROCESS_INFORMATION(ctypes.Structure):
    _fields_ = [("hProcess", w.HANDLE), ("hThread", w.HANDLE), ("pid", w.DWORD), ("tid", w.DWORD)]

class PBI(ctypes.Structure):
    _fields_ = [("r1", ctypes.c_void_p), ("Peb", ctypes.c_void_p), ("r2", ctypes.c_void_p * 2),
                ("pid", ctypes.c_void_p), ("r3", ctypes.c_void_p)]

PREFERRED = 0x400000
SITES = {"Limiter": (0xF98070, bytes.fromhex("558BEC83E4F8")),
         "Clamp":   (0xE03A07, bytes.fromhex("D9E8D8567C")),
         "Fixed":   (0xE039A9, bytes.fromhex("DDD8DDD9D9442410")),
         "ResTableH": (0x16EBF1C, bytes.fromhex("00008744")),
         "ResIdx5H":  (0xA30EB9, bytes.fromhex("B838040000")),
         "CamAspect": (0x16C3078, bytes.fromhex("398EE33F")),
         "ResTableW": (0x16EBF20, bytes.fromhex("0000F044")),
         "ResIdx5W":  (0xA30EAA, bytes.fromhex("B880070000")),
         "LB1": (0xA3A8CE, bytes.fromhex("2BC7")), "LB2": (0xA3A868, bytes.fromhex("2BC7")),
         "LB3": (0xF9B9FC, bytes.fromhex("2BC6")), "LB4": (0xF9B9A9, bytes.fromhex("2BC6")),
         "LB5": (0xF9D5C6, bytes.fromhex("2BC6")), "LB6": (0xF9D56F, bytes.fromhex("2BC6")),
         "QteDec948": (0x6127B7, bytes.fromhex("FF8E48090000")),
         "QteInc94C1": (0x612782, bytes.fromhex("FF864C090000")),
         "QteInc94C2": (0x611BA4, bytes.fromhex("FF864C090000")),
         "LerpWorld": (0xBC285A, bytes.fromhex("D88E30340000")),
         "LerpPlayer": (0xBC287C, bytes.fromhex("D88E30340000")),
         "BladeDrainRaiden": (0xBF256E, bytes.fromhex("D88E8C330000")),
         "EspKick": (0xF43A20, bytes.fromhex("83EC0C5333DB")),
         "FrameDelta": (0xE03999, bytes.fromhex("D9C0D8A680000000")),
         "CamPitch": (0xDB99CB, bytes.fromhex("D84C244CD91C24")),
         "CamYaw": (0xDB9A3D, bytes.fromhex("D84C244CD91C24")),
         "WsDetach": (0xB7D0E0, bytes.fromhex("568DB1F80F0000")),
         "WsBusy": (0xB7D0C0, bytes.fromhex("81C1F80F0000")),
         "WsOwned": (0x9C4900, bytes.fromhex("8B4424048D48F3")),
         "WsRequest": (0xB7F5E0, bytes.fromhex("E83B4309008B10")),
         "EspCallA": (0xF41412, bytes.fromhex("8B42088BCE")),
         "EspCallB": (0xF41470, bytes.fromhex("8B42088BCE")),
         "EspCallC": (0xF41513, bytes.fromhex("8B50088BCE")),
         "EspCtx": (0xEDFCA5, bytes.fromhex("D95E248B8F84000000")),
         "BladeDrainSam": (0x877147, bytes.fromhex("D88E8C330000")),
         "BladeDrainWolf": (0x8B8457, bytes.fromhex("D88E8C330000")),
         "TugPress": (0x584C3D, bytes.fromhex("D88E38090000")),
         "TugDecay": (0x584C4B, bytes.fromhex("D88E3C090000")),
         "DebrisPiece": (0x5DDA84, bytes.fromhex("399E280900000F8572030000")),
         "DebrisGroup": (0x942DCA, bytes.fromhex("8D44241050")),
         "DebrisSlotReset": (0x941D30, bytes.fromhex("83EC0C5355568BF1")),
         "DebrisReduce": (0x5D9560, bytes.fromhex("568BF183BE8008000000")),
         "UiExec": (0xF9AE76, bytes.fromhex("8B480C8B4008")),
         "EmSetDebrisGate": (0xCA7BFB, bytes.fromhex("395C2414750F")),
         "ZanRegister": (0x941450, bytes.fromhex("5153555657 8D6950".replace(" ", ""))),
         "Vanish0030": (0xB67710, bytes.fromhex("D9EE5683EC08")),
         "RepeatPad": (0xDDAE35, bytes.fromhex("FF412C8B412C")),
         "RepeatKb": (0xDDA23F, bytes.fromhex("FF402C8B482C")),
         "RepeatDiKb": (0xDDA5FB, bytes.fromhex("FF40788B4878")),
         "MenuHold0": (0x99495C, bytes.fromhex("E8BF3C3100")),
         "MenuHold1": (0x9BCAB2, bytes.fromhex("E869BB2E00")),
         "ChMaxHp": (0xB7C980, bytes.fromhex("56578BF1")),
         "ChHit": (0xB87840, bytes.fromhex("83B92838000000")),
         "ChInvRaiden": (0xC044AA, bytes.fromhex("E861AAE8FF")),
         "ChInvSam": (0x893C2A, bytes.fromhex("E8E1B21F00")),
         "ChInvWolf": (0x8C7E95, bytes.fromhex("E876701C00")),
         "ChConsume": (0x94D8D0, bytes.fromhex("FF49548B4154")),
         "SndPost": (0xE5E050, bytes.fromhex("83EC0C8B4424108B4C2414")),
         "SndPostBgm": (0xE5E1B0, bytes.fromhex("8B442404566A0050E8")),
         "SlowA": (0xE0896C, bytes.fromhex("8B42243BC37E0948D952108942 24EB17FF4A20395A207F09".replace(" ",""))),
         "SlowB": (0xE061B6, bytes.fromhex("8B48243BCB7E0949D9501089 4824EB17FF482039582 07F09".replace(" ",""))),
         "HitDelay": (0xC238ED, bytes.fromhex("488986A000000085C0")),
         "JumpImpulse0": (0xBBF8E6, bytes.fromhex("D98610090000DECAD9C9D99E94080000")),
         "JumpImpulse1": (0x86A5B8, bytes.fromhex("D98610090000DECAD9C9D99E94080000")),
         "JumpImpulse2": (0x86ACC5, bytes.fromhex("D98610090000DECAD9C9D99E94080000")),
         "JumpImpulse3": (0x8AC812, bytes.fromhex("D98610090000DECAD9C9D99E94080000")),
         "AirBlend": (0xBBFD11, bytes.fromhex("D9E85FD8E1")),
         "HitTime": (0xC23957, bytes.fromhex("4889869C00000085C0")),
         "CombatSet": (0xC4D1A0, bytes.fromhex("837C2404005 68BF1".replace(" ",""))),
         "DropTarget": (0xB2E550, bytes.fromhex("56578BF98D8F94100000")),
         "PhotoReset": (0xF9D116, bytes.fromhex("8B4240FFD0")),   # IDirect3DDevice9::Reset call (photo-mode menu)
         "P610Part": (0xD5BA75, bytes.fromhex("8B88B00700006A20E87E5BB9FF")),   # crash guard: part call -> 0x8F1600
         # physics sleep counters (physsleep.inl): step call -> 0x931170, three body loops, two world counters
         "PhysStepCall": (0xA54767, bytes.fromhex("E804CAEDFF")),
         "SleepBodyA": (0x11E8A1F, bytes.fromhex("0FB6460940884609A8037513")), "SleepBodyB": (0x11E9389, bytes.fromhex("0FB6460940884609A8030F85")),
         # script of the scene after RAY's throw (intcounters.inl)
         # logo movie (titlemovie.inl): arguments and the call 0x12E2580
         "MovieDue": (0xDFAB7D, bytes.fromhex("8B46208D5424545250E8F5794E00")),
         "ScriptRay": (0xD60787, bytes.fromhex("FF44241033F6")),
         "SleepBodyC": (0x11E99CD, bytes.fromhex("0FB646094057884609A8030F85")),
         "SleepWorldD": (0x11B31AE, bytes.fromhex("FE802F0300008A882F030000")), "SleepWorldE": (0x11BE08C, bytes.fromhex("00882F0300008A882F030000")),
         "StickHist0": (0xBD6221, bytes.fromhex("8B8670010000")), "StickHist1": (0x890021, bytes.fromhex("8B8670010000")), "StickHist2": (0x8C2EC1, bytes.fromhex("8B8670010000")),
         "InputWin0": (0xB93AD5, bytes.fromhex("E87613FFFF")), "InputWin1": (0xA9A7C0, bytes.fromhex("E88BA60E00")),
         "LogoSkip": (0xA49A70, bytes.fromhex("5356578BF1E816F054003D560500007F47"))}
# Fullscreen present parameters: opcode, relocated operand, immediate
FULLSCREEN = (("FsRefreshInit", 0xF982C8, "C705", 0x1F20618, "3C000000"), ("FsIntervalInit", 0xF982D2, "C705", 0x1F2061C, "01000000"),
              ("FsRefreshPick1", 0xF9B7C5, "A3", 0x1F20618, ""), ("FsRefreshPick2", 0xF9B876, "890D", 0x1F20618, ""),
              ("PhotoMouse", 0xDD97E7, "C705", 0x1DD07F8, "01000000C3"))   # last one: photo-mode mouse poll tail
RATE_CALLS = (0x5CC9B8, 0x5CD009, 0x5CD063, 0x5CD1DE, 0x5CD35E, 0x5CD4DF, 0x5CD64E, 0x5CD7CE, 0x5CDDE8,
              0x5CDF77, 0x5CE193, 0x5CE67E, 0x5CE7FE, 0x5CE97D, 0x5CEBFD, 0x8CE295, 0xAE44C7,
              0xBE4E62, 0x89B265, 0x8CCBA9, 0xAE41A3, 0xAE44D9)   # last five: Blade Mode entry, zandatsu spine
CORPSE_CALLS = {0x940417: 0x5D8210, 0x5DDD26: 0x9FDDE0, 0x5DE049: 0x9FDDE0, 0x5DE6F2: 0x9FDDE0, 0x5E6831: 0x9FDDE0,
                0x93EE1C: 0x9FDDE0, 0xB3479F: 0x940450, 0xA54607: 0x943660,   # debris deletes, vanish, manager update
                0xB3F668: 0xB346D0, 0xB3F8C7: 0xB346D0, 0xB3F9B8: 0xB346D0, 0xB35ABA: 0xB346D0,
                0xB6D1EF: 0xB67710, 0xB6D3EE: 0xB67710, 0xB6DBA6: 0xB67710}
PHOTO_CALLS = {0xDB8097: 0xDB7E00, 0xA1E8A7: 0xDF7C00}   # view build, pad gate
ACTOR_CALLS = (0x5DDFBE, 0x5DE4EE, 0x5E662E)   # -> 0xA8B7F0
PROJ_CALLS = (0x985F6C, 0xA28128, 0xA460F6, 0xCACB8D, 0xCACC2D, 0xD1E43E, 0xD1E47C, 0xDE5B18, 0xF43CFB)
RELOCATED = {"QteFsub%d" % i: (va, 0x0163CCE0, 0x25) for i, va in
             enumerate((0x5AC120, 0x5AC5B3, 0x5AEEA5, 0x840AC9, 0x8410FA))}
# Menu model viewer turn: FSUB (modrm 0x25) / FADD (0x05) dword [0x0163CF60]
RELOCATED.update({"ViewerSpin%d" % i: (va, 0x0163CF60, m) for i, (va, m) in
                  enumerate(((0x9BC305, 0x25), (0x9BC338, 0x05), (0x9C32C6, 0x05), (0x9C3988, 0x25)))})
# Start-up logos: FADD (modrm 0x05) / FSUB (0x25) dword [0x0163BB98] (1/60)
RELOCATED.update({"LogoTiming%d" % i: (va, 0x0163BB98, m) for i, (va, m) in
                  enumerate(((0xA49BBE, 0x05), (0xA49BF3, 0x25), (0xA49C27, 0x25)))})

# Armstrong's final QTE: FDIV dword [ESI+0x910] (animation speeds) and FSUB dword [0x0163B5E0] (1.0, frame-counted windows)
SITES.update({"StepDiv%d" % i: (va, bytes.fromhex("D8B610090000")) for i, va in
              enumerate((0x5ACFC6, 0x5ACFE7, 0x5B3F49, 0x5B3F69, 0x5B41CD, 0x5B41ED, 0x5B48FF, 0x5BB10C, 0x5BB12B,
                         0x5BB427, 0x5BB446, 0x5BB954, 0x5BB973, 0x5BC0C4, 0x5BC106))})
RELOCATED.update({"QteWindow%d" % i: (va, 0x0163B5E0, 0x25) for i, va in enumerate((0x5B403F, 0x5B42C3, 0x5B4A34))})
RELOCATED.update({"BladeWindow%d" % i: (va, 0x0163B5E0, 0x25) for i, va in enumerate((
    0x41AE7E, 0x449A23, 0x467A45, 0x467D7D, 0x46F3E5, 0x46F4A1, 0x485B8E, 0x485C21, 0x485D74, 0x485E19, 0x4A5CBD, 0x4A6198,
    0x4A671D, 0x4C8C2D, 0x520803, 0x5210C0, 0x548A52, 0x565943, 0x5A2E77, 0x5A8644, 0x5A8C4B, 0x611EF2, 0x6122C1, 0x612A5D,
    0x89DEF3, 0x8A01FC, 0x8CFBB8, 0x8D4791, 0xB319FB, 0xB31E51, 0xB6601E, 0xB6644E, 0xB669AF, 0xBC787A, 0xBF03F2, 0xBF0ABB))})
SITES.update({"TugFull": (0x58F859, bytes.fromhex("D88610090000")), "TextScramble": (0xCB195C, bytes.fromhex("019ECC0E0000")),
              "TextScrambleLines": (0xCCD524, bytes.fromhex("396E0C7C02FF07")),
              "CutEase": (0xBB608D, bytes.fromhex("D98780000000DCC8")),
              "CutEaseSam": (0x8719B0, bytes.fromhex("D98780000000DCC8")),
              "CutEaseWolf": (0x8B3E40, bytes.fromhex("D98780000000DCC8"))})
SITES.update({"PadList": (0xDDA170, bytes.fromhex("8B15")), "PadList2": (0xDDA176, bytes.fromhex("A1")),   # padguard.inl
              "PadList3": (0xDDA17B, bytes.fromhex("8B08568B7424086A008D1495"))})
SITES["BladeWindowSt"] = (0x50AA23, bytes.fromhex("D986A4400000D8E1"))

# Follow camera (camfollow.inl): FMUL dword [k], the tables are read from that file
def _cam_ease():
    import os, re
    f = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src", "camfollow.inl")
    s = open(f, encoding="utf-8").read()
    consts = [int(x, 16) for x in re.findall(r"\{ (0x0163[0-9A-F]{4}), ", s)]
    return [(int(va, 16), consts[int(i)]) for va, i in re.findall(r"\{ (0x00DA[0-9A-F]{4}), (\d) \}", s)]
CAM_EASE = _cam_ease()
assert len(CAM_EASE) == 33
RELOCATED.update({"CamEase%d" % i: (va, k, 0x0D) for i, (va, k) in enumerate(CAM_EASE)})

# Enemy timers (timesteps.inl): FSUB / FADD / FMUL dword [constant], the tables are read from that file
def _time_steps():
    import os, re
    f = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src", "timesteps.inl")
    s = open(f, encoding="utf-8").read()
    consts = [int(x, 16) for x in re.findall(r"\{ (0x01[0-9A-F]{6}), [-0-9.e]+f, k[A-Z]", s)]
    return [(int(va, 16), consts[int(i)], int(m, 16)) for va, m, i in re.findall(r"\{ (0x00[0-9A-F]{6}), 0xD8, (0x[0-9A-F]{2}), (\d+) \}", s)]
TIME_STEPS = _time_steps()
assert len(TIME_STEPS) > 100
RELOCATED.update({"TimeStep%d" % i: t for i, t in enumerate(TIME_STEPS)})
RELOCATED["SamBuffer"] = (0x85DC23, 0x163B5E0, 0x25)   # moresteps.inl
def _look_steps():
    import os, re
    s = open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src", "timesteps.inl"), encoding="utf-8").read()
    consts = [int(x, 16) for x in re.findall(r"\{ (0x01[0-9A-F]{6}), [-0-9.e]+f, k[A-Z]", s)]
    return [(int(v, 16), consts[int(i)]) for v, i in re.findall(r"\{ (0x00[0-9A-F]{6}), 0xD9, 0x05, (\d+) \}", s)]
LOOK_STEPS = _look_steps()   # FLD dword [constant]: turning and walking in Blade Mode
assert len(LOOK_STEPS) >= 2

# Whole-number counters (intcounters.inl): MOV [ESI+off], EAX / INC [ESI+off] / ADD [ESI+off], -3, read from that file
def _int_counters():
    import os, re
    s = open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src", "intcounters.inl"), encoding="utf-8").read()
    return [(int(v, 16), int(o, 16), int(k)) for v, o, k in re.findall(r"\{ (0x00[0-9A-F]{6}), (0x[0-9A-F]+), ([0-5]), &", s)]
INT_COUNTERS = _int_counters()
assert len(INT_COUNTERS) == 48
SITES.update({"IntCounter%d" % i: (v, (b"\x89\x86", b"\xFF\x86", b"\x83\x86", b"\x01\x9E", b"\xFF\x8E", b"\x89\x83")[k] + struct.pack("<I", o) + (b"\xFD" if k == 2 else b""))
              for i, (v, o, k) in enumerate(INT_COUNTERS)})

# Menu counters (uicounters.inl): INC [ESI+off] / MOV [ESI+off], EAX, read from that file
def _ui_counters():
    import os, re
    s = open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src", "uicounters.inl"), encoding="utf-8").read()
    return [(int(v, 16), bytes([int(a, 16), int(b, 16)]), int(o, 16)) for v, a, b, o in
            re.findall(r"\{ (0x00[0-9A-F]{6}), \{ (0x[0-9A-F]{2}), (0x[0-9A-F]{2}) \}, (0x[0-9A-F]+), &", s)]
UI_COUNTERS = _ui_counters()
assert len(UI_COUNTERS) == 36
# The options menu selection (row index, row gap) is stepped per press, not per frame: never a timer
assert 0x9B854F not in [c[0] for c in UI_COUNTERS] and 0x9B8159 not in [t[0] for t in TIME_STEPS]
SITES.update({"UiCounter%d" % i: (v, op + struct.pack("<I", o)) for i, (v, op, o) in enumerate(UI_COUNTERS)})

# Effect fade-out (effectfade.inl)
SITES.update({"FadeAAlpha": (0xEFA037, bytes.fromhex("D98670020000")), "FadeAR": (0xEFA065, bytes.fromhex("D987EC000000")),
              "FadeAG": (0xEFA077, bytes.fromhex("D987F0000000")), "FadeAB": (0xEFA089, bytes.fromhex("D987F4000000")),
              "FadeB": (0xEE27AE, bytes.fromhex("D94010D8490C")), "FadeC": (0x9DA625, bytes.fromhex("D88E04050000")),
              "FadeBRgb": (0xEE27D2, bytes.fromhex("D9015FD88EEC000000D919D986F0000000D84904D95904D986F40000005ED84908D9590859C21000"))})

# Title eye and credits (skips.inl)
SITES.update({"EyeStart": (0x5F1197, bytes.fromhex("74078BCFE800FAFFFF5F5EB801000000")), "EyeWait2": (0x9A724F, bytes.fromhex("000F843D020000")),
              "EyeTest": (0x5F1190, bytes.fromhex("803D")), "CreditsStory": (0xD5F6C6, bytes.fromhex("E8E52AFEFF8D8C249000000089871C010000")),
              "CreditsDlc": (0xD65BB6, bytes.fromhex("E8F5C5FDFF8D8C249000000089871C010000")), "EyeWait": (0x9A7249, bytes.fromhex("833D"))})

# Blood stains (bloodstains.inl)
SITES["StainFade"] = (0xF0B0A8, bytes.fromhex("E8C3ECFEFF"))

# GEKKO's charge (rushblock.inl), two copies
SITES.update({"RushDrain": (0xB65143, bytes.fromhex("298640090000")), "RushDrain2": (0x742F13, bytes.fromhex("298E40090000")),
              "RushTimer": (0xB6516C, bytes.fromhex("8D51FF89964809000085C9")), "RushTimer2": (0x742F58, bytes.fromhex("8D48FF898E4809000085C0"))})
RELOCATED.update({"RushEase": (0xB650D0, 0x163B728, 0x0D), "RushEase2": (0x742EA0, 0x163B728, 0x0D)})

# Hooks of moretimers.inl (the BP roll has a relocated address in it: only its ADD and the MOV opcode are compared here)
SITES.update({"BladeLeft%d" % i: (v, bytes.fromhex("D9E8DCE9D9C9")) for i, v in enumerate((0xBE4F2C, 0x89B32F, 0x8CCC73))})
SITES.update({"BarHold%d" % i: (v, bytes.fromhex("FF8EF0000000")) for i, v in enumerate((0xCED225, 0xCED9A4))})
SITES.update({"BpRoll%d" % i: (v, bytes.fromhex("037C2410893D")) for i, v in enumerate((0xCECC18, 0xCECC75))})
SITES.update({"PieceWait958": (0x5DDA23, bytes.fromhex("D8E1D99658090000")), "PieceWait94C": (0x5DDA55, bytes.fromhex("D8E1D9964C090000")),
              "PartWait": (0xD2B0E9, bytes.fromhex("FF4E147523")), "TrailStep": (0xCFBB0E, bytes.fromhex("0143188B4318")),
              "MarkerWait": (0xD01806, bytes.fromhex("FF466C39466C")), "MenuFade": (0x9C0284, bytes.fromhex("D9E8DCC1D9C9")),
              "PromptHide": (0xD3E09C, bytes.fromhex("291D")), "WaitExit": (0xB3B077, bytes.fromhex("33C05EC3")),
              "PanelStep": (0xD39425, bytes.fromhex("DCC9D9E8D8D2DFE0F6C4417506DDDAD9C1D9CAD9C3D8A604010000D9E1DECAD8D1DFE0F6C4417506DDD9D9C0D9C9"))})
# Ground snap (groundcontact.inl): FLD of the largest way, and the stores after a hit
SNAP_REACH = [(0xC06BFE, 0x163D300), (0xABB852, 0x163D300), (0x85C810, 0x163DB10), (0xBF3097, 0x163D154), (0x89F06F, 0x163D154), (0x8A190E, 0x1641BA8), (0x8D375E, 0x1641BA8)]
SITES.update({"SnapDone%X" % v: (v, bytes.fromhex("D95E5489992401 0000".replace(" ", ""))) for v in (0xC06C51, 0xABB8A5)})
SITES.update({"SnapDone%X" % v: (v, bytes.fromhex(b)) for v, b in ((0xBF30E0, "D9442444D95E54"), (0x89F0B8, "D9442454D95B54"), (0x8A1953, "D9442414D95E54"), (0x8D37A3, "D9442414D95E54"))})
SITES["SnapDone85C864"] = (0x85C864, bytes.fromhex("D95E54C7802401000000000000"))
SITES["FallLimit"] = (0xBDDC68, bytes.fromhex("D98260010000"))
SITES["TowerLand"] = (0xB7FD47, bytes.fromhex("85C074196A00"))
SITES.update({"ResultRows": (0xD09750, bytes.fromhex("81EC6C010000")), "RankRow": (0xD37800, bytes.fromhex("83EC68568BF1")),   # resultscreens.inl
              "RankBars": (0xCC5290, bytes.fromhex("80B9D900000000")), "MenuWait": (0x9ACFC4, bytes.fromhex("40894568E982070000"))})
SITES["UiCurve"] = (0xCABFAD, bytes.fromhex("D84810D8400C"))   # uicurves.inl
# Drawing memory of a frame (primheap.inl)
SITES.update({"PrimSizes%X" % v: (v, bytes.fromhex("C744241000002800C744241400A03400C744241800B02000")) for v in (0xA521FC, 0xA53234)})
# Homing missile lock-on (lockon.inl)
LOCK_BOX = [(0xBC573A, 0x163CF90, 200.0), (0xBC5751, 0x163C7B0, 300.0)]   # FLD dword [k], value of k
# Ground contact (groundcontact.inl)
SITES.update({"ProxyCount124": (0x8E9A90, bytes.fromhex("01BE24010000")), "ProxyCount120": (0x8E98C7, bytes.fromhex("01BE20010000")),
              "SlopePush": (0xB7B0D6, bytes.fromhex("E8255BD6FF")), "GroundReach": (0xB86EEE, bytes.fromhex("D94004DEC2")),
              "FreeFallKeep": (0xBDEAB1, bytes.fromhex("D98064010000")), "DiveRollKeep": (0xBCA3C5, bytes.fromhex("D98064010000"))})
# Boss and lock-on camera (cameraease.inl): CALL pow -> 1 - (1 - k)^mult, and hooks
def _ease_pow():
    import os, re
    t = open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src", "cameraease.inl"), encoding="utf-8").read()
    t = t[t.index("VA_EASE_POW[] = {"):]
    return [int(v, 16) for v in re.findall(r"0x(00D[0-9A-F]{5}),", t[:t.index("};")])]
EASE_POW = _ease_pow()
assert len(EASE_POW) == 78 and len(set(EASE_POW)) == 78
SITES.update({"EasePow%d" % i: (v, b"\xE8" + struct.pack("<i", 0xFDC1F0 - (v + 5))) for i, v in enumerate(EASE_POW)})
def _game_pow():
    import os, re
    t = open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src", "easepow.inl"), encoding="utf-8").read()
    return [[int(v, 16) for v in re.findall(r"0x(00[0-9A-F]{6}),", t[t.index(n + "[] = {"):].split("};")[0])] for n in ("VA_SHARE_POW", "VA_RATE_POW", "VA_FORCE_POW")]
GAME_POW = _game_pow()
assert [len(x) for x in GAME_POW] == [60, 5, 10] and len(set(sum(GAME_POW, []) + EASE_POW)) == 75 + len(EASE_POW)
SITES.update({"GamePow%d" % i: (v, b"\xE8" + struct.pack("<i", 0xFDC1F0 - (v + 5))) for i, v in enumerate(sum(GAME_POW, []))})
SITES.update({"LockPitch": (0xDC4175, bytes.fromhex("D84C2414DEC2")), "BattlePoint": (0xDC6E46, bytes.fromhex("D9471CD94720")),
              "FreePoint": (0xDB3613, bytes.fromhex("D9411CD94120")), "HeightBlend": (0xDB2607, bytes.fromhex("D8AEC0070000")),
              "HeightBlend2": (0xDB37F7, bytes.fromhex("D8AEC0070000")), "AutoPitch": (0xDA4561, bytes.fromhex("D88EE0060000")),
              "MotionCam": (0xDBD2A6, bytes.fromhex("D9E8D886F0000000")),
              "MotionCamPlay": (0xDBD2B9, bytes.fromhex("D886F0000000")),
              "WaitEqual": (0x70A3E7, bytes.fromhex("750C81A6A40E0000"))})
# Tables of timers2.inl (section 44): constants, stubs with their original bytes, dice rolls
def _more():
    import os, re
    t = open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src", "timers2.inl"), encoding="utf-8").read()
    consts = [int(x, 16) for x in re.findall(r"\{ 0x(01[0-9A-F]{6}), [-0-9.e]+f, k[A-Z]", t)]
    steps = [(int(v, 16), int(o, 16), int(m, 16), consts[int(i)]) for v, o, m, i in re.findall(r"\{ 0x(00[0-9A-F]{6}), 0x(D[89C]), 0x([0-9A-F]{2}), (\d+) \}", t)]
    stubs = [(int(v, 16), int(n), bytes(int(q, 16) for q in b.split(",")), int(rl)) for v, n, rl, b in re.findall(r"\{ 0x(00[0-9A-F]{6}), (\d+), (\d+), \d+, \{ ([^}]*) \} \}", t)]
    dice = [int(x, 16) for x in re.findall(r"0x([0-9A-F]{6})\b", t[t.index("VA_DICE[]"):])]
    return steps, stubs, dice
MORE_STEPS, MORE_STUBS, DICE = _more()
assert (len(MORE_STEPS), len(MORE_STUBS), len(DICE)) == (523, 210, 1117)
SITES.update({"DiceInt": (0xDDE2D0, bytes.fromhex("8B110FBF442408")), "DiceFloat": (0xDDE300, bytes.fromhex("518B01"))})
# No code may be patched twice: ranges of all new sites against each other and against the older tables
_R = sorted([(v, v + 6) for v, *_ in MORE_STEPS] + [(v, v + n) for v, n, *_ in MORE_STUBS] + [(v, v + 5) for v in DICE])
assert all(a[1] <= b[0] for a, b in zip(_R, _R[1:]))
_OLD = sorted([(t[0], t[0] + 6) for t in TIME_STEPS] + [(v, v + 6) for v, _ in LOOK_STEPS] + [(v, v + 6) for v, _, _ in INT_COUNTERS] + [(v, v + 6) for v, _, _ in UI_COUNTERS])
assert not [(a, b) for a in _R for b in _OLD if a[0] < b[1] and b[0] < a[1]]
# Steps per button press (the escape by mashing), steps that contain time already, and constants that are a dead zone too: never in a table
assert not {0xB85332, 0x8C870D, 0xC0915F, 0xC09124, 0xC0CF95, 0x59192E, 0x591942, 0x591956, 0x5984E3, 0x65D3FC, 0x592447, 0x8BF6AB} & {v[0] for v in MORE_STEPS + MORE_STUBS}
# A pause added once per shot (Raptor and copies) and hits counted (em0010 and copies): not per frame, never in a table
assert not {0x78012B, 0x780146, 0x44A2EB, 0x44A306, 0x68560B, 0x685626, 0xB3B07B, 0x62716B, 0x7191FB} & ({v[0] for v in MORE_STEPS + MORE_STUBS} | {v for v, *_ in INT_COUNTERS})
# Not a timer: 0x00DD2160 (0.2) is a share of this frame's camera movement
assert 0xDD2160 not in [v for v, _ in LOOK_STEPS] + [v[0] for v in MORE_STEPS]
# Blade Mode +0x30 and the options menu (sections 41 and 36)
assert not {0xBE4D65, 0xBE4D6B, 0x89B168, 0x89B16E, 0x8CCAB4, 0x8CCABA, 0x9B854F, 0x9B8159} & {v[0] for v in MORE_STEPS + MORE_STUBS}

# Room scheduler: CALL 0x00ca5a30 (kept pieces and bodies are released when it keeps waiting)
SITES["RoomGate"] = (0xA4FCDA, b"\xE8" + struct.pack("<i", 0xCA5A30 - (0xA4FCDA + 5)))

# Armstrong carrying the wreck: the per-frame move and FLD dword [0x01643120] (0.024)
# stepspeed.inl (section 50): speeds that contain the step already
SITES.update({"StepSpeed%d" % i: (v, bytes.fromhex(b)) for i, (v, b) in enumerate((
    (0x42799B, "D98610090000"), (0x42AF85, "D98610090000"), (0x4303B9, "D88E10090000"), (0x5F75CB, "D88E20090000"), (0x5F96AF, "D88E20090000"),
    (0x53BA3D, "D88E10090000"), (0x53BF63, "D98610090000"), (0x53C58F, "01BEA4180000")))})
SITES["StageSpin"] = (0x9F8739, b"\xE8" + struct.pack("<i", 0xA92FF0 - (0x9F8739 + 5)))
STEP_SPEED = [(0x42FEAA, 0x163B728), (0x43010A, 0x163B728), (0x637757, 0x1643668), (0x729657, 0x1643668), (0xB4B247, 0x1643668),
              (0x4E4E7E, 0x163BAD8), (0x6E200E, 0x163BAD8), (0x7E7B0E, 0x163BAD8)]
SITES["CarryMove"] = (0x5B1FE8, bytes.fromhex("D94650D88620170000D95E50D98624170000D84654D95E54D98628170000D84658D95E58D9862C170000D8465CD95E5C"))
CARRY_SLOW = (0x5B2779, 0x01643120)
# The red low-health layer: the UI draw queue, and the draw method in the vtables of its two classes
SITES["UiEnqueue"] = (0xA30800, bytes.fromhex("538B5C2408"))
TINT_DRAW_SLOTS = (0x16B8EA0, 0x16B8EE4)

RELOCATED.update({"StepSpeedConst%d" % i: (v, c, 0x0D) for i, (v, c) in enumerate(STEP_SPEED)})
WHEEL_TURN = [(0x53B372, 0x163BAF8), (0x53C0CF, 0x163BAF8)]   # FLD [0.3]
assert not [(a, v) for a in _R + _OLD for v, _ in STEP_SPEED + WHEEL_TURN if a[0] < v + 6 and v < a[1]]
# movespeed.inl (section 52): sites and constants are read from the file
def _moves():
    import os, re
    t = open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src", "movespeed.inl"), encoding="utf-8").read()
    sites = [(int(v, 16), bytes([int(o, 16), int(m, 16)]) + struct.pack("<I", int(d, 16)))
             for v, o, m, d in re.findall(r"\{ 0x(00[0-9A-F]{6}), 0x(D[89]), 0x([0-9A-F]{2}), 0x([0-9A-F]{4}), k", t)]
    consts = [int(x, 16) for x in re.findall(r"\{ 0x(01[0-9A-F]{6}), [-0-9.e]+f, k", t)]
    return sites, [(int(v, 16), int(o, 16), int(m, 16), consts[int(i)]) for v, i, o, m in re.findall(r"\{ 0x(00[0-9A-F]{6}), (\d+), 0x(D[89]), 0x([0-9A-F]{2}) \}", t)]
MOVE_SITES, MOVE_CONSTS = _moves()
def _move_hooks():   # MOVE_HOOKS (section 57) and the values of the constants
    import os, re
    t = open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src", "movespeed.inl"), encoding="utf-8").read()
    hooks = [(int(v, 16), bytes(int(x, 16) if x.strip() != "0" else 0 for x in b.split(","))[:int(n)], int(c, 16))
             for v, n, b, c in re.findall(r"\{ 0x(00[0-9A-F]{6}), &\w+, (\d+), \{ ([^}]*) \}, (0x[0-9A-F]+|0) \}", t)]
    return hooks, [(int(v, 16), float(x)) for v, x in re.findall(r"\{ 0x(01[0-9A-F]{6}), ([-0-9.e]+)f, k", t)] + [(0x16456A4, 90000.0)]
MOVE_HOOKS, MOVE_VALUES = _move_hooks()
assert len(MOVE_HOOKS) == 14 and all(len(b) >= 6 for _, b, _ in MOVE_HOOKS)
assert (len(MOVE_SITES), len(MOVE_CONSTS)) == (222, 152)
SITES.update({"MoveSpeed%d" % i: s for i, s in enumerate(MOVE_SITES)})
SITES.update({"MoveSink%X" % v: (v, bytes.fromhex("DDD9D9EED91424")) for v in (0x4DB8DE, 0x6D6EDE, 0x7DDCDE)})
SITES["MoveRotate"] = (0x8B2F5B, b"\xE8" + struct.pack("<i", 0x1436F2C - (0x8B2F5B + 5)))
_M = sorted([(v, v + 6) for v, _ in MOVE_SITES] + [(v[0], v[0] + 6) for v in MOVE_CONSTS] + [(0x8B2F5B, 0x8B2F60)] + [(v, v + len(b)) for v, b, _ in MOVE_HOOKS] + [(v, v + 7) for v in (0x4DB8DE, 0x6D6EDE, 0x7DDCDE)])
assert all(a[1] <= b[0] for a, b in zip(_M, _M[1:]))
_ALL = _R + _OLD + [(v, v + 6) for v, _ in STEP_SPEED + WHEEL_TURN] + [(v, v + len(b)) for k, (v, b) in SITES.items() if not k.startswith("Move")]
assert not [(a, b) for a in _M for b in _ALL if a[0] < b[1] and b[0] < a[1]]
# A single push at the start of a move (0x008ADBE7), and a way of one frame that is used as one (0x00674C08)
assert not {0x8ADBE7, 0x674C08, 0x5B25AA} & {a[0] for a in _M}   # 0x005B25AA: has the step already

# turnspeed.inl (section 54): constants and calls are read from the file
def _turns():
    import os, re
    t = open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src", "turnspeed.inl"), encoding="utf-8").read()
    consts = [int(x, 16) for x in re.findall(r"\{ 0x(01[0-9A-F]{6}), [-0-9.e]+f, k", t)]
    calls = {}
    for name, target in (("BULLET_TURN", 0xACC460), ("BULLET_POW", 0xACC460), ("BULLET_POW_FREE", 0xACC460), ("ANGLE_POW", 0xA8DB10), ("SLERP", 0xDDEFE0)):
        for x in re.findall(r"0x(00[0-9A-F]{6})", re.search(r"VA_%s_CALLS\[\] = \{(.*?)\};" % name, t, re.S).group(1)): calls[int(x, 16)] = target
    return [(int(v, 16), 0xD9, 0x05, consts[int(i)]) for v, i in re.findall(r"\{ 0x(00[0-9A-F]{6}), (\d+) \}", t)], calls
TURN_CONSTS, TURN_CALLS = _turns()
assert (len(TURN_CONSTS), len(TURN_CALLS)) == (143, 40)
SITES.update({"TurnCall%X" % v: (v, b"\xE8" + struct.pack("<i", t - (v + 5))) for v, t in TURN_CALLS.items()})
def _limits():   # 0x00A984B0: callers whose largest angle has the step already
    import os, re
    t = open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src", "turnspeed.inl"), encoding="utf-8").read()
    return [(int(v, 16), code) for n, code in (("FLD", "D98610090000"), ("FMUL", "D88E10090000"))
            for v in re.findall(r"0x(00[0-9A-F]{6}),", t[t.index("VA_LIMIT_%s[] = {" % n):].split("};")[0])]
TURN_LIMITS = _limits()
assert len(TURN_LIMITS) == 84
SITES.update({"TurnLimit%X" % v: (v, bytes.fromhex(c)) for v, c in TURN_LIMITS})
_T = sorted([(v[0], v[0] + 6) for v in TURN_CONSTS] + [(v, v + 5) for v in TURN_CALLS] + [(v, v + 6) for v, _ in TURN_LIMITS])
assert all(a[1] <= b[0] for a, b in zip(_T, _T[1:]))
assert not [(a, b) for a in _T for b in _ALL + _M if a[0] < b[1] and b[0] < a[1]]
MOVE_CONSTS += TURN_CONSTS

# screeneffects.inl (section 55): the grain shader (relocated operand) and the entries of an effect
SITES["EffectEntry"] = (0xF12586, bytes.fromhex("F74304000000200F8501030000"))
GRAIN_SHADER = (0xA20C59, 0x1EDCEA8)

def check_hud_aspect(h, delta):
    """The call sites and matrix pushes of src/hudaspect.inl, src/shake.inl and src/radarmap.inl, read from those files."""
    import os, re
    d = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src")
    src = "".join(open(os.path.join(d, f), encoding="utf-8").read() for f in ("hudaspect.inl", "shake.inl", "radarmap.inl"))
    def arr(name):
        return [int(x, 16) for x in re.findall(r"0x[0-9A-Fa-f]+", re.search(r"\b%s(?:\[\d*\])\s*=\s*\{(.*?)\};" % name, src, re.S).group(1))]
    bad = 0
    for sites, target in (("VA_UI_MTX_3D_CALLS", 0xCACBD0), ("VA_UI_MTX_FLAG_CALLS", 0xCACC70), ("VA_UI_MTX_ORTHO_CALLS", 0xCACC90),
                          ("VA_UI_SCISSOR_CALLS", 0xF98BF0), ("VA_SHAKE_CALLS", 0xDB1E20), ("VA_WTS_UI_CALLS", 0xD9FA80),
                          ("VA_RADAR_CENTRE_CALLS", 0xD9FAB0), ("VA_RADAR_GRID_CALLS", 0xD9FA80), ("VA_RADAR_ICON_CALLS", 0xD9FA80)):
        for va in arr(sites):
            p = read(h, va + delta, 5)
            if p[0] != 0xE8 or va + 5 + struct.unpack("<i", p[1:])[0] != target:
                bad += 1; print("HudAspect %s 0x%X MISMATCH" % (sites, va))
    for m, t, q, j in zip(arr("VA_UI_MTX"), arr("VA_UI_TEXT_PUSH"), arr("VA_UI_QUAD_PUSH"), arr("kUiQuadJmp")):
        want = b"h" + struct.pack("<I", (m + delta) & 0xFFFFFFFF)
        if read(h, t + delta, 5) != want or read(h, q + delta, 7) != want + bytes([0xEB, j]):
            bad += 1; print("HudAspect push 0x%X / 0x%X MISMATCH" % (t, q))
    print("HudAspect calls %s" % ("OK" if not bad else "MISMATCH"))
    return not bad

def read(h, addr, n):
    buf = ctypes.create_string_buffer(n); got = ctypes.c_size_t()
    if not k32.ReadProcessMemory(h, ctypes.c_void_p(addr), buf, n, ctypes.byref(got)):
        raise OSError(ctypes.get_last_error())
    return buf.raw

exe = sys.argv[1]
si = STARTUPINFO(); si.cb = ctypes.sizeof(si); pi = PROCESS_INFORMATION()
CREATE_SUSPENDED = 0x4
cwd = exe.rsplit("\\", 1)[0] if "\\" in exe else None
if not k32.CreateProcessW(exe, None, None, None, False, CREATE_SUSPENDED, None, cwd, ctypes.byref(si), ctypes.byref(pi)):
    sys.exit("CreateProcess failed %d" % ctypes.get_last_error())
try:
    pbi = PBI()
    ntdll.NtQueryInformationProcess(pi.hProcess, 0, ctypes.byref(pbi), ctypes.sizeof(pbi), None)
    base = struct.unpack("<Q", read(pi.hProcess, pbi.Peb + 0x10, 8))[0]   # 64-bit PEB.ImageBaseAddress
    delta = base - PREFERRED
    print("image base 0x%08X (delta 0x%X)" % (base, delta & 0xFFFFFFFF))
    ts = struct.unpack("<I", read(pi.hProcess, base + struct.unpack("<I", read(pi.hProcess, base + 0x3C, 4))[0] + 8, 4))[0]
    print("TimeDateStamp 0x%08X %s" % (ts, "OK" if ts == 0x52E76F3A else "MISMATCH"))
    ok = True
    # ... and against every other hook of the mod (0x005B1FE8, Armstrong's wreck attack, was hit once)
    _HOOKS = [(n, v, v + max(len(b), 5)) for n, (v, b) in SITES.items() if not n.startswith("Dice")]
    _HIT = [(n, hex(a[0])) for a in _R for n, lo, hi in _HOOKS if a[0] < hi and lo < a[1]]
    assert not _HIT, _HIT
    for name, (va, sig) in SITES.items():
        got = read(pi.hProcess, va + delta, len(sig))
        print("%-8s %s %s" % (name, got.hex(" ").upper(), "OK" if got == sig else "MISMATCH")); ok &= got == sig
    got = struct.unpack("<I", read(pi.hProcess, 0x1656CA0 + delta, 4))[0]   # cTitleStart vtable slot 5
    want = (0x9A7220 + delta) & 0xFFFFFFFF
    print("TitleStartSlot 0x%08X %s" % (got, "OK" if got == want else "MISMATCH")); ok &= got == want
    got = struct.unpack("<I", read(pi.hProcess, 0x165F198 + delta, 4))[0]   # Hw::cPrimFTyuv draw slot (movieaspect.inl)
    want = (0xFA5180 + delta) & 0xFFFFFFFF
    print("MovieYuvSlot 0x%08X %s" % (got, "OK" if got == want else "MISMATCH")); ok &= got == want
    bad = 0
    for va, op, modrm, c in MORE_STEPS:
        bad += read(pi.hProcess, va + delta, 6) != bytes([op, modrm]) + struct.pack("<I", (c + delta) & 0xFFFFFFFF)
    for va, n, sig, rl in MORE_STUBS:
        want = bytearray(sig[:n])
        if rl != 255: want[rl:rl + 4] = struct.pack("<I", (struct.unpack_from("<I", sig, rl)[0] + delta) & 0xFFFFFFFF)
        bad += read(pi.hProcess, va + delta, n) != bytes(want)
    for va in DICE:
        got = read(pi.hProcess, va + delta, 5)
        bad += got[0] != 0xE8 or va + 5 + struct.unpack("<i", got[1:])[0] not in (0xDDE2D0, 0xDDE300)
    print("Tables of timers2.inl: %d sites, %d wrong %s" % (len(MORE_STEPS) + len(MORE_STUBS) + len(DICE), bad, "OK" if not bad else "MISMATCH")); ok &= not bad
    for name, (va, operand0, modrm) in RELOCATED.items():
        got = read(pi.hProcess, va + delta, 6)
        want = bytes([0xD8, modrm]) + struct.pack("<I", (operand0 + delta) & 0xFFFFFFFF)
        print("%-8s %s %s" % (name, got.hex(" ").upper(), "OK" if got == want else "MISMATCH")); ok &= got == want
    flag = struct.unpack("<I", read(pi.hProcess, 0x9A724B + delta, 4))[0] == 0x1B3920C + delta   # skips.inl: the flag of the title eye
    print("EyeFlag", "OK" if flag else "MISMATCH"); ok &= flag
    bad = sum(read(pi.hProcess, va + delta, 6) != bytes([op, m]) + struct.pack("<I", (k + delta) & 0xFFFFFFFF) for va, op, m, k in MOVE_CONSTS)
    print("Constants of movespeed.inl and turnspeed.inl: %d sites, %d wrong %s" % (len(MOVE_CONSTS), bad, "OK" if not bad else "MISMATCH")); ok &= not bad
    bad = 0
    for va, sig, c in MOVE_HOOKS:
        want = sig[:2] + struct.pack("<I", (c + delta) & 0xFFFFFFFF) + sig[6:] if c else sig
        bad += read(pi.hProcess, va + delta, len(sig)) != want
    print("Hooks of movespeed.inl: %d sites, %d wrong %s" % (len(MOVE_HOOKS), bad, "OK" if not bad else "MISMATCH")); ok &= not bad
    bad = [hex(va) for va, x in MOVE_VALUES if read(pi.hProcess, va + delta, 4) != struct.pack("<f", x)]
    print("Values of the constants of movespeed.inl: %d, wrong %s %s" % (len(MOVE_VALUES), bad, "OK" if not bad else "MISMATCH")); ok &= not bad
    for va, k, x in LOCK_BOX:
        got = read(pi.hProcess, va + delta, 6) + read(pi.hProcess, k + delta, 4); want = b"\xD9\x05" + struct.pack("<If", (k + delta) & 0xFFFFFFFF, x)
        print("LockBox 0x%X %s" % (va, "OK" if got == want else "MISMATCH")); ok &= got == want
    for va, k in LOOK_STEPS + WHEEL_TURN + SNAP_REACH:
        got = read(pi.hProcess, va + delta, 6); want = b"\xD9\x05" + struct.pack("<I", (k + delta) & 0xFFFFFFFF)
        print("LookStep 0x%X %s" % (va, "OK" if got == want else "MISMATCH")); ok &= got == want
    got = read(pi.hProcess, CARRY_SLOW[0] + delta, 6)
    want = bytes([0xD9, 0x05]) + struct.pack("<I", (CARRY_SLOW[1] + delta) & 0xFFFFFFFF)
    print("CarrySlow %s %s" % (got.hex(" ").upper(), "OK" if got == want else "MISMATCH")); ok &= got == want
    tint = [struct.unpack("<I", read(pi.hProcess, va + delta, 4))[0] - delta for va in TINT_DRAW_SLOTS]
    print("TintDraw %s %s" % (" ".join("%08X" % v for v in tint), "OK" if tint == [0xCCA890] * 2 else "MISMATCH")); ok &= tint == [0xCCA890] * 2
    good_calls = 0
    for va in RATE_CALLS:
        c = read(pi.hProcess, va + delta, 5)
        good_calls += c[0] == 0xE8 and va + 5 + struct.unpack("<i", c[1:])[0] == 0xE049B0
    print("RateDiv  %d/%d calls -> getRate %s" % (good_calls, len(RATE_CALLS), "OK" if good_calls == len(RATE_CALLS) else "MISMATCH"))
    ok &= good_calls == len(RATE_CALLS)
    good_proj = 0
    for va in PROJ_CALLS:
        c = read(pi.hProcess, va + delta, 5)
        good_proj += c[0] == 0xE8 and va + 5 + struct.unpack("<i", c[1:])[0] == 0xDDCCC0
    print("ProjCall %d/%d calls -> perspective %s" % (good_proj, len(PROJ_CALLS), "OK" if good_proj == len(PROJ_CALLS) else "MISMATCH"))
    ok &= good_proj == len(PROJ_CALLS)
    good_act = 0
    for va in ACTOR_CALLS:
        c = read(pi.hProcess, va + delta, 5)
        good_act += c[0] == 0xE8 and va + 5 + struct.unpack("<i", c[1:])[0] == 0xA8B7F0
    print("DebrisActor %d/%d calls %s" % (good_act, len(ACTOR_CALLS), "OK" if good_act == len(ACTOR_CALLS) else "MISMATCH"))
    ok &= good_act == len(ACTOR_CALLS)
    good_c = 0
    for va, tgt in CORPSE_CALLS.items():
        c = read(pi.hProcess, va + delta, 5)
        good_c += c[0] == 0xE8 and va + 5 + struct.unpack("<i", c[1:])[0] == tgt
    print("Corpse   %d/%d vanish calls %s" % (good_c, len(CORPSE_CALLS), "OK" if good_c == len(CORPSE_CALLS) else "MISMATCH"))
    ok &= good_c == len(CORPSE_CALLS)
    good_p = 0
    for va, tgt in PHOTO_CALLS.items():
        c = read(pi.hProcess, va + delta, 5)
        good_p += c[0] == 0xE8 and va + 5 + struct.unpack("<i", c[1:])[0] == tgt
    print("Photo    %d/%d calls %s" % (good_p, len(PHOTO_CALLS), "OK" if good_p == len(PHOTO_CALLS) else "MISMATCH"))
    ok &= good_p == len(PHOTO_CALLS)
    p = read(pi.hProcess, 0xF97F90 + delta, 5)
    operand = struct.unpack("<I", p[1:])[0]
    good = p[0] == 0xA1 and operand == (0x01F206D4 + delta) & 0xFFFFFFFF
    print("Present  %02X %08X (expect A1 %08X) %s" % (p[0], operand, (0x01F206D4 + delta) & 0xFFFFFFFF, "OK" if good else "MISMATCH"))
    ok &= good
    p = read(pi.hProcess, 0x1436F9E + delta, 6)   # D3DXCreateTextureFromFileInMemoryEx thunk: JMP [iat]
    operand = struct.unpack("<I", p[2:])[0]
    want = (0x015FD378 + delta) & 0xFFFFFFFF
    good = p[:2] == bytes.fromhex("FF25") and operand == want
    print("TexThunk %s (expect FF25 %08X) %s" % (p.hex(" "), want, "OK" if good else "MISMATCH"))
    ok &= good
    p = read(pi.hProcess, 0xAAC310 + delta, 6)   # Em0600 (EXCELSUS) ctor: MOV [ESI], vtable
    want = (0x0167793C + delta) & 0xFFFFFFFF
    good = p[:2] == bytes.fromhex("C706") and struct.unpack("<I", p[2:])[0] == want
    print("Em0600Ctor %s (expect C706 %08X) %s" % (p.hex(" "), want, "OK" if good else "MISMATCH"))
    ok &= good
    got = read(pi.hProcess, GRAIN_SHADER[0] + delta, 5); want = b"\xBE" + struct.pack("<I", (GRAIN_SHADER[1] + delta) & 0xFFFFFFFF)
    print("GrainShader %s" % ("OK" if got == want else "MISMATCH")); ok &= got == want
    ok &= check_hud_aspect(pi.hProcess, delta)
    for va in (0xDB8113, 0xDA8529, 0xA3C7B8):   # culling frustum: the per-frame FOV updates
        c = read(pi.hProcess, va + delta, 5)
        good = c[0] == 0xE8 and va + 5 + struct.unpack("<i", c[1:])[0] == 0xDE59F0
        print("Frustum  %08X %s %s" % (va, c.hex(" "), "OK" if good else "MISMATCH"))
        ok &= good
    for va, head, k in ((0xF2F86C, "DD05", 0x16DF760), (0xF2F8AD, "DC05", 0x16DF750)):   # radial blur mesh, left and right
        c = read(pi.hProcess, va + delta, 6)
        good = c[:2] == bytes.fromhex(head) and struct.unpack("<I", c[2:])[0] == (k + delta) & 0xFFFFFFFF
        print("BlurMesh %08X %s %s" % (va, c.hex(" "), "OK" if good else "MISMATCH"))
        ok &= good
    for va, slot in ((0x1436FC8, 0x15FD350), (0x1436FC2, 0x15FD354), (0x1436FBC, 0x15FD358)):   # XInput import thunks
        c = read(pi.hProcess, va + delta, 6)
        good = c[:2] == bytes.fromhex("FF25") and struct.unpack("<I", c[2:])[0] == (slot + delta) & 0xFFFFFFFF
        print("XInput   %08X %s %s" % (va, c.hex(" "), "OK" if good else "MISMATCH"))
        ok &= good
    for va in (0xDDA360, 0xDDA3B0):   # rumble requests
        c = read(pi.hProcess, va + delta, 5)
        good = c == bytes.fromhex("8B44240450")
        print("Rumble   %08X %s %s" % (va, c.hex(" "), "OK" if good else "MISMATCH"))
        ok &= good
    c = read(pi.hProcess, 0xDDB430 + delta, 5)   # pad poll
    good = c[0] == 0xE8 and 0xDDB430 + 5 + struct.unpack("<i", c[1:])[0] == 0xDDB350
    print("PadPoll  %s %s" % (c.hex(" "), "OK" if good else "MISMATCH"))
    ok &= good
    p = read(pi.hProcess, 0xA52E2B + delta, 5)   # start-up logos: MOV ECX, boot object; logo object set and cleared at +8C
    good = (p[0] == 0xB9 and struct.unpack("<I", p[1:])[0] == (0x01BE9180 + delta) & 0xFFFFFFFF
            and read(pi.hProcess, 0xA52C5E + delta, 6) == bytes.fromhex("89858C000000")
            and read(pi.hProcess, 0xA52D57 + delta, 10) == bytes.fromhex("C7858C00000000000000"))
    print("LogoObj  %s %s" % (p.hex(" "), "OK" if good else "MISMATCH"))
    ok &= good
    for name, va, head, operand0, tail in FULLSCREEN:
        want = bytes.fromhex(head) + struct.pack("<I", (operand0 + delta) & 0xFFFFFFFF) + bytes.fromhex(tail)
        got = read(pi.hProcess, va + delta, len(want))
        print("%-8s %s %s" % (name, got.hex(" ").upper(), "OK" if got == want else "MISMATCH")); ok &= got == want
    p = read(pi.hProcess, 0xF9B776 + delta, 9)   # display mode selection: CMP [ECX*4 + flags], EBX; JE
    want = (0x01F20668 + delta) & 0xFFFFFFFF
    good = p[:3] == bytes.fromhex("391C8D") and struct.unpack("<I", p[3:7])[0] == want and p[7:] == bytes.fromhex("744F")
    print("ModePick %s %s" % (p.hex(" "), "OK" if good else "MISMATCH"))
    ok &= good
    p = read(pi.hProcess, 0xEAE744 + delta, 12)   # eye adaptation: ring index, then CALL lock and CALL unlock
    c1, c2 = read(pi.hProcess, 0xEAE766 + delta, 5), read(pi.hProcess, 0xEAE7E0 + delta, 5)
    good = (p == bytes.fromhex("85C07507B803000000EB0148")
            and c1[0] == 0xE8 and 0xEAE766 + 5 + struct.unpack("<i", c1[1:])[0] == 0xF97440
            and c2[0] == 0xE8 and 0xEAE7E0 + 5 + struct.unpack("<i", c2[1:])[0] == 0xF97510)
    print("EyeAdapt %s %s" % (p.hex(" "), "OK" if good else "MISMATCH"))
    ok &= good
    print("RESULT:", "PASS" if ok else "FAIL")
finally:
    k32.TerminateProcess(pi.hProcess, 0)
    k32.CloseHandle(pi.hThread); k32.CloseHandle(pi.hProcess)
