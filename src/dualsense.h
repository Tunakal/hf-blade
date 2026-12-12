// DualSense over HID (USB and Bluetooth): input, rumble, adaptive triggers, and haptics through the controller's audio device (USB).
// Knows nothing about the game; src/padinput.inl connects the two. See docs/RESEARCH.md section 28.
#pragma once
#include <stdint.h>

namespace ds {

struct Config {
    bool  haptics = true;       // use the voice-coil actuators as audio when the pad is on USB
    float strength = 1.0f;      // haptics and rumble, 0..2
    void (*log)(const char* text) = nullptr;
};

struct State {                  // laid out for XInput by the caller
    uint32_t packet;
    uint16_t buttons;           // XInput button bits
    uint8_t  lt, rt;            // raw, 0..255
    int16_t  lx, ly, rx, ry;
};

struct Trigger {                // the 11 bytes the controller takes
    uint8_t b[11];
    bool operator==(const Trigger& o) const { for (int i = 0; i < 11; ++i) if (b[i] != o.b[i]) return false; return true; }
};
// Positions are zones 0..9 of the trigger's travel, forces 1..8.
Trigger TriggerOff();
Trigger TriggerFeedback(int position, int strength);             // constant resistance from "position" on
Trigger TriggerWeapon(int start, int end, int strength);         // a wall that gives way: start 2..7, end start+1..8
Trigger TriggerVibration(int position, int amplitude, int hz);   // the trigger itself buzzes

Trigger TriggerGallop(int start, int end, int foot1, int foot2, int hz);   // two uneven steps per cycle: start 0..8, end ..9, feet 0..6 and 1..7

enum Voice { kThump, kHum, kSlash, kDive, kClang };

void Start(const Config& cfg);          // starts the worker thread; safe from DllMain
bool Connected();
bool Read(State* out);                  // false when no controller is connected
bool HapticsActive();                   // the audio path is running (USB)
void SetActive(bool active);            // false: the pad is not used (another controller plays, or the game is in the background)
void SetTriggers(const Trigger& left, const Trigger& right);
void SetRumble(uint8_t heavy, uint8_t light);                    // used when the audio path is not running
// Plays one haptic effect. amp 0..1, seconds, pan -1 (left) .. 1 (right). endAmp: where a kHum ends.
void Play(Voice v, float amp, float endAmp, float seconds, float pan);
void Shutdown();                        // process exit: lets go of the triggers

}   // namespace ds
