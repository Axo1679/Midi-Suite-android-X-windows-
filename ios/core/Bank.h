// A loaded SF2 or SF2v2: the port of the Android app's synth/SoundBank.java and the readers it uses. The file stays open;
// 16-bit audio is played straight from it, mapped into memory, other depths are turned into 16 bits when a note first needs them.
#pragma once
#include "Base.h"

enum Gen { START = 0, END = 1, LOOP_START = 2, LOOP_END = 3, START_COARSE = 4, MODLFO_PITCH = 5, VIBLFO_PITCH = 6, MODENV_PITCH = 7, FC = 8, Q = 9, MODLFO_FC = 10, MODENV_FC = 11, END_COARSE = 12,
    MODLFO_VOL = 13, CHORUS = 15, REVERB = 16, PAN = 17, MODLFO_DELAY = 21, MODLFO_FREQ = 22, VIBLFO_DELAY = 23, VIBLFO_FREQ = 24, ME_DELAY = 25, ME_ATTACK = 26, ME_HOLD = 27, ME_DECAY = 28, ME_SUSTAIN = 29,
    ME_RELEASE = 30, KEY_ME_HOLD = 31, KEY_ME_DECAY = 32, VE_DELAY = 33, VE_ATTACK = 34, VE_HOLD = 35, VE_DECAY = 36, VE_SUSTAIN = 37, VE_RELEASE = 38, KEY_VE_HOLD = 39, KEY_VE_DECAY = 40, INSTRUMENT = 41,
    KEY_RANGE = 43, VEL_RANGE = 44, LOOP_START_COARSE = 45, KEYNUM = 46, VELOCITY = 47, ATTENUATION = 48, LOOP_END_COARSE = 50, COARSE_TUNE = 51, FINE_TUNE = 52, SAMPLE = 53, MODES = 54, SCALE_TUNE = 56,
    EXCLUSIVE = 57, ROOT_KEY = 58, GENS = 61 };

struct Mod { int src, dest, amount, amtSrc, trans; };
struct Audio16 { const int16_t *d = nullptr; std::shared_ptr<std::vector<int16_t>> own; };

class SoundBank {
public:
    struct Sample {
        std::string name; int64_t offset = 0, frames = 0, loopStart = 0, loopEnd = 0, rate = 44100, playAt = -1; int pitch = 60, correction = 0, format = 1, bits = 16;
        std::shared_ptr<std::vector<int16_t>> data; std::atomic<bool> failed{false}; std::atomic<int64_t> used{0}; std::atomic<const u8 *> where{nullptr};      // (where: its 16-bit audio in the file, once it is mapped)
    };
    struct Region { int loKey, hiKey, loVel, hiVel; int gen[GENS]; std::vector<Mod> mods; Sample *sample; };
    struct Preset {
        int bank, program; int64_t zoneStart, zoneCount; bool exclusive = false;
        std::vector<Region> regions; std::atomic<bool> built{false};
    };
    explicit SoundBank(const std::string &path);
    ~SoundBank();
    Preset *find(int bank, int program) { auto i = byNumber.find(bank * 65536LL + program); return i == byNumber.end() ? nullptr : i->second; }
    const std::vector<Region> &regions(Preset &p);
    /// The sample's 16-bit audio; no data where it can't be read.
    Audio16 audio(Sample &s);
    /// Reads every sample now, as far as memory allows.
    void preload(const std::function<bool()> &go);
    std::vector<std::unique_ptr<Preset>> presets; const std::string path;
    /// Bytes that turned samples may take, over all banks.
    static std::atomic<int64_t> budget;
private:
    struct Zone { int64_t genStart, genCount, modStart, modCount; };
    struct GenValue { int oper, amount; };
    struct Inst { int64_t zoneStart, zoneCount; };
    void readSf2(); void readV2(); bool evict(const Sample *keep);
    int apply(const std::vector<Zone> &z, const std::vector<GenValue> &g, int64_t zone, int link, int *into);
    void applyMods(const std::vector<Zone> &z, const std::vector<Mod> &m, int64_t zone, std::vector<Mod> &into);
    Pieces file; bool v2 = false; int64_t dataStart = 0; int64_t loaded = 0;
    std::vector<Zone> pzones, izones; std::vector<GenValue> pgens, igens; std::vector<Mod> pmods, imods; std::vector<Inst> insts; std::vector<std::unique_ptr<Sample>> samples;
    std::map<int64_t, Preset *> byNumber; std::mutex building;
};

/// Soundfonts in order; the last one overrides those above it.
class FontList {
public:
    struct Entry {
        std::string path, error; bool enabled = true, xg = false, preload = false; int sb = -1, sp = -1, db = 0, dp = -1, lsb = 0; std::shared_ptr<SoundBank> bank;
        SoundBank::Preset *find(int bank, int lsbIn, int program, bool drum) const;
    };
    std::vector<Entry> entries;
    struct Hit { SoundBank *bank = nullptr; SoundBank::Preset *preset = nullptr; };
    Hit find(int bank, int lsb, int program, bool drum);
    bool xgDrums() const { for (auto &e : entries) if (e.enabled && e.xg) return true; return false; }
    bool playable() const { for (auto &e : entries) if (e.enabled && e.bank) return true; return false; }
private:
    Hit scan(int bank, int lsb, int program, bool drum) const;
    std::mutex m; std::map<int, Hit> cache;
};
