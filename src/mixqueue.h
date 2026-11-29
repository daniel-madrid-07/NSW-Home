#pragma once
// How much sound the Windows mixer keeps queued at the device (main.cpp,
// MixRun). Kept apart, free of Windows, so tools/crackle_test can drive the
// very same rules against a simulated late device.
//
// Issue #13: with a fixed 40 ms queue, a mixer thread or a driver late by more
// than about 30 ms (waveOut runs emulated over the shared engine; HDMI audio
// on some GPUs answers in bursts) let the device run dry in the middle of a
// sound: a hard step to zero and back, heard as crackling while browsing.
//
// Now the queue is made of short buffers and its depth adapts: it starts at
// kMinQueued buffers (the old 30 ms latency), and every time the device ran
// dry, or was about to, it grows, up to kMaxQueued. A device that keeps time
// keeps the short queue; one that is late now and then gets the margin it
// needs, and after a long calm the queue shrinks back a step at a time.
// When the device did run dry, the next buffer fades in instead of jumping
// straight back to the middle of a sound.
//
// Issue #13, second part: the first sound after the stream is (re)opened (at
// launch, back from another program, after a game) crackled on HDMI. An HDMI
// sink drops or ramps the first tens of milliseconds of a new stream while it
// locks on. So the stream is warmed: opened playing silence as soon as the
// menu is in front, before any sound is asked for. And when a sound must open
// it after all, it starts kLeadInFrames into the new stream and rises over
// kRiseFrames instead of starting in its very first sample.

#include <vector>

namespace mixq {

constexpr int kChunk = 240;          // frames per buffer: 5 ms at 48 kHz
constexpr int kMinQueued = 6;        // 30 ms
constexpr int kMaxQueued = 24;       // 120 ms
constexpr int kGrowEmpty = 6;        // the device ran dry: +30 ms
constexpr int kGrowLow = 2;          // at most kLowQueued left: +10 ms
constexpr int kLowQueued = 1;
constexpr double kCalmMs = 3000;     // this long without trouble: one buffer less
constexpr int kFadeInFrames = 48;    // 1 ms

// 100 ms of silence before a sound that opens the stream: HDMI sinks lose
// 20-100 ms while locking on, so this covers the common case; it is the
// delay of that one sound, and with warming a sound rarely opens the stream.
constexpr int kLeadInFrames = 4800;
constexpr int kRiseFrames = 120;     // 2.5 ms fade-in of a sound that opens the stream
// The stream is let go this long after the last sound or warm-up, sooner
// behind another program (a game may want the device for itself). It is not
// kept open for ever in front: silence costs ~0% CPU, but an open stream keeps
// the audio engine and the HDMI link awake and blocks the PC's idle sleep.
constexpr double kIdleCloseMs = 15000, kIdleBehindMs = 1000;

inline bool IdleClose(double now, double lastUse, bool front) { return now - lastUse > (front ? kIdleCloseMs : kIdleBehindMs); }

// The voices waiting when a sound opens the stream: each starts after the
// lead-in and rises in.
template <class V> void ColdStart(std::vector<V>& voices) {
    for (V& v : voices)
        if (v.pos == 0) {
            v.wait += kLeadInFrames;
            v.rise = kRiseFrames;
        }
}

struct Policy {
    int target = kMinQueued;
    double calmSince = 0;
    void Start(double now) { calmSince = now; } // stream opened (target is kept)
    // Called before each refill with the buffers still queued at the device.
    // True when the device ran dry: the next buffer should fade in.
    bool Observe(int queued, double now) {
        if (queued <= 0 || queued <= kLowQueued) {
            target += queued <= 0 ? kGrowEmpty : kGrowLow;
            if (target > kMaxQueued) target = kMaxQueued;
            calmSince = now;
            return queued <= 0;
        }
        if (now - calmSince >= kCalmMs) {
            if (target > kMinQueued) target--;
            calmSince = now;
        }
        return false;
    }
};

// Fades in the start of a stereo int16 buffer.
inline void FadeIn(short* pcm, int frames) {
    const int n = frames < kFadeInFrames ? frames : kFadeInFrames;
    for (int i = 0; i < n; i++) {
        const float g = static_cast<float>(i) / kFadeInFrames;
        pcm[i * 2] = static_cast<short>(pcm[i * 2] * g);
        pcm[i * 2 + 1] = static_cast<short>(pcm[i * 2 + 1] * g);
    }
}

} // namespace mixq
