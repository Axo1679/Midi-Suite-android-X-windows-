// Tells the notes a song is drawn with (its pictures, or arts) from the ones that are meant to be heard. The same file in ios/core and in native, like Notes.h; song/Arts.java is the same in Java, for devices without this library.
#pragma once
#include "Notes.h"

namespace notes {
/// Reads the song half a second ahead, in windows of a tenth of a second, and judges by the nine windows around the present one. What is judged is each channel of each track, and in it the notes of about the same loudness. A picture
/// has many notes, and they are quieter than the music, or come as walls of neighbouring keys, or use all twelve notes of the scale alike (music hardly uses five of them). Pictures cut up into many tracks are judged together. Where
/// nothing but such notes sounds, they are played. Soft notes that keep to the keys of the louder music are its reverb, not a picture, and are played too. (looking ahead goes track by track: in which order the tracks' notes come makes no difference to the verdict, and putting them in order is most of the work)
struct Judge {
    enum { OFF, NORMAL, STRONG }; i64 left = 0;       // (left: how many notes were left out so far)
    bool make(const Score *o, i64 file, const u8 *whole) {
        s = o; const i64 T = most(1, o->tracks); f = made<Feed>(); of = (Of *)take((size_t)T * sizeof(Of)); live = (int *)take((size_t)T * 4); if (!f || !of || !live || !f->make(o, file, whole)) return false;
        for (i64 i = 0; i < T; i++) of[i] = Of(); ready = slots.fit(16); if (ready) { new_(slots.a[0]); slots.n = 1; } return ready;
    }
    ~Judge() { if (of) for (int i = 0; i < most(1, s->tracks); i++) { give(of[i].slot); give(of[i].gone); } give(of); give(live); gone(f); slots.free(); used.free(); spare.free(); }
    /// Another place in the song.
    void reset() { fresh = true; for (int i = 0; i < s->tracks; i++) { give(of[i].gone); of[i].gone = nullptr; } }
    /// Whether an event goes to the synth. ms: the song's time.
    bool takes(int track, u32 m, i64 ms, int mode) {
        const u32 ty = m & 0xF0; if ((ty & 0xE0) != 0x80) return true;
        Of &x = of[track]; const int ch = (int)(m & 15), key = (int)(m >> 8 & 127), v = (int)(m >> 16 & 127), place = ch << 7 | key;
        if (ty == 0x80 || v == 0) { if (!x.gone || !x.gone[place]) return true; x.gone[place]--; return false; }
        if (mode == OFF) { fresh = true; return true; }
        const i64 w = ms / WIDE; if (fresh || w != now || mode != judged) enter(w, mode);
        const u8 say = heard ? x.say[ch << 3 | v >> 4] : 0; if (say == PLAY && v > 1) return true;
        const bool art = v < low || say == DROP;
        if (!art) return true;
        if (!x.gone) { x.gone = (u16 *)take(2048 * 2); if (!x.gone) return true; for (int i = 0; i < 2048; i++) x.gone[i] = 0; }
        if (x.gone[place] == 65535) return true;
        x.gone[place]++; left++; return false;
    }
    /// The song is at ms: looks as far into the next window as this one is over, so that it needn't be done all at once.
    void look(i64 ms) { if (!fresh && ms / WIDE == now && read == now + FORE + 1) scan(start(read * WIDE + ms % WIDE)); }
private:
    enum { WIDE = 100, RING = 16, BACK = 3, FORE = 5, LATE = 8 };     // (LATE: how many windows an echo may come after its note)
    /// What one slot has in a window. hits: how many times notes begin; keys: how many keys, by those times; wall: how many of these are in rows of six and more; walls: how many times there is such a row; key: which keys; pc: of each note of the scale.
    struct Win { i64 w = -1; int n = 0, sum = 0, hits = 0, keys = 0, wall = 0, walls = 0; u64 key[2] = { 0, 0 }; int pc[12] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }; };
    struct Slot { int track = 0, place = 0; Win r[RING]; i64 since = -1, last = -1; u64 key[2] = { 0, 0 }; bool art = false, out = false, echo = false; Win sum; };      // (since, key: the notes that begin at present; last: the latest window with a note)
    enum { PLAY = 1, DROP = 2 }; struct Of { int *slot = nullptr; u16 *gone = nullptr; u8 say[16 * 8] = {}; };       // (slot: by channel and loudness, 8: all; gone: by channel and key, notes left out whose ends are still to come; say: the verdicts, by channel and loudness)
    const Score *s = nullptr; Feed *f = nullptr; Of *of = nullptr; int *live = nullptr, lives = 0; List<Slot> slots; List<int> used, spare; bool ready = false;     // (slot 0: none; live: the tracks that go on)
    bool fresh = true, heard = false; i64 now = -1, read = 0, music = -1000, judged = 0; int all = 0, tops = 0, top[RING] = {}; float loud = 0; int low = 0; i64 topOf[RING] = {};

    static int bits(u64 x) { return __builtin_popcountll(x); }
    i64 start(i64 ms) const { return s->clock.tick((ms * 1000 + s->clock.unit - 1) / s->clock.unit); }      // (the first tick at ms or later)
    /// The notes of a slot that began together are complete.
    static void close(Slot &s) {
        if (s.since < 0) return;
        Win &w = s.r[s.since / WIDE % RING]; const u64 l = s.key[0], h = s.key[1], l2 = l & (l >> 1 | h << 63), h2 = h & h >> 1, l6 = l2 & (l2 >> 2 | h2 << 62) & (l2 >> 4 | h2 << 60), h6 = h2 & h2 >> 2 & h2 >> 4;
        w.hits++; w.keys += bits(l) + bits(h);
        if (l6 | h6) { const u64 la = l6 | l6 << 1, ha = h6 | h6 << 1 | l6 >> 63, lb = la | la << 2 | la << 4, hb = ha | (ha << 2 | la >> 62) | (ha << 4 | la >> 60); w.wall += bits(lb) + bits(hb); w.walls++; }
        s.since = -1; s.key[0] = s.key[1] = 0;
    }
    int slotOf(int track, int place) {
        Of &x = of[track]; if (!x.slot) { x.slot = (int *)take(16 * 9 * 4); if (!x.slot) return 0; for (int i = 0; i < 16 * 9; i++) x.slot[i] = 0; }
        int &i = x.slot[place]; if (i) return i;
        if (!used.fit(used.n + 1)) return 0;
        if (spare.n) i = spare.a[--spare.n]; else { if (!slots.fit(slots.n + 1)) return 0; i = (int)slots.n++; }
        Slot &n = slots.a[i]; new_(n); n.track = track; n.place = place; used.a[used.n++] = i; return i;
    }
    static void note(Slot &s, int key, int pc, int v, i64 ms) {
        if (s.since < 0 || ms > s.since + 1) { close(s); s.since = ms; const i64 w = ms / WIDE; Win &r = s.r[w % RING]; if (r.w != w) { new_(r); r.w = w; } s.last = w; }
        Win &r = s.r[s.since / WIDE % RING]; const u64 b = 1ULL << (key & 63); r.n++; r.sum += v; r.pc[pc]++; r.key[key >> 6] |= b; s.key[key >> 6] |= b;
    }
    /// Takes in the notes before a tick.
    void scan(i64 to) {
        const i64 unit = s->clock.unit; u8 pc[128]; for (int i = 0; i < 128; i++) pc[i] = (u8)(i % 12);
        for (int q = 0; q < lives; ) {
            const int track = live[q]; Tape &k = f->tape[track]; i64 at = -1, ms = 0; int part = 0; bool on = true;
            while (k.tick < to) {
                int st, d1, d2; const i64 tick = k.tick; const bool quick = Feed::note(k, st, d1, d2); if ((quick || Feed::event(k, st, d1, d2) == 1) && (st & 0xF0) == 0x90 && d2) {
                    if (tick != at) { at = tick; part = s->clock.find(at, part); ms = s->clock.time(at, part) * unit / 1000; }
                    const int ch = (st & 15) * 9; const int *have = of[track].slot; int a = have ? have[ch + (d2 >> 4)] : 0, b = have ? have[ch + 8] : 0; if (!a || !b) { a = slotOf(track, ch + (d2 >> 4)); b = slotOf(track, ch + 8); } if (a && b) { note(slots.a[a], d1, pc[d1], d2, ms); note(slots.a[b], d1, pc[d1], d2, ms); } if (d2 > tops) tops = d2;
                }
                if (!quick && !f->delta(k)) { on = false; break; }
            }
            if (on) q++; else live[q] = live[--lives];
        }
    }
    /// How many of n notes are on the five least used notes of the scale.
    static int off(const int *pc) { int a[12]; for (int i = 0; i < 12; i++) { int k = i; for (; k > 0 && a[k - 1] > pc[i]; k--) a[k] = a[k - 1]; a[k] = pc[i]; } return a[0] + a[1] + a[2] + a[3] + a[4]; }
    static void add(Win &a, const Win &b) { a.n += b.n; a.sum += b.sum; a.hits += b.hits; a.keys += b.keys; a.wall += b.wall; a.walls += b.walls; a.key[0] |= b.key[0]; a.key[1] |= b.key[1]; for (int i = 0; i < 12; i++) a.pc[i] += b.pc[i]; }
    void drop(int i) { Slot &x = slots.a[i]; of[x.track].slot[x.place] = 0; if (x.place % 9 != 8) of[x.track].say[x.place / 9 << 3 | x.place % 9] = 0; if (spare.fit(spare.n + 1)) spare.a[spare.n++] = i; }
    /// The maker of the sound is now in window w.
    void enter(i64 w, int mode) {
        if (fresh || w < now || w > now + RING - BACK) {
            for (i64 k = 0; k < used.n; k++) drop(used.a[k]); used.n = 0; for (i64 &t : topOf) t = -1;
            read = most<i64>(0, w - BACK); f->place(read * WIDE * 1000); lives = f->n; for (int i = 0; i < lives; i++) live[i] = f->q[i]; fresh = false; music = -1000; loud = 0; tops = 0;
        }
        // --- on to the end of the last window that counts
        for (; read <= w + FORE; read++) { scan(start((read + 1) * WIDE)); top[read % RING] = tops; topOf[read % RING] = read; tops = 0; for (i64 k = 0; k < used.n; k++) close(slots.a[used.a[k]]); }
        // --- what is what
        const bool strong = mode == STRONG; for (i64 k = least<i64>(100, w - now); k > 0; k--) loud *= 0.95f; for (int k = 0; k < RING; k++) if (topOf[k] >= w - BACK && topOf[k] <= w + FORE) loud = most(loud, (float)top[k]);
        now = w; judged = mode; all = 0; Win pool; int many = 0; i64 to = 0, end = used.n;
        for (i64 k = 0; k < end; ) {
            const int i = used.a[k]; Slot &x = slots.a[i]; Win &a = x.sum; new_(a); for (const Win &b : x.r) if (b.w >= w - BACK && b.w <= w + FORE) add(a, b);
            if (a.n == 0 && x.last <= w + FORE) { drop(i); used.a[k] = used.a[--end]; used.a[end] = used.a[--used.n]; continue; }
            if (a.n == 0) { x.art = x.out = x.echo = false; used.a[k] = used.a[--end]; used.a[end] = i; continue; }        // (its first notes are only just in sight)
            k++; const bool whole = x.place % 9 == 8, drum = x.place / 9 == 9; if (whole) all += a.n;
            // (the windows are 0.9 s together; one that was a picture stays one more easily)
            const float n = (float)a.n / 0.9f / (x.art ? 0.6f : 1.f), mean = (float)a.sum / (float)a.n, away = drum ? 0 : (float)off(a.pc) / (float)a.n, row = (float)a.wall / (float)most(1, a.keys); const int keys = bits(a.key[0]) + bits(a.key[1]);
            const bool quiet = n > (strong ? 600 : 1500) && mean < loud * (strong ? 0.65f : 0.45f), walls = n > (strong ? 300 : 600) && a.walls >= (strong ? 3 : 5) && row > (strong ? 0.3f : 0.5f),
                spread = n > (strong ? 500 : 1200) && away > (strong ? 0.2f : 0.27f) && keys >= 30 && (a.keys * 2 >= a.hits * 5 || n > 4000);
            x.art = quiet || walls || spread;
            if (!x.art && whole && n > (strong ? 40 : 80) && (away > 0.2f || row > 0.25f)) { add(pool, a); many++; x.out = true; } else x.out = false;      // (out: for now, that it is in the pool)
        }
        to = end;
        const bool cut = many >= 3 && pool.n > (strong ? 540 : 1350) && (float)off(pool.pc) > (float)pool.n * (strong ? 0.25f : 0.3f) && bits(pool.key[0]) + bits(pool.key[1]) >= 36; int sounds = 0;
        for (i64 k = 0; k < to; k++) { Slot &x = slots.a[used.a[k]]; if (x.place % 9 == 8) { if (cut && x.out) x.art = true; x.out = x.art; } }
        for (i64 k = 0; k < to; k++) {
            // (notes that are clearly louder than the picture they are in one track with are the music in it)
            Slot &x = slots.a[used.a[k]]; if (x.place % 9 == 8) continue; const Slot &t = slots.a[of[x.track].slot[x.place / 9 * 9 + 8]]; const float mean = (float)x.sum.sum / (float)x.sum.n;
            x.out = x.art || (t.art && mean <= (float)t.sum.sum / (float)t.sum.n * 1.35f); if (!x.out && mean >= loud * 0.1f) sounds += x.sum.n;
        }
        // --- the music's echoes: soft, on the keys of louder notes, and no more than some copies of them (a picture's own louder parts don't count)
        u64 on[9][2] = {}; i64 notes[9] = {};
        for (i64 k = 0; k < to; k++) { const Slot &x = slots.a[used.a[k]]; const int p = x.place % 9; if (p == 8 || x.out || x.place / 9 == 9 || slots.a[of[x.track].slot[x.place - p + 8]].art) continue; notes[p] += x.sum.n; for (const Win &b : x.r) if (b.w >= w - LATE && b.w <= w + FORE) { on[p][0] |= b.key[0]; on[p][1] |= b.key[1]; } }
        for (int p = 6; p >= 0; p--) { notes[p] += notes[p + 1]; on[p][0] |= on[p + 1][0]; on[p][1] |= on[p + 1][1]; }
        for (i64 k = 0; k < to; k++) {
            Slot &x = slots.a[used.a[k]]; const int p = x.place % 9; x.echo = false; if (p >= 7 || x.place / 9 == 9 || x.sum.n > 8 * notes[p + 1]) continue; const u64 *a = x.sum.key, *b = on[p + 1]; if (bits(b[0]) + bits(b[1]) > 96) continue;       // (nearly all keys: that says nothing)
            if ((bits(a[0] & b[0]) + bits(a[1] & b[1])) * 10 >= (bits(a[0]) + bits(a[1])) * 9) { x.echo = true; x.out = false; }
        }
        if (sounds >= 3) music = w;
        heard = w - music <= 10;
        // --- the verdicts where they are found at once
        low = 0; if (all > 1800) { low = 2; if (heard) while (low < 128 && (float)low < loud * (strong ? 0.25f : 0.1f)) low++; }
        for (i64 k = 0; k < used.n; k++) { const Slot &x = slots.a[used.a[k]]; if (x.place % 9 != 8) of[x.track].say[x.place / 9 << 3 | x.place % 9] = x.echo ? PLAY : x.out ? DROP : 0; }
    }
};
}
