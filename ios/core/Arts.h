// Tells the notes a song is drawn with (its pictures, or arts) from the ones that are meant to be heard: the port of the Android app's song/Arts.java.
#pragma once
#include "Song.h"

/// Reads the song half a second ahead, in windows of a tenth of a second, and judges by the nine windows around the present one. What is judged is each channel of each track, and in it the notes of
/// about the same loudness. A picture has many notes, and they are quieter than the music, or come as walls of neighbouring keys, or use all twelve notes of the scale alike (music hardly uses five of
/// them). Pictures cut up into many tracks are judged together. Where nothing but such notes sounds, they are played.
class Arts {
public:
    enum { OFF, NORMAL, STRONG };
    std::atomic<int> how{NORMAL}; std::atomic<int64_t> left{0};     // (left: how many notes were left out so far)
    explicit Arts(std::shared_ptr<Song> s) : song(s), ahead(s), of((size_t)std::max(1, s->tracks)) {}
    /// Another place in the song.
    void reset() { fresh = true; for (Of &x : of) x.gone.clear(); }
    /// Whether an event goes to the synth. track: Events::track; ms: the song's time.
    bool takes(int track, uint32_t m, int64_t ms) {
        const int ty = m & 0xF0; if (ty != 0x90 && ty != 0x80) return true;
        Of &x = of[(size_t)track]; const int ch = (int)(m & 15), key = m >> 8 & 127, v = m >> 16 & 127, place = ch << 7 | key, mode = how;
        if (ty == 0x80 || v == 0) { if (x.gone.empty() || x.gone[(size_t)place] == 0) return true; x.gone[(size_t)place]--; return false; }
        if (mode == OFF) { fresh = true; return true; }
        const int64_t w = ms / WIDE; if (fresh || w != now || mode != judged) enter(w, mode);
        bool art = all > 1800 && (v <= 1 || (heard && (float)v < loud * (mode == STRONG ? 0.25f : 0.1f)));
        if (!art && heard && !x.slot.empty()) { const int i = x.slot[(size_t)(ch * 9 + (v >> 4))]; art = i > 0 && slots[(size_t)i].out; }
        if (!art) return true;
        if (x.gone.empty()) x.gone.assign(2048, 0);
        if (x.gone[(size_t)place] == 65535) return true;
        x.gone[(size_t)place]++; left.store(left.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed); return false;
    }
private:
    enum { WIDE = 100, RING = 16, BACK = 3, FORE = 5 };
    /// What one slot has in a window. hits: how many times notes begin; keys: how many keys, by those times; wall: how many of these are in rows of six and more; walls: how many times there is such a row; low, high: which keys; pc: of each note of the scale.
    struct Win { int64_t w = -1; int n = 0, sum = 0, hits = 0, keys = 0, wall = 0, walls = 0; uint64_t low = 0, high = 0; int pc[12] = {}; };
    struct Slot { int track = 0, place = 0; Win r[RING]; int64_t since = -1; uint64_t low = 0, high = 0; bool art = false, out = false; Win sum; };      // (since, low, high: the notes that begin at present)
    struct Of { std::vector<int> slot; std::vector<uint16_t> gone; };       // (slot: by channel and loudness, 8: all; gone: by channel and key, notes left out whose ends are still to come)
    std::shared_ptr<Song> song; Events ahead; std::vector<Of> of; std::vector<Slot> slots{1}; std::vector<int> used, spare;     // (slot 0: none)
    bool fresh = true, heard = false; int64_t now = -1, read = 0, music = -1000; int judged = 0, all = 0; float loud = 0; int top[RING] = {}; int64_t topOf[RING] = {};

    static int bits(uint64_t x) { return __builtin_popcountll(x); }
    /// The notes of a slot that began together are complete.
    void close(Slot &s) {
        if (s.since < 0) return;
        Win &w = s.r[s.since / WIDE % RING]; const uint64_t l = s.low, h = s.high, l2 = l & (l >> 1 | h << 63), h2 = h & h >> 1, l6 = l2 & (l2 >> 2 | h2 << 62) & (l2 >> 4 | h2 << 60), h6 = h2 & h2 >> 2 & h2 >> 4;
        const uint64_t la = l6 | l6 << 1, ha = h6 | h6 << 1 | l6 >> 63, lb = la | la << 2 | la << 4, hb = ha | (ha << 2 | la >> 62) | (ha << 4 | la >> 60); const int in = bits(lb) + bits(hb);
        w.hits++; w.keys += bits(l) + bits(h); w.wall += in; if (in) w.walls++;
        s.since = -1; s.low = s.high = 0;
    }
    void note(int track, int place, int key, int v, int64_t ms) {
        Of &x = of[(size_t)track]; if (x.slot.empty()) x.slot.assign(16 * 9, 0);
        int &i = x.slot[(size_t)place]; if (!i) { if (spare.empty()) { i = (int)slots.size(); slots.emplace_back(); } else { i = spare.back(); spare.pop_back(); slots[(size_t)i] = Slot(); } slots[(size_t)i].track = track; slots[(size_t)i].place = place; used.push_back(i); }
        Slot &s = slots[(size_t)i]; if (s.since >= 0 && ms > s.since + 1) close(s);
        if (s.since < 0) s.since = ms;
        const int64_t w = s.since / WIDE; Win &r = s.r[w % RING]; if (r.w != w) { r = Win(); r.w = w; }
        r.n++; r.sum += v; r.pc[key % 12]++; if (key < 64) { r.low |= 1ULL << key; s.low |= 1ULL << key; } else { r.high |= 1ULL << (key - 64); s.high |= 1ULL << (key - 64); }
    }
    /// How many of n notes are on the five least used notes of the scale.
    static int off(const int *pc) { int a[12]; memcpy(a, pc, sizeof a); std::sort(a, a + 12); return a[0] + a[1] + a[2] + a[3] + a[4]; }
    static void add(Win &a, const Win &b) { a.n += b.n; a.sum += b.sum; a.hits += b.hits; a.keys += b.keys; a.wall += b.wall; a.walls += b.walls; a.low |= b.low; a.high |= b.high; for (int i = 0; i < 12; i++) a.pc[i] += b.pc[i]; }
    /// The maker of the sound is now in window w.
    void enter(int64_t w, int mode) {
        const int64_t unit = song->unit;
        if (fresh || w < now || w > now + RING - BACK) {
            for (int i : used) { of[(size_t)slots[(size_t)i].track].slot[(size_t)slots[(size_t)i].place] = 0; spare.push_back(i); } used.clear(); for (int64_t &t : topOf) t = -1;
            read = std::max<int64_t>(0, w - BACK); ahead.seek(read * WIDE * 1000); fresh = false; music = -1000; loud = 0;
        }
        // --- on to the end of the last window that counts
        for (; read <= w + FORE; read++) {
            const int64_t end = (read + 1) * WIDE; int &t = top[read % RING]; t = 0; topOf[read % RING] = read;
            for (; ahead.more(); ahead.next()) {
                const int64_t ms = ahead.time * unit / 1000; if (ms >= end) break; const uint32_t m = ahead.msg; const int v = m >> 16 & 127; if ((m & 0xF0) != 0x90 || v == 0) continue;
                const int key = m >> 8 & 127, ch = (int)(m & 15); note(ahead.track, ch * 9 + (v >> 4), key, v, ms); note(ahead.track, ch * 9 + 8, key, v, ms); t = std::max(t, v);
            }
            for (int i : used) close(slots[(size_t)i]);
        }
        // --- what is what
        const bool strong = mode == STRONG; for (int64_t k = std::min<int64_t>(100, w - now); k > 0; k--) loud *= 0.95f; for (int k = 0; k < RING; k++) if (topOf[k] >= w - BACK && topOf[k] <= w + FORE) loud = std::max(loud, (float)top[k]);
        now = w; judged = mode; all = 0; Win pool; int many = 0; size_t to = 0;
        for (size_t k = 0; k < used.size(); k++) {
            const int i = used[k]; Slot &s = slots[(size_t)i]; Win a; for (const Win &b : s.r) if (b.w >= w - BACK && b.w <= w + FORE) add(a, b);
            if (a.n == 0) { of[(size_t)s.track].slot[(size_t)s.place] = 0; spare.push_back(i); continue; }
            used[to++] = i; s.sum = a; const bool whole = s.place % 9 == 8, drum = s.place / 9 == 9; if (whole) all += a.n;
            // (the windows are 0.9 s together; one that was a picture stays one more easily)
            const float n = (float)a.n / 0.9f / (s.art ? 0.6f : 1.f), mean = (float)a.sum / (float)a.n, away = drum ? 0 : (float)off(a.pc) / (float)a.n, row = (float)a.wall / (float)std::max(1, a.keys); const int keys = bits(a.low) + bits(a.high);
            const bool quiet = n > (strong ? 600 : 1500) && mean < loud * (strong ? 0.65f : 0.45f), walls = n > (strong ? 300 : 600) && a.walls >= (strong ? 3 : 5) && row > (strong ? 0.3f : 0.5f),
                spread = n > (strong ? 500 : 1200) && away > (strong ? 0.2f : 0.27f) && keys >= 30 && (a.keys * 2 >= a.hits * 5 || n > 4000);
            s.art = quiet || walls || spread;
            if (!s.art && whole && n > (strong ? 40 : 80) && (away > 0.2f || row > 0.25f)) { add(pool, a); many++; s.out = true; } else s.out = false;      // (out: for now, that it is in the pool)
        }
        used.resize(to);
        const bool cut = many >= 3 && pool.n > (strong ? 540 : 1350) && off(pool.pc) > (float)pool.n * (strong ? 0.25f : 0.3f) && bits(pool.low) + bits(pool.high) >= 36; int sounds = 0;
        for (int i : used) { Slot &s = slots[(size_t)i]; if (s.place % 9 == 8) { if (cut && s.out) s.art = true; s.out = s.art; } }
        for (int i : used) {
            // (notes that are clearly louder than the picture they are in one track with are the music in it)
            Slot &s = slots[(size_t)i]; if (s.place % 9 == 8) continue; const Slot &t = slots[(size_t)of[(size_t)s.track].slot[(size_t)(s.place / 9 * 9 + 8)]]; const float mean = (float)s.sum.sum / (float)s.sum.n;
            s.out = s.art || (t.art && mean <= (float)t.sum.sum / (float)t.sum.n * 1.35f); if (!s.out && mean >= loud * 0.1f) sounds += s.sum.n;
        }
        if (sounds >= 3) music = w;
        heard = w - music <= 10;
    }
};
