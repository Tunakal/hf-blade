// HF Blade: the photo-mode menu (photoui.cpp, Dear ImGui with the DX9 backend).
// photomode.inl owns the camera and time state and fills Model and Input once per frame; the menu
// edits Model and leaves one-shot requests in it. Everything here runs on the thread that calls Present.
#pragma once

namespace pui {

enum Tab { kTabCamera, kTabTime, kTabView, kTabKeys, kTabCount };
enum Grid { kGridOff, kGridThirds, kGridGolden, kGridCross, kGridCount };
enum Box { kBoxOff, kBox239, kBox185, kBox45, kBox11, kBoxCount };
static const int kSlowCount = 4;
static const int kSlowPct[kSlowCount] = { 5, 10, 25, 50 };
static const int kSlots = 3;

struct Model {
    // Values the menu shows and may change.
    float fovDeg = 50.0f, rollDeg = 0.0f;
    int   speedCm = 400;          // free-camera speed, cm/s
    int   sensPct = 100;          // mouse look speed, percent
    bool  invertY = false;
    bool  orbit = false;          // turn around the point the game camera aimed at
    bool  slotUsed[kSlots] = {};
    bool  slowMo = false;         // world runs slowed instead of frozen
    int   slowIdx = 2;            // index into kSlowPct
    bool  gameHud = false;
    bool  hints = true;
    int   grid = kGridOff, box = kBoxOff;
    bool  mouse = true;           // mouse look available (mouse poll hooked)
    // One-shot requests from the menu; photomode.inl clears them.
    bool  reqStep = false, reqResetLens = false, reqResetCam = false, reqPortrait = false;
    int   reqSave = -1, reqLoad = -1;
};

struct Input {
    float dt = 0.0f;
    bool  menu = false;           // panel visible
    bool  cursor = false;         // the mouse drives the pointer (menu visible and RMB not held)
    float mouseDx = 0.0f, mouseDy = 0.0f;
    bool  lmb = false;
    bool  usingPad = false;       // last input came from the controller: show its hints
    // Menu navigation, already edge-detected (with repeat for the arrows / d-pad).
    bool  up = false, down = false, left = false, right = false, activate = false, tabPrev = false, tabNext = false;
};

// Builds and draws one frame into the back buffer. device is the game's IDirect3DDevice9.
void Draw(void* device, const Input& in, Model& m);

// Replaces the game's call to IDirect3DDevice9::Reset (stdcall, same arguments): frees our
// default-pool resources first, as Reset requires.
long __stdcall ResetHook(void* device, void* params);

} // namespace pui
