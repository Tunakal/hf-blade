// Tries the DualSense layer without the game: prints the buttons, then plays every trigger effect and haptic voice in turn.
// cl /nologo /O2 /MT /EHsc /W4 /Fobuild\ tests\dualsense_test.cpp src\dualsense.cpp /Febuild\dualsense_test.exe /link setupapi.lib hid.lib ole32.lib
#include <windows.h>
#include <stdio.h>
#include "../src/dualsense.h"

static void Wait(const char* what, int ms)
{
    printf("%s\n", what);
    fflush(stdout);
    ds::State s = {}, last = {};
    for (int t = 0; t < ms; t += 20) {
        ds::SetActive(true);
        if (ds::Read(&s) && (s.buttons != last.buttons || abs(s.lt - last.lt) > 60 || abs(s.rt - last.rt) > 60)) {
            printf("   buttons %04X  L2 %3u  R2 %3u  left %6d %6d  right %6d %6d\n", s.buttons, s.lt, s.rt, s.lx, s.ly, s.rx, s.ry);
            fflush(stdout);
            last = s;
        }
        Sleep(20);
    }
}

int main(int argc, char**)
{
    ds::Config cfg;
    cfg.log = [](const char* t) { printf("[%s]\n", t); fflush(stdout); };
    ds::Start(cfg);
    for (int i = 0; i < 50 && !ds::Connected(); ++i) Sleep(100);
    if (!ds::Connected()) { printf("no DualSense\n"); return 1; }
    Wait("connected, waiting for the audio path", 2500);
    printf("audio haptics: %s\n", ds::HapticsActive() ? "yes" : "no");
    if (argc > 1) { ds::Shutdown(); return 0; }   // any argument: connection check only

    ds::SetTriggers(ds::TriggerWeapon(2, 4, 7), ds::TriggerFeedback(1, 2));
    Wait("1. L2: hard wall that gives way. R2: light resistance", 6000);
    ds::SetTriggers(ds::TriggerWeapon(2, 4, 3), ds::TriggerGallop(0, 9, 2, 4, 3));
    Wait("2. L2: soft wall. R2: running (gallop)", 6000);
    ds::SetTriggers(ds::TriggerVibration(0, 3, 7), ds::TriggerVibration(0, 7, 45));
    Wait("3. L2: low fuel pulse. R2: the cut jolt, held", 6000);
    ds::SetTriggers(ds::TriggerOff(), ds::TriggerOff());
    if (ds::HapticsActive()) {
        for (int i = 0; i < 3; ++i) { ds::Play(ds::kThump, 1.0f, 0, 0.25f, 0); Wait("4. hit", 700); }
        for (int i = 0; i < 6; ++i) { ds::Play(ds::kSlash, 0.9f, 0, 0.09f, i & 1 ? 0.8f : -0.8f); Wait("5. cut, crossing hands", 400); }
        ds::Play(ds::kDive, 0.7f, 0, 0.28f, 0); Wait("6. Blade Mode starts", 1200);
        ds::Play(ds::kHum, 0.6f, 0.0f, 1.5f, 0); Wait("7. long rumble, fading", 2000);
    } else { ds::SetRumble(200, 80); Wait("4. plain rumble", 1000); ds::SetRumble(0, 0); Wait("", 200); }
    ds::Shutdown();
    printf("done\n");
    return 0;
}
