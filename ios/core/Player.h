// Plays a song through the synth: a thread renders ahead into a ring of blocks, and the sound output's own callback takes them
// from there without ever waiting. Each block carries the song time it is of, so the picture stays with the sound that is heard.
#pragma once
#include "Song.h"
#include "Synth.h"
#include "Arts.h"

class Player {
public:
    static const int N = Synth::MAX_FRAMES / 2;
    Player(std::shared_ptr<Song> s, const SynthSettings &set, std::shared_ptr<FontList> fonts, double aheadSecs, const std::string &all = "");        // (all: a file for the whole song's sound; without the room for it there, it is as without)
    ~Player();
    /// For the sound output's thread: the next frames; heard: the time (seconds()) at which the first of them is.
    void pull(float *l, float *r, int frames, double heard);
    /// Starts and stops the sound output; stopping returns only once pull is no longer called. Set before playing.
    std::function<bool()> startOutput; std::function<void()> stopOutput;

    int64_t startUs() const { return song->firstNoteUs - 3000000; }
    int64_t endUs() const { return song->totalUs + 500000; }
    bool paused() const { return paused_; }
    /// False: the sound output could not be started.
    bool setPaused(bool p);
    void seek(int64_t us); void setSpeed(double s); void setVolume(double v, bool mute) { gain = mute ? 0 : (float)v; }
    /// The song's time as it is heard now.
    int64_t time();
    bool ended() { return !paused_ && time() >= endUs(); }
    /// Enough sound is made to begin with.
    bool ready() const { return whole ? finished || bufferedSecs() >= ringSecs() * 0.999 : bufferedSecs() >= std::min(2.0, ringSecs() * 0.8); }
    /// How much of what is still to come is made, 0 to 1.
    double share() { const int64_t t = time(), end = endUs(); return finished || t >= end ? 1 : std::max(0.0, std::min(1.0, (double)(upTo - t) / (double)(end - t))); }
    double bufferedSecs() const; double ringSecs() const { return (double)ring.size() * N / rate; }
    double degradedShare() const { return std::max(degraded.load(), lighter.load()); } int voices() const { return synth.voices(); } bool onGpu() const { return synth.onGpu(); }
    double load() const { return synth.load(); }
    /// Blocks that were not ready in time.
    int gaps() const { return gaps_; }
    void change(const SynthSettings &s) { const bool other = !s.same(synth.settings()); synth.settings(s); if (other) refresh(); } void fonts(std::shared_ptr<FontList> f) { synth.fonts(std::move(f)); refresh(); }
    /// The sound's settings are others now: what is made ahead is made again, but for the next moment, so they are heard at once.
    void refresh();
    /// Which notes are pictures and not music.
    Arts arts;
    std::atomic<int> minVelocity{0}, maxCpu{0}; std::atomic<bool> collapse{false}, degradeOn{true};
private:
    struct Block { float l[N], r[N]; }; struct Head { int64_t us; double speed; uint32_t epoch; };
    /// Memory, or a file seen as memory.
    struct Ring { Block *p = nullptr; size_t n = 0; bool file = false; Ring(double ahead, int rate, int64_t us, const std::string &all); ~Ring(); size_t size() const { return n; } Block &operator[](size_t i) const { return p[i]; } };
    /// From when on which song time was heard, at which speed (0: a gap).
    struct Heard { std::atomic<double> at{0}, speed{0}; std::atomic<int64_t> us{0}; std::atomic<uint32_t> epoch{0}; };
    void make(); void chase(Events &e); void ease(); void jump(int64_t us); void add(int t, int m) { if (at.size() < 1u << 21) { at.push_back(t); msg.push_back(m); } } void say(double at, int64_t us, double speed, uint32_t epoch);
    /// Where the song will be when the sound that is missing now should have been made: the synth goes on from there, for the song does not wait for it.
    std::atomic<int64_t> late{INT64_MIN}; std::atomic<uint32_t> lateOf{0};
    std::shared_ptr<Song> song; Synth synth; const int rate; Ring ring; std::vector<Head> heads;
public:
    /// All of the song's sound is made before it plays, in full.
    const bool whole;
private:
    std::atomic<bool> finished{false}; std::atomic<int64_t> upTo{0}; uint64_t base = 0, warmed = 0; Head &headAt(uint64_t k) { return heads[k % heads.size()]; } uint64_t find(int64_t us);      // (base: from which block on they are still there; under m)
   
    std::atomic<uint64_t> made{0}, taken{0}, dead{0}; std::atomic<uint32_t> epoch{1}; int inBlock = 0; bool waiting = false; float now = 0, lastL = 0, lastR = 0;      // (from inBlock on: pull's)
    Heard heard[128]; std::atomic<uint64_t> heards{0};
    std::mutex m; std::vector<float> oldL, oldR; std::condition_variable go; bool soft = false, restart = true, closed = false, stopped = true; int64_t nextUs, shown; double speed = 1; std::atomic<bool> paused_{true}; std::atomic<float> gain{1};
    std::atomic<double> degraded{0}, lighter{0}; std::atomic<int> gaps_{0}; std::vector<int> at, msg; int behind = 0, rest = 0; double fit = 1; std::thread maker;       // (the maker's: how often it had to go over something; the share of the voices it can make in time)
};
