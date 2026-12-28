// The software synthesizer: the port of the Android app's synth package. Takes MIDI messages at frame offsets, gives stereo float audio.
#pragma once
#include "Gpu.h"

struct SynthSettings {
    int rate = 48000, voices = 1000, threads = 2;
    int points = 1;         // 1: linear; 8, 16, 32 or 64: sinc
    bool effects = true, mono = false, noFade = false, rampIn = true, linAttMod = false, linDecVol = false, noGenLimits = false, oldestOff = false, limit88 = false, keepMode = false, fullVelocity = false, ignoreAll = false;
    bool ignoreNotes = false; int ignoreLo = 1, ignoreHi = 1; bool overrideLength = false; double length = 5; bool delayOff = false; double offDelay = 5;
    int transpose = 0; double cents = 0, volume = 1, reverb = 1, chorus = 1; bool limiter = true; int maxCpu = 75;
    int nps = 20000;        // notes a second each thread takes: the quieter a note, the sooner it is left out (0: no limit)
    bool gpu = false;       // the graphics chip makes the voices' sound (from the next start on)
    float moreReverb = 0, moreChorus = 0;       // what every voice sends to the effects besides what the song and the soundfont ask for: from above 100% on
    SynthSettings &ready() { moreReverb = reverb > 1 ? (float)(0.05 * (reverb - 1) / reverb) : 0; moreChorus = chorus > 1 ? (float)(0.2 * (chorus - 1) / chorus) : 0; return *this; }
    bool same(const SynthSettings &o) const { return all() == o.all(); }
private:
    std::vector<double> all() const {
        return { (double)rate, (double)voices, (double)threads, (double)points, (double)effects, (double)mono, (double)noFade, (double)rampIn, (double)linAttMod, (double)linDecVol, (double)noGenLimits, (double)oldestOff, (double)limit88, (double)keepMode, (double)fullVelocity, (double)ignoreAll,
            (double)ignoreNotes, (double)ignoreLo, (double)ignoreHi, (double)overrideLength, length, (double)delayOff, offDelay, (double)transpose, cents, volume, reverb, chorus, (double)limiter, (double)maxCpu, (double)nps, (double)gpu };
    }
};
struct SynthPart; class Effects;
/// Which keys sounded last, how loud and when. A softer note of a key that has just been heard louder is its echo: many songs are given their reverb that way, by soft copies of the tune in other tracks. (none is louder than the
/// one before, and there are eight at most, so the many notes of a picture bring only a few on each key)
class Echo {
    enum { LONG = 2000, APART = 50, MANY = 8 }; int64_t at[128]; int own[128], vel[128], n[128];      // (own: how loud the note itself was; vel: the last echo; n: how many since)
public:
    Echo() { clear(); }
    void clear() { for (int i = 0; i < 128; i++) { at[i] = -LONG; own[i] = vel[i] = n[i] = 0; } }
    void heard(int key, int v, int64_t ms) { if (v * 2 < own[key] && ms - at[key] < LONG / 2) return; at[key] = ms; own[key] = vel[key] = v; n[key] = 0; }      // (a much softer one in between changes nothing)
    /// Whether a note is one; then it counts as heard.
    bool is(int key, int v, int64_t ms) { const int64_t d = ms - at[key]; if (v < 2 || v >= own[key] || n[key] >= MANY || d < 0 || d >= LONG || (d >= APART ? v > vel[key] : v * 20 > vel[key] * 17)) return false; at[key] = ms; vel[key] = v; n[key]++; return true; }
};

class Synth {
public:
    static const int RESET_GM = 0x01FF, RESET_GS = 0x02FF, RESET_XG = 0x03FF, MAX_FRAMES = 1024;
    Synth(const SynthSettings &s, std::shared_ptr<FontList> fonts);
    ~Synth();
    void settings(const SynthSettings &s); SynthSettings settings() { std::lock_guard<std::mutex> l(m); return next; }
    /// Another set of soundfonts, from the next block on.
    void fonts(std::shared_ptr<FontList> f);
    /// frames: a multiple of 64, at most MAX_FRAMES. at: the events' frames in this block, ascending. One thread only, as silence and degrade.
    void render(const int *at, const int *msg, int n, float *l, float *r, int frames);
    void silence();
    /// Cuts the voice limit to this share of the setting.
    void degrade(double share);
    int voices() const { return sounding; }
    double load() const { return load_; }
    const int rate;
    /// Every note goes in, however many there are: nothing is to be left out of the sound. For the thread that calls render.
    bool every = false;
    /// Whether the graphics chip makes the sound.
    bool onGpu() const { return gpu && !gpu->broken; }
private:
    std::vector<std::unique_ptr<SynthPart>> parts; std::unique_ptr<Crew> crew; std::unique_ptr<Effects> fx; std::unique_ptr<Gpu> gpu;
    SynthSettings set, next; std::mutex m; std::atomic<bool> changed{false}; std::shared_ptr<FontList> newFonts; void take();
    /// The notes a part took in the last second, by millisecond.
    struct Taken { int ms[1000] = {}; int all = 0; int64_t at = -1; };
    std::vector<Taken> took; std::vector<int> missed; int64_t frame = 0; Echo echo; bool takes(int m, int64_t at, int limit); int thin(int n); void forget(); std::vector<int> ons, over, rest, loud; std::vector<int64_t> power; std::vector<int> firsts, top;      // (missed: by channel and key, notes left out whose ends are still to come)
    std::vector<int> at_, msg_; int limitNow; std::atomic<double> load_{0}; std::atomic<int> sounding{0};
};
