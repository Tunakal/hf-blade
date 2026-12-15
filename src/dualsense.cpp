// DualSense over HID. Report layouts: Linux drivers/hid/hid-playstation.c (Sony). Trigger effect bytes: Nielk1's public
// description of the controller's effect modes (gist 6d54cc2c00d2201ccb8c2720ad7538db).
#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "dualsense.h"

namespace ds {
namespace {

const USHORT kVid = 0x054C, kPidDualSense = 0x0CE6, kPidEdge = 0x0DF2;
const int kCommon = 47;                         // the part USB and Bluetooth output reports share

Config            g_cfg;
SRWLOCK           g_lock = SRWLOCK_INIT;        // guards everything in this block
State             g_state = {};
volatile bool     g_connected = false, g_bt = false;   // also read without the lock (audio thread, Connected)
bool              g_active = false;
ULONGLONG         g_activeAt = 0;               // the game must keep saying so: it stops while its window is not in front
Trigger           g_left = {}, g_right = {};
uint8_t           g_heavy = 0, g_light = 0;

volatile bool     g_audioOn = false;
HANDLE            g_wake = nullptr;             // output changed
HANDLE            g_dev = INVALID_HANDLE_VALUE; // worker thread only, except in Shutdown
USHORT            g_outLen = 0;
uint8_t           g_seq = 0;

void Log(const char* fmt, ...)
{
    if (!g_cfg.log) return;
    char t[400];
    va_list a;
    va_start(a, fmt);
    _vsnprintf_s(t, _TRUNCATE, fmt, a);
    va_end(a);
    g_cfg.log(t);
}

struct Guard {
    Guard() { AcquireSRWLockExclusive(&g_lock); }
    ~Guard() { ReleaseSRWLockExclusive(&g_lock); }
};

uint32_t Crc32(uint8_t seed, const uint8_t* p, size_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    const auto step = [&c](uint8_t b) { c ^= b; for (int i = 0; i < 8; ++i) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1))); };
    step(seed);
    for (size_t i = 0; i < n; ++i) step(p[i]);
    return ~c;
}

// ---- output ---------------------------------------------------------------------------------------------------------

struct Output {
    Trigger left, right;
    uint8_t heavy, light;
    bool    rumble;             // false: the actuators belong to the audio path
    bool operator==(const Output& o) const
    {
        return left == o.left && right == o.right && heavy == o.heavy && light == o.light && rumble == o.rumble;
    }
};

Output WantedOutput()
{
    Guard guard;
    Output o;
    o.rumble = !g_audioOn;
    const bool active = g_active && GetTickCount64() - g_activeAt < 500;
    if (active) { o.left = g_left; o.right = g_right; } else { o.left = o.right = TriggerOff(); }
    o.heavy = active && o.rumble ? g_heavy : 0;
    o.light = active && o.rumble ? g_light : 0;
    return o;
}

bool WriteReport(const Output& o, bool bt, DWORD timeoutMs)
{
    uint8_t buf[1024] = {};
    uint8_t* c;
    if (bt) {
        buf[0] = 0x31;
        buf[1] = uint8_t(g_seq << 4);
        g_seq = (g_seq + 1) & 15;
        buf[2] = 0x10;
        c = buf + 3;
    } else {
        buf[0] = 0x02;
        c = buf + 1;
    }
    c[0] = 0x04 | 0x08;                         // both triggers
    if (o.rumble) { c[0] |= 0x01 | 0x02; c[2] = o.light; c[3] = o.heavy; }
    memcpy(c + 10, o.right.b, 11);
    memcpy(c + 21, o.left.b, 11);
    if (bt) {
        const uint32_t crc = Crc32(0xA2, buf, 74);
        memcpy(buf + 74, &crc, 4);
    }
    DWORD len = bt ? 78 : 1 + kCommon;
    if (len < g_outLen && g_outLen <= sizeof buf) len = g_outLen;   // the Windows HID stack wants the full report length
    OVERLAPPED ov = {};
    ov.hEvent = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    if (!ov.hEvent) return false;
    DWORD done = 0;
    bool ok = WriteFile(g_dev, buf, len, &done, &ov) != 0;
    if (!ok && GetLastError() == ERROR_IO_PENDING) {
        if (WaitForSingleObject(ov.hEvent, timeoutMs) == WAIT_OBJECT_0) ok = GetOverlappedResult(g_dev, &ov, &done, FALSE) != 0;
        else { CancelIoEx(g_dev, &ov); GetOverlappedResult(g_dev, &ov, &done, TRUE); }
    }
    CloseHandle(ov.hEvent);
    return ok;
}

// ---- input ----------------------------------------------------------------------------------------------------------

int16_t Axis(uint8_t v, bool invert)
{
    int x = (int(v) - 128) * 256 + (v > 128 ? int(v - 128) * 2 : 0);    // 0 -> -32768, 128 -> 0, 255 -> 32766
    if (invert) x = -x;
    return int16_t(x > 32767 ? 32767 : x < -32768 ? -32768 : x);
}

void Parse(const uint8_t* r, DWORD n, bool bt)
{
    const uint8_t* p;
    uint8_t lt, rt, b0, b1, b2;
    if (!bt && r[0] == 0x01 && n >= 11) { p = r + 1; lt = p[4]; rt = p[5]; b0 = p[7]; b1 = p[8]; b2 = p[9]; }
    else if (bt && r[0] == 0x31 && n >= 12) { p = r + 2; lt = p[4]; rt = p[5]; b0 = p[7]; b1 = p[8]; b2 = p[9]; }
    else if (bt && r[0] == 0x01 && n >= 10) { p = r + 1; b0 = p[4]; b1 = p[5]; b2 = p[6]; lt = p[7]; rt = p[8]; }   // before the full reports start
    else return;

    static const uint8_t kHat[16] = { 1, 1 | 8, 8, 8 | 2, 2, 2 | 4, 4, 4 | 1, 0, 0, 0, 0, 0, 0, 0, 0 };   // up 1, down 2, left 4, right 8
    uint16_t b = kHat[b0 & 15];
    if (b0 & 0x10) b |= 0x4000;                 // square   -> X
    if (b0 & 0x20) b |= 0x1000;                 // cross    -> A
    if (b0 & 0x40) b |= 0x2000;                 // circle   -> B
    if (b0 & 0x80) b |= 0x8000;                 // triangle -> Y
    if (b1 & 0x01) b |= 0x0100;                 // L1
    if (b1 & 0x02) b |= 0x0200;                 // R1
    if ((b1 & 0x10) || (b2 & 0x02)) b |= 0x0020;   // CREATE or the touchpad click -> BACK
    if (b1 & 0x20) b |= 0x0010;                 // OPTIONS  -> START
    if (b1 & 0x40) b |= 0x0040;                 // L3
    if (b1 & 0x80) b |= 0x0080;                 // R3

    Guard guard;
    State s = g_state;
    s.buttons = b; s.lt = lt; s.rt = rt;
    s.lx = Axis(p[0], false); s.ly = Axis(p[1], true);
    s.rx = Axis(p[2], false); s.ry = Axis(p[3], true);
    if (memcmp(&s, &g_state, sizeof s) != 0) { ++s.packet; g_state = s; }
}

bool OpenPad(bool* bt, USHORT* inLen)
{
    GUID hid;
    HidD_GetHidGuid(&hid);
    HDEVINFO set = SetupDiGetClassDevsW(&hid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return false;
    bool found = false;
    SP_DEVICE_INTERFACE_DATA itf = { sizeof itf };
    for (DWORD i = 0; !found && SetupDiEnumDeviceInterfaces(set, nullptr, &hid, i, &itf); ++i) {
        alignas(8) uint8_t mem[1024];
        auto* det = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(mem);
        det->cbSize = sizeof *det;
        if (!SetupDiGetDeviceInterfaceDetailW(set, &itf, det, sizeof mem, nullptr, nullptr)) continue;
        // No access first: only the attributes are read from devices that are not ours.
        HANDLE q = CreateFileW(det->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (q == INVALID_HANDLE_VALUE) continue;
        HIDD_ATTRIBUTES at = { sizeof at };
        const bool ours = HidD_GetAttributes(q, &at) && at.VendorID == kVid && (at.ProductID == kPidDualSense || at.ProductID == kPidEdge);
        CloseHandle(q);
        if (!ours) continue;
        HANDLE h = CreateFileW(det->DevicePath, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                               OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            static bool once = false;
            if (!once) { once = true; Log("DualSense: found, but it cannot be opened (error %lu). Another program may hold it.", GetLastError()); }
            continue;
        }
        PHIDP_PREPARSED_DATA pp = nullptr;
        HIDP_CAPS caps = {};
        if (HidD_GetPreparsedData(h, &pp)) { HidP_GetCaps(pp, &caps); HidD_FreePreparsedData(pp); }
        if (caps.UsagePage != 1 || caps.Usage != 5 || caps.InputReportByteLength < 64) { CloseHandle(h); continue; }
        *bt = caps.InputReportByteLength != 64;
        *inLen = caps.InputReportByteLength;
        g_outLen = caps.OutputReportByteLength;
        if (*bt) {                              // reading the calibration switches the pad to its full reports
            uint8_t f[64] = { 0x05 };
            HidD_GetFeature(h, f, 41);
        }
        g_dev = h;
        found = true;
        Log("DualSense: connected over %s (product %04X, reports %u/%u bytes).", *bt ? "Bluetooth" : "USB", at.ProductID,
            caps.InputReportByteLength, caps.OutputReportByteLength);
    }
    SetupDiDestroyDeviceInfoList(set);
    return found;
}

void RunPad(bool bt, USHORT inLen)
{
    uint8_t in[1024];
    OVERLAPPED ov = {};
    ov.hEvent = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    if (!ov.hEvent || inLen > sizeof in) { if (ov.hEvent) CloseHandle(ov.hEvent); return; }
    Output sent = {};
    bool first = true, pending = false;
    ULONGLONG lastWrite = 0, lastInput = GetTickCount64();
    int fails = 0;
    for (;;) {
        if (!pending) {
            ResetEvent(ov.hEvent);
            if (!ReadFile(g_dev, in, inLen, nullptr, &ov) && GetLastError() != ERROR_IO_PENDING) break;
            pending = true;
        }
        HANDLE h[2] = { ov.hEvent, g_wake };
        const DWORD w = WaitForMultipleObjects(2, h, FALSE, 50);
        if (w == WAIT_OBJECT_0) {
            DWORD n = 0;
            if (!GetOverlappedResult(g_dev, &ov, &n, FALSE)) { pending = false; break; }
            pending = false;
            Parse(in, n, bt);
            lastInput = GetTickCount64();
            if (!g_connected) { Guard guard; g_connected = true; }
        } else if (GetTickCount64() - lastInput > 3000) break;     // Bluetooth pads go quiet before Windows drops them

        const Output want = WantedOutput();
        const ULONGLONG now = GetTickCount64();
        if ((first || !(want == sent)) && now - lastWrite >= (bt ? 15u : 4u)) {
            lastWrite = now;
            if (WriteReport(want, bt, 100)) { sent = want; first = false; fails = 0; }
            else if (++fails == 1) Log("DualSense: output report refused (error %lu).", GetLastError());
            else if (fails > 20) break;
        }
    }
    if (pending) { DWORD n; CancelIoEx(g_dev, &ov); GetOverlappedResult(g_dev, &ov, &n, TRUE); }
    CloseHandle(ov.hEvent);
}

DWORD WINAPI PadThread(LPVOID)
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    for (;;) {
        bool bt = false;
        USHORT inLen = 0;
        if (OpenPad(&bt, &inLen)) {
            { Guard guard; g_bt = bt; }
            RunPad(bt, inLen);
            HANDLE h;
            {   // a pad that comes back starts quiet: the game may have stopped its rumble while it was gone
                Guard guard;
                g_connected = false; g_state = {}; h = g_dev; g_dev = INVALID_HANDLE_VALUE;
                g_heavy = g_light = 0; g_left = g_right = TriggerOff();
            }
            CloseHandle(h);
            Log("DualSense: disconnected.");
        }
        Sleep(1500);
    }
}

// ---- haptics: the pad's audio device has four channels; 3 and 4 are the left and right actuators -----------------------

struct Note { Voice v; float amp, end, len, pan; };
Note          g_ring[64];
volatile LONG g_ringHead = 0;                   // written under g_lock
volatile LONG g_ringTail = 0;                   // audio thread; Play reads it

struct Playing { Note n; float t, phase, phase2, lp; bool on; };
Playing  g_voices[12];
uint32_t g_noise = 0x1234567;

float Noise() { g_noise = g_noise * 1664525u + 1013904223u; return int32_t(g_noise) / 2147483648.0f; }

// One sample of a voice, before panning. "dt" is one sample in seconds.
float Sample(Playing& p, float dt)
{
    const float t = p.t, len = p.n.len, x = t / len;
    const float rise = p.n.v == kSlash ? 0.0004f : 0.002f, attack = t < rise ? t / rise : 1.0f;
    float hz = 0, out = 0;
    switch (p.n.v) {
    case kThump: {                              // a hit: short click on top of a falling low tone
        hz = 60.0f + 110.0f * expf(-t * 45.0f);
        out = sinf(p.phase) * expf(-3.5f * x) + 0.45f * sinf(p.phase2) * expf(-t * 160.0f);
        p.phase2 += 6.2831853f * 260.0f * dt;
        break;
    }
    case kHum: {                                // what the game holds for longer: two close tones that beat
        const float release = len - t < 0.05f ? (len - t) / 0.05f : 1.0f;
        hz = 58.0f;
        out = (0.65f * sinf(p.phase) + 0.35f * sinf(p.phase2)) * release * (1.0f + (p.n.end / (p.n.amp > 0.01f ? p.n.amp : 0.01f) - 1.0f) * x);
        p.phase2 += 6.2831853f * 71.0f * dt;
        break;
    }
    case kSlash: {                              // a blade going through: one hard snap, then a hiss too short to be a buzz
        hz = 190.0f + 260.0f * expf(-t * 220.0f);
        p.lp += (Noise() - p.lp) * 0.25f;
        out = 1.7f * cosf(p.phase) * expf(-t * 120.0f) + 0.6f * p.lp * (1.0f - x) * (1.0f - x);
        break;
    }
    case kClang: {                              // a bullet off the blade: hard edge, then a short metallic ring
        hz = 170.0f;
        out = 0.8f * sinf(p.phase) * expf(-5.0f * x) + 0.7f * sinf(p.phase2) * expf(-3.0f * x) + 1.2f * Noise() * expf(-t * 400.0f);
        p.phase2 += 6.2831853f * 310.0f * dt;
        break;
    }
    case kDive:                                 // Blade Mode starts: the pitch sinks with the world
        hz = 45.0f + 120.0f * (1.0f - x) * (1.0f - x);
        out = sinf(p.phase) * sinf(3.14159265f * (x < 0.15f ? x / 0.3f : 0.5f + (x - 0.15f) / 1.7f));
        break;
    }
    p.phase += 6.2831853f * hz * dt;
    if (p.phase > 6.2831853f) p.phase -= 6.2831853f;
    if (p.phase2 > 6.2831853f) p.phase2 -= 6.2831853f;
    return out * attack * p.n.amp;
}

void Mix(float* out, UINT32 frames, int channels, float rate)
{
    memset(out, 0, sizeof(float) * frames * channels);
    while (g_ringTail != g_ringHead) {
        const Note n = g_ring[g_ringTail & 63];
        MemoryBarrier();
        ++g_ringTail;
        int slot = 0;
        for (int i = 0; i < (int)_countof(g_voices); ++i) {
            if (!g_voices[i].on) { slot = i; break; }
            if (g_voices[i].t / g_voices[i].n.len > g_voices[slot].t / g_voices[slot].n.len) slot = i;
        }
        if (n.v == kHum)                        // a new hum replaces the old one, as a new rumble does in the game
            for (int i = 0; i < (int)_countof(g_voices); ++i)
                if (g_voices[i].on && g_voices[i].n.v == kHum) {
                    g_voices[i].n.amp = n.amp; g_voices[i].n.end = n.end;
                    g_voices[i].n.len = n.len + 0.01f; g_voices[i].t = 0.01f; slot = -1;
                    break;
                }
        if (slot >= 0) { g_voices[slot] = {}; g_voices[slot].n = n; g_voices[slot].on = true; }
    }
    const float dt = 1.0f / rate, gain = g_cfg.strength;
    for (Playing& p : g_voices) {
        if (!p.on) continue;
        for (UINT32 i = 0; i < frames; ++i) {
            const float s = Sample(p, dt) * gain;
            float pan = p.n.pan;
            if (p.n.v == kSlash) pan = p.n.pan * 2.0f * p.t / p.n.len;              // the snap is in both hands, the hiss leaves to one side
            out[i * channels + 2] += s * (pan > 0 ? 1.0f - pan : 1.0f);
            out[i * channels + 3] += s * (pan < 0 ? 1.0f + pan : 1.0f);
            p.t += dt;
            if (p.t >= p.n.len) { p.on = false; break; }
        }
    }
    for (UINT32 i = 0; i < frames; ++i)
        for (int c = 2; c < 4; ++c) { float& s = out[i * channels + c]; s = tanhf(s); }
}

// The pad's own speakers endpoint: the device path in its properties names the USB device.
IMMDevice* FindEndpoint(IMMDeviceEnumerator* en)
{
    static const PROPERTYKEY kPath = { { 0xb3f8fa53, 0x0004, 0x438e, { 0x90, 0x03, 0x51, 0xa4, 0x6e, 0x13, 0x9b, 0xfc } }, 2 };
    IMMDeviceCollection* all = nullptr;
    if (FAILED(en->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &all))) return nullptr;
    UINT n = 0;
    all->GetCount(&n);
    IMMDevice* hit = nullptr;
    for (UINT i = 0; i < n && !hit; ++i) {
        IMMDevice* d = nullptr;
        IPropertyStore* ps = nullptr;
        if (FAILED(all->Item(i, &d))) continue;
        if (SUCCEEDED(d->OpenPropertyStore(STGM_READ, &ps))) {
            PROPVARIANT v;
            PropVariantInit(&v);
            if (SUCCEEDED(ps->GetValue(kPath, &v)) && v.vt == VT_LPWSTR && v.pwszVal) {
                wchar_t up[512];
                wcsncpy_s(up, v.pwszVal, _TRUNCATE);
                _wcsupr_s(up);
                if (wcsstr(up, L"VID_054C&PID_0CE6") || wcsstr(up, L"VID_054C&PID_0DF2")) { hit = d; d = nullptr; }
            }
            PropVariantClear(&v);
            ps->Release();
        }
        if (d) d->Release();
    }
    all->Release();
    return hit;
}

// Returns when the stream ends (pad unplugged). True if it ran.
bool RunAudio(IMMDevice* dev)
{
    IAudioClient* ac = nullptr;
    IAudioRenderClient* rc = nullptr;
    WAVEFORMATEX* wf = nullptr;
    HANDLE ev = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    bool ran = false;
    static bool told = false;
    UINT32 size = 0;
    HRESULT hr = dev->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&ac));
    if (SUCCEEDED(hr)) hr = ac->GetMixFormat(&wf);
    if (SUCCEEDED(hr)) {
        const bool isFloat = wf->wBitsPerSample == 32 && (wf->wFormatTag == WAVE_FORMAT_IEEE_FLOAT || (wf->wFormatTag == WAVE_FORMAT_EXTENSIBLE &&
            reinterpret_cast<WAVEFORMATEXTENSIBLE*>(wf)->SubFormat.Data1 == WAVE_FORMAT_IEEE_FLOAT));
        if (!isFloat || wf->nChannels < 4) {
            if (!told) Log("DualSense: its audio device runs with %u channels, %u bits; haptics need 4. Plain rumble is used.", wf->nChannels, wf->wBitsPerSample);
            told = true;
            hr = E_FAIL;
        }
    }
    if (SUCCEEDED(hr)) hr = ac->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK, 200000, 0, wf, nullptr);
    if (SUCCEEDED(hr)) hr = ac->GetBufferSize(&size);
    if (SUCCEEDED(hr)) hr = ac->SetEventHandle(ev);
    if (SUCCEEDED(hr)) hr = ac->GetService(__uuidof(IAudioRenderClient), reinterpret_cast<void**>(&rc));
    if (SUCCEEDED(hr)) hr = ac->Start();
    if (SUCCEEDED(hr)) {
        ran = true;
        Log("DualSense: haptics on (%u channels, %lu Hz).", wf->nChannels, wf->nSamplesPerSec);
        for (Playing& p : g_voices) p.on = false;
        g_ringTail = g_ringHead;
        g_audioOn = true;
        SetEvent(g_wake);
        while (g_connected && !g_bt) {
            if (WaitForSingleObject(ev, 500) != WAIT_OBJECT_0) break;
            UINT32 pad = 0;
            if (FAILED(ac->GetCurrentPadding(&pad))) break;
            const UINT32 n = size - pad;
            BYTE* p = nullptr;
            if (!n) continue;
            if (FAILED(rc->GetBuffer(n, &p))) break;
            Mix(reinterpret_cast<float*>(p), n, wf->nChannels, float(wf->nSamplesPerSec));
            if (FAILED(rc->ReleaseBuffer(n, 0))) break;
        }
        g_audioOn = false;
        SetEvent(g_wake);
        ac->Stop();
        Log("DualSense: haptics off.");
    } else if (!told) { told = true; Log("DualSense: its audio device could not be opened (0x%08lX). Plain rumble is used.", hr); }
    if (rc) rc->Release();
    if (ac) ac->Release();
    if (wf) CoTaskMemFree(wf);
    if (ev) CloseHandle(ev);
    return ran;
}

DWORD WINAPI AudioThread(LPVOID)
{
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 0;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&en)))) return 0;
    for (;;) {
        Sleep(1000);
        if (!g_connected || g_bt) continue;
        if (IMMDevice* d = FindEndpoint(en)) { RunAudio(d); d->Release(); }
    }
}

}   // namespace

// ---- trigger effects ------------------------------------------------------------------------------------------------

Trigger TriggerOff() { return { { 0x05 } }; }

static Trigger Zones(uint8_t mode, int position, int force)
{
    if (force <= 0 || position > 9) return TriggerOff();
    if (position < 0) position = 0;
    if (force > 8) force = 8;
    uint32_t active = 0, forces = 0;
    for (int i = position; i < 10; ++i) { active |= 1u << i; forces |= uint32_t(force - 1) << (3 * i); }
    return { { mode, uint8_t(active), uint8_t(active >> 8), uint8_t(forces), uint8_t(forces >> 8), uint8_t(forces >> 16), uint8_t(forces >> 24) } };
}

Trigger TriggerFeedback(int position, int strength) { return Zones(0x21, position, strength); }

Trigger TriggerVibration(int position, int amplitude, int hz)
{
    Trigger t = Zones(0x26, position, amplitude);
    if (t.b[0] == 0x26) t.b[9] = uint8_t(hz);
    return t;
}

Trigger TriggerWeapon(int start, int end, int strength)
{
    if (strength <= 0) return TriggerOff();
    if (strength > 8) strength = 8;
    if (start < 2) start = 2;
    if (start > 7) start = 7;
    if (end <= start) end = start + 1;
    if (end > 8) end = 8;
    const uint32_t z = (1u << start) | (1u << end);
    return { { 0x25, uint8_t(z), uint8_t(z >> 8), uint8_t(strength - 1) } };
}

Trigger TriggerGallop(int start, int end, int foot1, int foot2, int hz)
{
    const uint32_t z = (1u << start) | (1u << end);
    return { { 0x23, uint8_t(z), uint8_t(z >> 8), uint8_t((foot2 & 7) | ((foot1 & 7) << 3)), uint8_t(hz) } };
}

// ---- interface ------------------------------------------------------------------------------------------------------

void Start(const Config& cfg)
{
    g_cfg = cfg;
    g_left = g_right = TriggerOff();
    g_wake = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    if (HANDLE t = CreateThread(nullptr, 0, PadThread, nullptr, 0, nullptr)) CloseHandle(t);
    if (cfg.haptics)
        if (HANDLE t = CreateThread(nullptr, 0, AudioThread, nullptr, 0, nullptr)) CloseHandle(t);
}

bool Connected() { return g_connected; }
bool HapticsActive() { return g_audioOn; }

bool Read(State* out)
{
    Guard guard;
    if (!g_connected) return false;
    *out = g_state;
    return true;
}

void SetActive(bool active)
{
    { Guard guard; g_activeAt = GetTickCount64(); if (g_active == active) return; g_active = active; }
    SetEvent(g_wake);
}

void SetTriggers(const Trigger& left, const Trigger& right)
{
    { Guard guard; if (g_left == left && g_right == right) return; g_left = left; g_right = right; }
    SetEvent(g_wake);
}

void SetRumble(uint8_t heavy, uint8_t light)
{
    const auto scale = [](uint8_t v) { const float f = v * g_cfg.strength; return uint8_t(f > 255.0f ? 255.0f : f); };
    heavy = scale(heavy);
    light = scale(light);
    { Guard guard; if (g_heavy == heavy && g_light == light) return; g_heavy = heavy; g_light = light; }
    SetEvent(g_wake);
}

void Play(Voice v, float amp, float endAmp, float seconds, float pan)
{
    if (!g_audioOn || seconds < 0.005f || amp <= 0.0f) return;
    Guard guard;
    if (!g_active || g_ringHead - g_ringTail >= 60) return;
    g_ring[g_ringHead & 63] = { v, amp, endAmp, seconds, pan };
    MemoryBarrier();
    ++g_ringHead;
}

void Shutdown()     // DLL_PROCESS_DETACH: the other threads are gone, maybe while holding the lock, so no lock here
{
    if (g_dev == INVALID_HANDLE_VALUE) return;
    const Output off = { TriggerOff(), TriggerOff(), 0, 0, true };
    WriteReport(off, g_bt, 50);
}

}   // namespace ds
