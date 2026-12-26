// The voices' sound worked out by the graphics chip: the port of the Android app's synth/Gpu.java. The processor still follows the notes, envelopes and controllers;
// what a voice is to do in each 64 frames goes into a table, the chip works a whole block's table out at once and gives back the four sums.
#pragma once
#include "Bank.h"
#include "Voices.h"

/// The chip itself: app/Chip.mm has it for Metal. Each call gives nothing where it worked, or else says why not.
struct Chip {
    virtual ~Chip() {}
    std::string name;
    virtual std::string open() = 0;
    /// The most bytes one of its buffers can have.
    virtual int64_t most() = 0;
    /// Room for the samples: what is there already stays.
    virtual std::string room(int64_t bytes) = 0;
    virtual std::string put(int64_t at, const void *p, int64_t bytes) = 0;
    /// head, then the parts' tables, one after another; groups of 64 voices; out: floats come back.
    virtual std::string run(const std::vector<std::pair<const void *, size_t>> &table, int groups, int floats, float *out) = 0;
};
/// Set by the app; null: there is none.
extern std::function<Chip *()> chipMaker;

class Gpu {
public:
    struct Part {
        Gpu &g; const int index, of; std::vector<uint32_t> table; int rows = 0, blocks = 0; int64_t batch = 1; uint32_t base = 0;       // (base: where the sample of the voice placed last begins, in points)
        Part(Gpu &g, int index, int of) : g(g), index(index), of(of) {}
        int take(SoundBank::Sample *s, const Audio16 &a, int64_t frames);       // a place for a voice, or -1
        void gone(int slot, SoundBank::Sample *s) { left.push_back({ slot, s }); }      // (its place is used by the table yet to go)
        void begin(int n) { batch++; rows = 0; blocks = n; }
        int row() { const size_t each = (size_t)blocks * VOICE_WORDS, need = (rows + 1) * each; if (table.size() < need) table.resize(std::max(need, table.size() * 2)); for (int b = 0; b < blocks; b++) table[rows * each + b * VOICE_WORDS] = 0; return rows++; }
        void done();
    private:
        std::vector<int> free_; int next = 0; std::vector<std::pair<int, SoundBank::Sample *>> left;
    };
    /// Null where there is none that can: why is then in problem().
    static std::unique_ptr<Gpu> open(int parts);
    std::vector<std::unique_ptr<Part>> parts; std::atomic<bool> broken{false};
    /// Other soundfonts: what no voice plays any more goes, the rest when it is over.
    void forget();
    /// Works the parts' tables out and adds what comes to l, r and the effects' inputs. sinc: 257 rows of points weights.
    void run(int frames, int points, const float *sinc, float *l, float *r, float *rv, float *cv);
    /// What came of it the last time, for the settings: the chip's name, or why it can't be used; and whether voices were left to the processor because the samples did not fit.
    static std::string name(), problem(); static std::atomic<bool> full;
    /// Empty where it can be used here, or why not.
    static std::string probe() { auto g = open(1); if (g) return ""; const std::string p = problem(); return p.empty() ? "It can't be used." : p; }
    /// The app is in the background, where iOS lets nobody use the chip: the processor makes the sound meanwhile.
    static std::atomic<bool> rest; bool off() const { return broken || rest; }
    /// Seconds that the chip was at work for the sound, all in all.
    static std::atomic<double> spent;
private:
    struct Place { int64_t at, bytes, used; int users; bool old; SoundBank::Sample *of; Audio16 audio; int64_t frames; };
    int64_t hold(SoundBank::Sample *s, const Audio16 &a, int64_t frames); void drop(SoundBank::Sample *s); int64_t find(int64_t bytes) const; void leave(Place *p); std::string work(int rows, int frames, int points, const float *sinc);
    std::unique_ptr<Chip> chip; std::map<int64_t, std::unique_ptr<Place>> order; std::map<SoundBank::Sample *, Place *> places; std::vector<Place *> news; std::mutex m;     // (order: by where they are)
    int64_t size = 0, most = 0, tick = 0, wants = 0; int had = 0; std::vector<float> got;
};
