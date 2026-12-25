// The software synthesizer: the port of the Android app's synth package. Takes MIDI messages at frame offsets, gives stereo float audio.
#pragma once
#include "Bank.h"

struct SynthSettings {
    int rate = 48000, voices = 1000, threads = 2;
    int points = 1;         // 1: linear; 8, 16, 32 or 64: sinc
    bool effects = true, mono = false, noFade = false, rampIn = true, linAttMod = false, linDecVol = false, noGenLimits = false, oldestOff = false, limit88 = false, keepMode = false, fullVelocity = false, ignoreAll = false;
    bool ignoreNotes = false; int ignoreLo = 1, ignoreHi = 1; bool overrideLength = false; double length = 5; bool delayOff = false; double offDelay = 5;
    int transpose = 0; double cents = 0, volume = 1, reverb = 1, chorus = 1; bool limiter = true; int maxCpu = 75;
};
struct SynthPart; class Effects;

class Synth {
public:
    static const int RESET_GM = 0x01FF, RESET_GS = 0x02FF, RESET_XG = 0x03FF, MAX_FRAMES = 1024;
    Synth(const SynthSettings &s, std::shared_ptr<FontList> fonts);
    ~Synth();
    void settings(const SynthSettings &s);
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
private:
    std::vector<std::unique_ptr<SynthPart>> parts; std::unique_ptr<Crew> crew; std::unique_ptr<Effects> fx;
    SynthSettings set, next; std::mutex m; std::atomic<bool> changed{false}; std::shared_ptr<FontList> newFonts; void take();
    std::vector<int> at_, msg_; int limitNow; std::atomic<double> load_{0}; std::atomic<int> sounding{0};
};
