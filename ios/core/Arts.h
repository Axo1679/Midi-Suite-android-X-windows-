// Tells the notes a song is drawn with (its pictures, or arts) from the ones that are meant to be heard: the port of the Android app's song/Arts.java.
#pragma once
#include "Song.h"

/// Each track is judged by what it does in a quarter of a second or so: a picture has very many notes in one track, they are quieter than the music, and they come as walls of neighbouring keys.
/// Where nothing but such notes sounds, they are played.
class Arts {
public:
    enum { OFF, NORMAL, STRONG };
    std::atomic<int> how{NORMAL}; std::atomic<int64_t> left{0};     // (left: how many notes were left out so far)
    explicit Arts(int tracks) : t((size_t)std::max(1, tracks)) { fast[0] = slow[0] = 1; for (int i = 1; i < 2048; i++) { fast[i] = fast[i - 1] * 0.996f; slow[i] = slow[i - 1] * 0.9995f; } }
    /// Another place in the song.
    void reset() { for (Of &x : t) x = Of(); all = music = loud = 0; at = 0; }
    /// Whether an event goes to the synth. track: Events::track; ms: the song's time.
    bool takes(int track, uint32_t m, int64_t ms) {
        const int ty = m & 0xF0; if (ty != 0x90 && ty != 0x80) return true;
        Of &x = t[(size_t)track]; const int key = m >> 8 & 127, v = m >> 16 & 127, slot = (int)(m & 15) << 7 | key, mode = how;
        if (ty == 0x80 || v == 0) { if (x.gone.empty() || x.gone[(size_t)slot] == 0) return true; x.gone[(size_t)slot]--; return false; }
        if (mode == OFF) return true;
        if (x.stamp.empty()) x.stamp.assign(128, -1000000);
        if (ms > x.at) { const float f = fast[std::min<int64_t>(2047, ms - x.at)]; x.rate *= f; x.sum *= f; x.wall *= f; x.at = ms; }
        if (ms > at) { const int64_t d = std::min<int64_t>(2047, ms - at); all *= fast[d]; music *= slow[d]; loud *= slow[d]; at = ms; }
        int run = 0; for (int k = key - 1; k >= 0 && run < 6 && ms - x.stamp[(size_t)k] <= 3; k--) run++; for (int k = key + 1; k < 128 && run < 6 && ms - x.stamp[(size_t)k] <= 3; k++) run++;
        x.stamp[(size_t)key] = (int32_t)ms; x.rate += 1; x.sum += (float)v; if (run >= 5) x.wall += 1; all += 1; loud = std::max(loud, (float)v);
        // (a rate of 250 is about 1000 notes a second)
        const bool strong = mode == STRONG; const float mean = x.sum / x.rate; const bool walls = x.rate > (strong ? 200 : 375) && x.wall > x.rate * (strong ? 0.35f : 0.5f);
        if (!walls) x.since = -1; else if (x.since < 0) x.since = ms;
        const bool silent = all > 500 && (v <= 1 || (float)v < loud * (strong ? 0.25f : 0.1f)), quiet = x.rate > (strong ? 250 : 500) && mean < loud * (strong ? 0.65f : 0.4f), wall = walls && (mean < loud * 0.8f || (strong && ms - x.since > 250));
        if (!silent && !quiet && !wall) { music += 1; return true; }
        if (music < 3 && v > 1) return true;
        if (x.gone.empty()) x.gone.assign(2048, 0);
        if (x.gone[(size_t)slot] == 65535) return true;
        x.gone[(size_t)slot]++; left.store(left.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed); return false;
    }
private:
    struct Of { float rate = 0, sum = 0, wall = 0; int64_t at = 0, since = -1; std::vector<int32_t> stamp; std::vector<uint16_t> gone; };      // (stamp: when a key was last begun; gone: by channel and key, notes left out whose ends are still to come)
    std::vector<Of> t; float all = 0, music = 0, loud = 0, fast[2048], slow[2048]; int64_t at = 0;
};
