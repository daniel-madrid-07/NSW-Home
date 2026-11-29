// tools/crackle_test: issue #13 (menu sounds crackle while browsing).
// The Windows mixer's voice rules (main.cpp: DecodeClip, MixInto, PlaySfx's
// overlap rules, copied without the locks) feed a simulated 48 kHz waveOut
// device, with the mixer thread held up now and then as a busy PC or a late
// HDMI driver does. The queue policy is the real one (src/mixqueue.h);
// `--old` uses the 0.3.2 queue instead (4 fixed buffers of 10 ms, no fade);
// `--cold` keeps the queue but opens the stream as 0.3.3 did (no warm-up, a
// sound starts in the stream's first sample).
//
//   crackle_test [--old|--cold] [wav-dir]      exit 1 when a check fails
//
// Stream-open checks: a new stream on a sink that drops its first N ms
// (N = 0..200, HDMI locking on). Cold open + immediate sound: the sound must
// come out whole for N up to the lead-in (100 ms). Warm-up (menu in front)
// then a sound 250 ms later: whole for every N. Plus the idle-close rules.
//
// Checks: with exact timing no underrun and latency at most 40 ms (as 0.3.2); with the
// thread late by 20-50 ms, the device runs dry at most 3 times in 8 s (the
// queue learns), and no sound is cut more than 3 times.
#define _CRT_SECURE_NO_WARNINGS
#include "../src/mixqueue.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <random>
#include <string>
#include <vector>
using namespace std;
constexpr int kMixRate = 48000;
constexpr size_t kMaxVoices = 16;
constexpr double kSameInstantMs = 12;
struct Note { float freq, start, len, vol; };
vector<uint8_t> Synth(const vector<Note>& notes) {
    const int rate = 44100; float total = 0;
    for (auto& n : notes) total = max(total, n.start + n.len);
    int count = (int)(total * rate); vector<float> mixBuf(count, 0.0f);
    for (auto& n : notes) {
        int s0 = (int)(n.start * rate), len = (int)(n.len * rate);
        for (int i = 0; i < len && s0 + i < count; i++) {
            float t = (float)i / rate;
            float env = min(1.0f, t / 0.004f) * expf(-t * 5.0f / n.len);
            mixBuf[s0 + i] += sinf(6.2831853f * n.freq * t) * env * n.vol;
        }
    }
    vector<uint8_t> wav(44 + count * 2);
    auto put32 = [&](int o, uint32_t v) { memcpy(&wav[o], &v, 4); };
    auto put16 = [&](int o, uint16_t v) { memcpy(&wav[o], &v, 2); };
    memcpy(&wav[0], "RIFF", 4); put32(4, 36 + count * 2); memcpy(&wav[8], "WAVEfmt ", 8);
    put32(16, 16); put16(20, 1); put16(22, 1); put32(24, rate); put32(28, rate * 2); put16(32, 2); put16(34, 16);
    memcpy(&wav[36], "data", 4); put32(40, count * 2);
    for (int i = 0; i < count; i++) { float v = max(-1.0f, min(1.0f, mixBuf[i])); put16(44 + i * 2, (uint16_t)(int16_t)(v * 32000)); }
    return wav;
}
struct Clip { vector<int16_t> pcm; };
bool DecodeClip(const vector<uint8_t>& w, Clip& clip) {
    clip.pcm.clear();
    uint16_t channels = 0, bits = 0, format = 0; uint32_t rate = 0; const uint8_t* data = nullptr; size_t dataLen = 0;
    for (size_t at = 12; at + 8 <= w.size();) {
        uint32_t len; memcpy(&len, &w[at + 4], 4); const size_t body = at + 8;
        if (len > w.size() - body) len = (uint32_t)(w.size() - body);
        if (!memcmp(&w[at], "fmt ", 4) && len >= 16) { memcpy(&format, &w[body], 2); memcpy(&channels, &w[body + 2], 2); memcpy(&rate, &w[body + 4], 4); memcpy(&bits, &w[body + 14], 2); }
        else if (!memcmp(&w[at], "data", 4)) { data = w.data() + body; dataLen = len; }
        at = body + len + (len & 1);
    }
    if (!data || format != 1 || bits != 16) return false;
    const size_t frames = dataLen / (2u * channels);
    auto sample = [&](size_t f, int ch) { int16_t v; memcpy(&v, data + (f * channels + (channels == 2 ? ch : 0)) * 2, 2); return v; };
    const size_t outFrames = (size_t)((uint64_t)frames * kMixRate / rate);
    clip.pcm.resize(outFrames * 2);
    for (size_t i = 0; i < outFrames; i++) {
        const uint64_t num = (uint64_t)i * rate;
        const size_t a = min(frames - 1, (size_t)(num / kMixRate)), b = min(frames - 1, a + 1);
        const float f = (float)(num % kMixRate) / kMixRate;
        for (int ch = 0; ch < 2; ch++) { const float va = sample(a, ch), vb = sample(b, ch); clip.pcm[i * 2 + ch] = (int16_t)lroundf(va + (vb - va) * f); }
    }
    return true;
}
struct Voice { const Clip* clip; size_t pos; long long wait; float gain, step; bool mono; int id; unsigned press; double born; int rise = 0; };
vector<Voice> voices; Clip clips[8]; unsigned sfxPress = 0;
// Copied verbatim from src/main.cpp (crackle_test.sh checks it); the lock is a no-op here.
#define EnterCriticalSection(x) ((void)0)
#define LeaveCriticalSection(x) ((void)0)
void MixInto(int16_t* dst, int frames) {
    static std::vector<float> sum; // one thread mixes: the stream's, or the offline render
    static float level = 1.0f;     // below 1 while a sum too loud for 16 bits is being held down
    sum.assign(static_cast<size_t>(frames) * 2, 0.0f);
    EnterCriticalSection(&mixLock);
    for (size_t v = 0; v < voices.size();) {
        Voice& vc = voices[v];
        const std::vector<int16_t>& pcm = vc.clip->pcm;
        const size_t len = pcm.size() / 2;
        bool done = false;
        for (int i = 0; i < frames && !done; i++) {
            if (vc.wait > 0) {
                vc.wait--;
                continue;
            }
            if (vc.pos >= len) break;
            int l = pcm[vc.pos * 2], r = pcm[vc.pos * 2 + 1];
            if (vc.mono) l = r = (l + r) / 2;
            float g = vc.gain;
            if (vc.pos < static_cast<size_t>(vc.rise)) g *= static_cast<float>(vc.pos + 1) / static_cast<float>(vc.rise);
            sum[static_cast<size_t>(i) * 2] += static_cast<float>(l) * g;
            sum[static_cast<size_t>(i) * 2 + 1] += static_cast<float>(r) * g;
            vc.pos++;
            if (vc.step > 0) {
                vc.gain -= vc.step;
                done = vc.gain <= 0;
            }
        }
        if (done || vc.pos >= len) voices.erase(voices.begin() + static_cast<ptrdiff_t>(v));
        else v++;
    }
    LeaveCriticalSection(&mixLock);
    // A sum within full scale is left exactly as it is. One above it brings
    // the level of both channels down at once, just enough, and the level
    // comes back over the next 0.2 s: no clipping, and no sound reshaped
    // because of its own loudness.
    const float full = 32767.0f, back = 1.0f / (0.2f * kMixRate);
    for (size_t i = 0; i + 1 < sum.size(); i += 2) {
        const float l = sum[i], r = sum[i + 1];
        const float peak = (std::max)(l < 0 ? -l : l, r < 0 ? -r : r);
        if (peak * level > full) level = full / peak;
        dst[i] = static_cast<int16_t>((std::max)(-32767L, (std::min)(32767L, lroundf(l * level))));
        dst[i + 1] = static_cast<int16_t>((std::max)(-32767L, (std::min)(32767L, lroundf(r * level))));
        level = (std::min)(1.0f, level + back);
    }
}
#undef EnterCriticalSection
#undef LeaveCriticalSection

void PlaySfx(int id, double t) {
    for (size_t v = 0; v < voices.size();) {
        Voice& o = voices[v];
        if (o.step <= 0 && o.press == sfxPress && t - o.born < kSameInstantMs) {
            if (o.pos == 0) { voices.erase(voices.begin() + v); continue; }
            o.step = 1.0f / (0.002f * kMixRate);
        } else if (o.step <= 0 && o.id == id && o.clip->pcm.size() / 2 > kMixRate / 4) o.step = 1.0f / (0.010f * kMixRate);
        v++;
    }
    size_t sounding = 0; for (auto& o : voices) sounding += o.step <= 0;
    for (size_t v = 0; v < voices.size() && sounding >= kMaxVoices; v++) {
        if (voices[v].step > 0) continue;
        sounding--;
        if (voices[v].pos == 0) voices.erase(voices.begin() + v--); else voices[v].step = 1.0f / (0.002f * kMixRate);
    }
    voices.push_back({&clips[id], 0, 0, 1.0f, 0.0f, false, id, sfxPress, t});
}
void writeWav(const string& p, const vector<int16_t>& s) {
    FILE* f = fopen(p.c_str(), "wb");
    if (!f) return;
    uint32_t bytes = (uint32_t)s.size() * 2, riff = 36 + bytes, rate = kMixRate, bps = kMixRate * 4;
    uint8_t h[44] = {'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,1,0,2,0,0,0,0,0,0,0,0,0,4,0,16,0,'d','a','t','a',0,0,0,0};
    memcpy(h + 4, &riff, 4); memcpy(h + 24, &rate, 4); memcpy(h + 28, &bps, 4); memcpy(h + 40, &bytes, 4);
    fwrite(h, 1, 44, f); fwrite(s.data(), 1, bytes, f); fclose(f);
}

struct Result { long underruns = 0, dryMs = 0, cuts = 0; double maxD2 = 0, meanQueueMs = 0, maxQueueMs = 0; vector<int16_t> out; };

// One run. Time goes by in 1 ms ticks (48 frames). The device plays its queue
// and plays silence when it is empty; every finished buffer sets the event.
// The thread wakes 1 ms after the event, or after its 5 ms timeout rounded up
// to the 15.6 ms timer tick, never inside a stall (it wakes at its end).
// burstMs > 0: the device takes its sound in bursts (HDMI on some GPUs, issue
// #13): nothing for burstMs - 1 ms, then burstMs of sound at once.
Result Run(bool oldQueue, const vector<pair<double, int>>& presses, const vector<pair<double, double>>& stalls, double endMs, int burstMs = 0) {
    const int chunk = oldQueue ? 480 : mixq::kChunk;
    mixq::Policy pol;
    voices.clear(); sfxPress = 0;
    Result r;
    deque<vector<int16_t>> q; size_t playPos = 0;
    size_t pi = 0; bool eventSet = false, dry = false; double eventAt = 0, lastWake = 0;
    auto inStall = [&](double t) { for (auto& s : stalls) if (t >= s.first && t < s.second) return true; return false; };
    auto mixOne = [&](bool fade) { vector<int16_t> b(chunk * 2); MixInto(b.data(), chunk); if (fade) mixq::FadeIn(b.data(), chunk); q.push_back(move(b)); };
    for (int i = 0; i < (oldQueue ? 4 : pol.target); i++) mixOne(false);
    pol.Start(0);
    double queueSum = 0; long ticks = 0;
    for (double t = 0; t < endMs; t += 1) {
        // the UI thread asks for sounds at their own time
        while (pi < presses.size() && presses[pi].first <= t) { sfxPress++; PlaySfx(presses[pi].second, presses[pi].first); pi++; }
        // the thread
        const bool wakeEvent = eventSet && t >= eventAt + 1, wakeTimeout = t >= lastWake + 16;
        if ((wakeEvent || wakeTimeout) && !inStall(t)) {
            eventSet = false; lastWake = t;
            const int queued = (int)q.size();
            if (oldQueue) {
                for (int i = queued; i < 4; i++) mixOne(false);
            } else {
                bool fade = pol.Observe(queued, t);
                for (int i = queued; i < pol.target; i++) { mixOne(fade); fade = false; }
            }
        }
        size_t qf = 0; for (auto& b : q) qf += b.size() / 2; qf -= playPos;
        queueSum += qf * 1000.0 / kMixRate; ticks++; r.maxQueueMs = max(r.maxQueueMs, qf * 1000.0 / kMixRate);
        // the device plays 1 ms
        const int take = burstMs <= 0 ? kMixRate / 1000 : (static_cast<long>(t) % burstMs == burstMs - 1 ? burstMs * kMixRate / 1000 : 0);
        for (int f = 0; f < take; f++) {
            if (q.empty()) {
                if (!dry) { r.underruns++; if (!r.out.empty() && abs(r.out[r.out.size() - 2]) > 64) r.cuts++; }
                dry = true;
                r.out.push_back(0); r.out.push_back(0);
                if (f == 0) r.dryMs++;
                continue;
            }
            if (dry) { dry = false; if (oldQueue && abs(q.front()[playPos * 2]) > 64) r.cuts++; }
            r.out.push_back(q.front()[playPos * 2]); r.out.push_back(q.front()[playPos * 2 + 1]);
            if (++playPos * 2 >= q.front().size()) { q.pop_front(); playPos = 0; eventSet = true; eventAt = t; }
        }
    }
    r.meanQueueMs = queueSum / ticks;
    for (size_t i = 2; i < r.out.size() / 2; i++)
        r.maxD2 = max(r.maxD2, fabs((double)r.out[i * 2] - 2 * r.out[(i - 1) * 2] + r.out[(i - 2) * 2]));
    return r;
}

// A stream opened at `openAt` (a warm-up when no sound is waiting, else the
// sound's own open) on a sink that outputs nothing for its first dropMs; a
// Move sound asked for at soundAt. Exact timing, the thread refills every ms.
// Returns the share of the sound's energy that came out (1 = whole).
double RunOpen(bool oldOpen, bool warmUp, double soundAt, int dropMs, vector<int16_t>* keep = nullptr) {
    voices.clear(); sfxPress = 0;
    mixq::Policy pol;
    deque<vector<int16_t>> q; size_t playPos = 0; bool open = false; long played = 0;
    vector<int16_t> out;
    auto mixOne = [&] { vector<int16_t> b(mixq::kChunk * 2); MixInto(b.data(), mixq::kChunk); q.push_back(move(b)); };
    auto openStream = [&] {
        if (!oldOpen) mixq::ColdStart(voices); // empty on a warm-up
        for (int i = 0; i < pol.target; i++) mixOne();
        open = true;
    };
    if (warmUp && !oldOpen) openStream(); // the menu came to the front at 0
    for (double t = 0; t < soundAt + 600; t += 1) {
        if (t == soundAt) { sfxPress++; PlaySfx(0, t); if (!open) openStream(); }
        if (!open) continue;
        for (int i = (int)q.size(); i < pol.target; i++) mixOne();
        for (int f = 0; f < kMixRate / 1000; f++, played++) {
            int16_t l = 0, r = 0;
            if (!q.empty()) {
                l = q.front()[playPos * 2]; r = q.front()[playPos * 2 + 1];
                if (++playPos * 2 >= q.front().size()) { q.pop_front(); playPos = 0; }
            }
            if (played < (long)dropMs * kMixRate / 1000) l = r = 0; // the sink is still locking on
            out.push_back(l); out.push_back(r);
        }
    }
    double e = 0, want = 0;
    for (int16_t v : out) e += (double)v * v;
    for (int16_t v : clips[0].pcm) want += (double)v * v;
    if (keep) *keep = out;
    return e / want;
}

int main(int argc, char** argv) {
    bool oldQueue = false, coldOpen = false; string dir;
    for (int i = 1; i < argc; i++) { if (!strcmp(argv[i], "--old")) oldQueue = true; else if (!strcmp(argv[i], "--cold")) coldOpen = true; else dir = argv[i]; }
    const bool oldOpen = oldQueue || coldOpen;
    vector<vector<uint8_t>> w = {
        Synth({{1400, 0, 0.045f, 0.22f}}),                             // Move
        Synth({{880, 0, 0.07f, 0.25f}, {1320, 0.05f, 0.12f, 0.25f}}), // Ok
        Synth({{700, 0, 0.06f, 0.22f}, {470, 0.045f, 0.11f, 0.22f}}), // Back
        Synth({{170, 0, 0.11f, 0.4f}}),                                // Bump
    };
    for (size_t i = 0; i < w.size(); i++) DecodeClip(w[i], clips[i]);
    auto schedule = [&](unsigned seed, double gapLo, double gapHi, double secs) {
        mt19937 rng(seed); uniform_real_distribution<double> g(gapLo, gapHi); uniform_int_distribution<int> k(0, 99);
        vector<pair<double, int>> s;
        for (double t = 100; t < secs * 1000; t += g(rng)) { int x = k(rng); s.push_back({t, x < 75 ? 0 : x < 85 ? 3 : x < 93 ? 1 : 2}); }
        return s;
    };
    struct Scen { const char* name; vector<pair<double, int>> presses; double every, lo, hi; int burst = 0; };
    const vector<Scen> sc = {
        {"browse_normal", schedule(1, 60, 140, 8), 0, 0, 0},
        {"browse_fast", schedule(2, 25, 60, 8), 0, 0, 0},
        {"browse_mash", schedule(3, 8, 20, 4), 0, 0, 0},
        {"fast_stall20", schedule(2, 25, 60, 8), 250, 20, 20},
        {"fast_stall35", schedule(2, 25, 60, 8), 250, 35, 35},
        {"fast_stall50", schedule(2, 25, 60, 8), 250, 50, 50},
        {"fast_stall20_50", schedule(2, 25, 60, 8), 150, 20, 50},
        {"fast_burst20", schedule(2, 25, 60, 8), 0, 0, 0, 20},
        {"fast_burst20_stall50", schedule(2, 25, 60, 8), 250, 50, 50, 20},
    };
    int fails = 0;
    printf("queue: %s\n", oldQueue ? "0.3.2 (4 x 10 ms, fixed)" : "mixqueue.h (5 ms buffers, adaptive)");
    for (const Scen& s : sc) {
        mt19937 rng(7); uniform_real_distribution<double> d(s.lo, s.hi);
        vector<pair<double, double>> st;
        const double end = s.presses.back().first + 1000;
        if (s.every > 0) for (double t = 200; t < end; t += s.every) { double x = d(rng); st.push_back({t, t + x}); }
        Result r = Run(oldQueue, s.presses, st, end, s.burst);
        bool ok;
        if (st.empty()) ok = r.underruns == 0 && r.meanQueueMs <= (s.burst ? 60 : 40);
        else ok = r.underruns <= 3 && r.cuts <= 3;
        fails += !ok;
        printf("%-16s %s underruns=%ld dryMs=%ld cuts=%ld maxD2=%.0f queueMs mean=%.1f max=%.1f\n",
               s.name, ok ? "ok  " : "FAIL", r.underruns, r.dryMs, r.cuts, r.maxD2, r.meanQueueMs, r.maxQueueMs);
        if (!dir.empty()) writeWav(dir + "/" + s.name + (oldQueue ? "_old" : "_new") + ".wav", r.out);
    }
    // Stream (re)opened: launch, back from a program, after a game (issue #13).
    printf("stream open: %s\n", oldOpen ? "0.3.3 (sound in the first sample, no warm-up)" : "warm-up + 100 ms lead-in + 2.5 ms rise");
    for (int warm = 0; warm < 2; warm++) {
        int whole = 0, tried = 0, maxWhole = -20; bool ok = true;
        printf("%-16s", warm ? "warm_then_sound" : "cold_sound");
        for (int n = 0; n <= 200; n += 20) {
            vector<int16_t> o;
            const double got = RunOpen(oldOpen, warm, warm ? 250 : 0, n, &o);
            const bool full = got >= 0.95; // the 2.5 ms rise of a cold open costs 4% of a click
            printf(" %d:%.0f%%", n, got * 100);
            tried++; whole += full; if (full && maxWhole == n - 20) maxWhole = n;
            const bool must = warm ? true : n <= mixq::kLeadInFrames * 1000 / kMixRate;
            if (must && !full) ok = false;
            if (!dir.empty() && (n == 0 || n == 100 || n == 200))
                writeWav(dir + "/" + (warm ? "warm" : "cold") + to_string(n) + (oldOpen ? "_old" : "_new") + ".wav", o);
        }
        printf("\n%-16s %s whole for N=0..%d ms (%d of %d)\n", "", ok ? "ok  " : "FAIL", maxWhole, whole, tried);
        fails += !ok;
    }
    {   // idle close: kept through browsing pauses in front (a press 20 s or
        // 2 min after the last one finds the stream open), let go after 5 min
        // in front, 1 s behind
        const bool ok = !mixq::IdleClose(20000, 0, true) && !mixq::IdleClose(120000, 0, true) && !mixq::IdleClose(299999, 0, true) &&
                        mixq::IdleClose(300001, 0, true) && !mixq::IdleClose(999, 0, false) && mixq::IdleClose(1001, 0, false);
        printf("idle_close       %s\n", ok ? "ok  " : "FAIL");
        fails += !ok;
    }
    {   // warm-up rules (mixq::Warmer)
        bool ok = true;
        auto check = [&](bool c, const char* what) { if (!c) { printf("  warmer: %s\n", what); ok = false; } };
        mixq::Warmer w;
        check(w.WaitMs(0) < 0 && !w.Want(0, true, false, 0), "nothing asked: no poll, no open");
        w.Ask(0);
        check(w.WaitMs(10) == mixq::kWarmPollMs, "asked: polls");
        check(!w.Want(10, false, false, 0), "behind: not opened");
        check(!w.Want(10, true, true, 0), "a game runs or starts: not opened");
        check(w.Want(10, true, false, 0), "in front: opened");
        // the open fails (HDMI sink not ready after a game): retried after the retry delay
        w.Failed(1010);
        check(!w.Want(500, true, false, 1010), "failed: not before the retry delay");
        check(w.Want(1010, true, false, 1010) && w.WaitMs(1010) > 0, "failed: tried again at the retry delay");
        // fails again, and again past the window: given up after kWarmTries
        w.Failed(2010);
        check(w.Want(2010, true, false, 2010), "second failure: tried again");
        w.Failed(3010);
        check(!w.Want(3010, true, false, 3010) && w.WaitMs(3010) < 0, "after kWarmTries: given up, no poll");
        // opened: nothing pending
        w.Ask(5000); w.Opened();
        check(w.WaitMs(5001) < 0 && !w.Want(5001, true, false, 0), "opened: nothing pending");
        // the window passes without coming to the front: no poll for ever (idle or a game)
        w.Ask(10000);
        check(w.WaitMs(10000 + mixq::kWarmWindowMs + 1) < 0, "window over: no poll");
        printf("warmer           %s\n", ok ? "ok  " : "FAIL");
        fails += !ok;
    }
    printf("%s\n", fails ? "FAILED" : "all ok");
    return fails ? 1 : 0;
}
