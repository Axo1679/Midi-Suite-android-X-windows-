// A song's notes: read from its file by all cores at once, packed into one to three bytes each, kept in memory or in the page file, and found again for the pictures.
// The same file in ios/core and in native: the iPad's app uses it as it is, Android's and Windows' through native/song.cpp. It needs no library, only the few functions below.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace notes {
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef int32_t i32; typedef int64_t i64;

// ------------------------------------------------------------------ what the system gives (Song.cpp on the iPad, native/song.cpp elsewhere)

void *take(size_t bytes);               // null: there is no more memory
void give(void *p);
i64 diskRead(i64 file, i64 at, void *to, i64 n);        // how many bytes; fewer at the end, or where it can't be read
bool diskWrite(i64 file, i64 at, const void *from, i64 n);
i64 diskTemp(const char *folder);       // a new file that is gone once it is closed; -1: there is none
void diskClose(i64 file);
i64 diskLeft(const char *folder);
i64 memoryLeft();                       // what the app may still take; INT64_MAX: not known
void rest();                            // lets others run for a moment

// ------------------------------------------------------------------ small things

static inline u64 load(const void *p) { u64 v; __builtin_memcpy(&v, p, 8); return v; }
static inline int wide(u32 v) { return v ? 32 - __builtin_clz(v) : 0; }
template <class T> static inline T least(T a, T b) { return b < a ? b : a; }
template <class T> static inline T most(T a, T b) { return a < b ? b : a; }
template <class T> static inline T add(T &x, T v) { return __atomic_fetch_add(&x, v, __ATOMIC_RELAXED); }
template <class T> static inline T get(const T &x) { return __atomic_load_n(&x, __ATOMIC_ACQUIRE); }
template <class T> static inline void put(T &x, T v) { __atomic_store_n(&x, v, __ATOMIC_RELEASE); }
struct At { void *p; }; }
inline void *operator new(size_t, notes::At a) noexcept { return a.p; }
namespace notes {
template <class T> static inline void new_(T &x) { ::new (At{ &x }) T(); }
/// A new one in memory of its own; null: there is none.
template <class T> static T *made() { void *p = take(sizeof(T)); return p ? ::new (At{ p }) T() : nullptr; }
template <class T> static void gone(T *p) { if (p) { p->~T(); give(p); } }
template <class T> static inline void clear(T *p, size_t n) { __builtin_memset((void *)p, 0, n * sizeof(T)); }
struct Lock { u32 v = 0; void in() { while (__atomic_exchange_n(&v, 1u, __ATOMIC_ACQUIRE)) rest(); } void out() { __atomic_store_n(&v, 0u, __ATOMIC_RELEASE); } };

/// A list that grows. Where there is no memory for that, it stays as it is, and full tells so.
template <class T> struct List {
    T *a = nullptr; i64 n = 0, room = 0;
    bool fit(i64 want) {
        if (want <= room) return true;
        const i64 r = most(want, most<i64>(16, room + room / 2)); T *b = (T *)take((size_t)r * sizeof(T)); if (!b) return false;
        if (n) __builtin_memcpy((void *)b, a, (size_t)n * sizeof(T)); give(a); a = b; room = r; return true;
    }
    bool add(const T &x) { if (n == room && !fit(n + 1)) return false; a[n++] = x; return true; }
    void free() { give(a); a = nullptr; n = room = 0; }
};
/// In order of what key gives (unsigned, 64 bits), equal ones as they were. tmp: as much room again.
template <class T, class F> static void order(T *a, T *tmp, i64 n, F key) {
    u64 all = 0, one = n ? key(a[0]) : 0; for (i64 i = 0; i < n; i++) all |= key(a[i]) ^ one;
    for (int sh = 0; sh < 64; sh += 8) {
        if (!(all >> sh & 255)) continue;
        i64 c[257] = {}; for (i64 i = 0; i < n; i++) c[(key(a[i]) >> sh & 255) + 1]++; for (int i = 0; i < 256; i++) c[i + 1] += c[i];
        for (i64 i = 0; i < n; i++) tmp[c[key(a[i]) >> sh & 255]++] = a[i]; __builtin_memcpy((void *)a, tmp, (size_t)n * sizeof(T));
    }
}

/// The song's time: ticks to microseconds, and to units of it.
struct Clock {
    struct Part { i64 tick, sum, each, q; double r, m; };       // from tick on: sum + (ticks since) * each, over div, are microseconds. (q, r: sum in units, and what is left of it; m: each)
    Part *part = nullptr; int n = 0; i64 div = 1, unit = 10; double inv = 1;
    void ready() { const i64 d = div * unit; inv = 1.0 / (double)d; for (int i = 0; i < n; i++) { Part &a = part[i]; a.q = a.sum / d; a.r = (double)(a.sum % d) + 0.5; a.m = (double)a.each; } }
    /// The part that a tick is in; hint: where to look first.
    int find(i64 tick, int hint = 0) const {
        if (hint < n && part[hint].tick <= tick && (hint + 1 >= n || part[hint + 1].tick > tick)) return hint;
        int lo = 0, hi = n; while (hi - lo > 1) { const int m = (lo + hi) / 2; if (part[m].tick <= tick) lo = m; else hi = m; } return lo;
    }
    i64 us(i64 tick, int p) const { return (part[p].sum + (tick - part[p].tick) * part[p].each) / div; }
    /// (whole numbers in doubles: exact as long as they are below 2^50)
    /// The first tick that is at time t or later.
    i64 tick(i64 t) const {
        int lo = 0, hi = n; while (hi - lo > 1) { const int m = (lo + hi) / 2; if (part[m].q < t) lo = m; else hi = m; } const Part &a = part[lo]; if (t <= a.q) return a.tick;
        const double x = ((double)(t - a.q) * (double)(div * unit) - (a.r - 0.5)) / a.m; if (x > 1e14) return INT64_MAX >> 1; i64 k = a.tick + most<i64>(0, (i64)x); while (k > a.tick && time(k - 1, lo) >= t) k--; while (time(k, lo) < t) k++; return lo + 1 < n ? least(k, part[lo + 1].tick) : k;
    }
    i32 time(i64 tick, int p) const { const Part &a = part[p]; const double x = (double)(tick - a.tick) * a.m; return x < 1e15 ? (i32)a.q + (i32)((a.r + x) * inv) : (i32)((a.sum + (tick - a.tick) * a.each) / (div * unit)); }
};

// ------------------------------------------------------------------ packed blocks

enum { EACH = 128, MOST = 240, CHUNK = 1 << 15, CHUNKS = 1 << 17 };      // notes to a block, and more words of 8 bytes than it can take; words to a chunk (256 KB); chunks at most (32 GB)
const u32 OPEN = 0x80000000u; const i64 LONGEST = 1LL << 36;        // (ticks to a song: some days)

/// A note while the song is read. t, e: start and end, in ticks from somewhere; e with OPEN: it has no end yet, and the rest is a link. look: colour, velocity << 16, key << 24.
struct Rec { u32 t, e, look; };
/// Where a block is, and in the song's units of time when its first note starts and its last one ends.
struct Block { i32 first, last; u32 at; };

/* A block, in words of 64 bits. The first: its notes - 1 (7 bits); of the starts: whether they are steps from one to the next (1; else from the first), their width (6) and what they are multiples of (5);
   of the lengths: width (6), multiples (5), whether by a list (1); of the colours: width (5), list (1); of the velocities: width (3), how (2: from the least, by which there are, by the colour), the least (4);
   colours in the list - 1 (7), lengths in the list - 1 (5). The second: the first note's tick (40), the least colour (16).
   Then what is not in whole words, up to the next one: the least length (32), the lists of lengths and colours (16 each), the velocities there are (16), or those of the listed colours (4 each).
   Then starts, lengths, colours, velocities, each from a word on. A length counts from 1; 0: the note is never let go. */
static const u16 GRID[4] = { 1, 3, 5, 15 };
struct Head {
    int n, ws, gs, wl, gl, wc, wv, how, v0, nc, nl; bool steps, listL, listC; i64 tick; u16 c0;
    void read(const u64 *p) {
        const u64 a = p[0]; n = (int)(a & 127) + 1; steps = a >> 7 & 1; ws = a >> 8 & 63; gs = a >> 14 & 31; wl = a >> 19 & 63; gl = a >> 25 & 31; listL = a >> 30 & 1; wc = a >> 31 & 31; listC = a >> 36 & 1; wv = a >> 37 & 7; how = a >> 40 & 3; v0 = a >> 42 & 15;
        nc = (int)(a >> 46 & 127) + 1; nl = (int)(a >> 53 & 31) + 1; tick = (i64)(p[1] & ((1ULL << 40) - 1)); c0 = (u16)(p[1] >> 40);
    }
    void write(u64 *p) const {
        p[0] = (u64)(n - 1) | (u64)steps << 7 | (u64)ws << 8 | (u64)gs << 14 | (u64)wl << 19 | (u64)gl << 25 | (u64)listL << 30 | (u64)wc << 31 | (u64)listC << 36 | (u64)wv << 37 | (u64)how << 40 | (u64)v0 << 42 | (u64)(nc - 1) << 46 | (u64)(nl - 1) << 53;
        p[1] = (u64)tick | (u64)c0 << 40;
    }
    /// Bytes between the head and the first whole word after them.
    int loose() const { return 4 + (listL ? nl * 2 : 0) + (listC ? nc * 2 : 0) + (how == 1 ? 2 : how == 2 ? (nc + 1) / 2 : 0); }
    static int words(int n, int w) { return (n * w + 63) >> 6; }
    int words() const { return 2 + (loose() + 7) / 8 + words(n, ws) + words(n, wl) + words(n, wc) + words(n, wv); }
};
static inline u32 times(int g) { return (u32)GRID[g & 3] << (g >> 2); }

/// 64 numbers of W bits into W words; written out for each width, so the compiler can do its best with each.
template <int W> static void squeeze(const u32 *in, u64 *out) { u64 a = 0; int have = 0; for (int i = 0; i < 64; i++) { a |= (u64)in[i] << have; have += W; if (have >= 64) { *out++ = a; have -= 64; a = have ? (u64)in[i] >> (W - have) : 0; } } }
typedef void Squeeze(const u32 *, u64 *);
static Squeeze *const SQUEEZE[33] = { nullptr, squeeze<1>, squeeze<2>, squeeze<3>, squeeze<4>, squeeze<5>, squeeze<6>, squeeze<7>, squeeze<8>, squeeze<9>, squeeze<10>, squeeze<11>, squeeze<12>, squeeze<13>, squeeze<14>, squeeze<15>, squeeze<16>,
    squeeze<17>, squeeze<18>, squeeze<19>, squeeze<20>, squeeze<21>, squeeze<22>, squeeze<23>, squeeze<24>, squeeze<25>, squeeze<26>, squeeze<27>, squeeze<28>, squeeze<29>, squeeze<30>, squeeze<31>, squeeze<32> };
static u64 *pack(const u32 *x, int n, int w, u64 *o) {
    if (!w) return o;
    for (; n >= 64; n -= 64, x += 64, o += w) SQUEEZE[w](x, o);
    if (n) { u64 a = 0; int have = 0; for (int i = 0; i < n; i++) { a |= (u64)x[i] << have; have += w; if (have >= 64) { *o++ = a; have -= 64; a = have ? (u64)x[i] >> (w - have) : 0; } } if (have) *o++ = a; }
    return o;
}
/// W words into 64 numbers of W bits.
template <int W, int I> static inline __attribute__((always_inline)) u32 piece(const u64 *p) { constexpr int at = W * I, k = at >> 6, sh = at & 63; const u64 v = sh + W > 64 ? p[k] >> sh | p[k + 1] << ((64 - sh) & 63) : p[k] >> sh; return (u32)(v & ((1ULL << W) - 1)); }
template <int W> static void spread(const u64 *p, u32 *o) {
    #define EIGHT(i) o[i] = piece<W, i>(p); o[i + 1] = piece<W, i + 1>(p); o[i + 2] = piece<W, i + 2>(p); o[i + 3] = piece<W, i + 3>(p); o[i + 4] = piece<W, i + 4>(p); o[i + 5] = piece<W, i + 5>(p); o[i + 6] = piece<W, i + 6>(p); o[i + 7] = piece<W, i + 7>(p);
    EIGHT(0) EIGHT(8) EIGHT(16) EIGHT(24) EIGHT(32) EIGHT(40) EIGHT(48) EIGHT(56)
    #undef EIGHT
}
typedef void Spread(const u64 *, u32 *);
static Spread *const SPREAD[25] = { nullptr, spread<1>, spread<2>, spread<3>, spread<4>, spread<5>, spread<6>, spread<7>, spread<8>, spread<9>, spread<10>, spread<11>, spread<12>, spread<13>, spread<14>, spread<15>, spread<16>, spread<17>, spread<18>, spread<19>, spread<20>, spread<21>, spread<22>, spread<23>, spread<24> };
/// n numbers of w bits; may look at up to 7 bytes after them.
static inline void unpack(const u64 *p, int n, int w, u32 *o) {
    if (!w) { clear(o, (size_t)n); return; }
    if (w <= 24) for (; n >= 64; n -= 64, p += w, o += 64) SPREAD[w](p, o);
    const u8 *b = (const u8 *)p; const u64 mask = (1ULL << w) - 1;
    for (int i = 0, at = 0; i < n; i++, at += w) o[i] = (u32)(load(b + (at >> 3)) >> (at & 7) & mask);
}
static inline u32 one(const u64 *p, int i, int w) { const int at = i * w; return (u32)(load((const u8 *)p + (at >> 3)) >> (at & 7) & ((1ULL << w) - 1)); }

/// What the numbers that were put together (their OR) are all multiples of; x / that then.
static int grid(u32 *x, int n, u32 any) {
    if (!any) return 0;
    const int sh = least(7, __builtin_ctz(any)); u32 no3 = 0, no5 = 0;
    for (int i = 0; i < n; i++) { const u32 v = x[i] >> sh; x[i] = v; no3 |= v * 0xAAAAAAABu > 0x55555555u; no5 |= v * 0xCCCCCCCDu > 0x33333333u; }
    const int g = (no3 ? 0 : 1) + (no5 ? 0 : 2); if (g) { const u32 inv = g == 1 ? 0xAAAAAAABu : g == 2 ? 0xCCCCCCCDu : 0xEEEEEEEFu; for (int i = 0; i < n; i++) x[i] *= inv; }
    return g | sh << 2;
}


// ------------------------------------------------------------------ a song

/// How often things happen: sums from the beginning on for each bin of time, as 16 bits from every 64th, or as they are where that is too little.
struct Tally {
    u32 *base = nullptr; u16 *more = nullptr; int n = 0;
    u32 at(i64 i) const { return more ? base[i >> 6] + more[i] : base[i]; }
    /// Takes a (n numbers): keeps it, or gives it back.
    bool make(u32 *a, int count) {
        n = count; base = a; bool fits = true; for (int i = 0; i < n && fits; i++) fits = a[i] - a[i & ~63] < 65536;
        if (!fits) return true;
        u32 *b = (u32 *)take(((size_t)(n + 63) >> 6) * 4); u16 *m = (u16 *)take((size_t)n * 2); if (!b || !m) { give(b); give(m); return true; }
        for (int i = 0; i < n; i++) { if (!(i & 63)) b[i >> 6] = a[i]; m[i] = (u16)(a[i] - a[i & ~63]); } give(a); base = b; more = m; return true;
    }
    void free() { give(base); give(more); base = nullptr; more = nullptr; }
};
/// The most so far: the bins at which it grows.
struct Peaks {
    struct Step { i32 bin, v; }; List<Step> s;
    int at(i64 bin) const { i64 lo = 0, hi = s.n; while (lo < hi) { const i64 m = (lo + hi) / 2; if (s.a[m].bin <= bin) lo = m + 1; else hi = m; } return lo ? s.a[lo - 1].v : 0; }
};
/// Where the playing can begin: at[track * 3]: where in the track (40 bits), ticks until its event there (48), the running status (8). set: pairs of a place (channel * 131 + what) and the message it was last set by.
struct Mark { i64 tick; u32 *at; u32 *set; int sets; };

struct Score;
/// The chunks of the page file that are in memory at present: read whole, a moment before they are needed or else when they are. No more than it is told to keep; with none at all, blocks are read one by one.
struct Pages {
    struct Slot { u64 *w; i64 chunk; i32 pins; u32 used; };     // (pins: who is looking at it; -1: it is being filled)
    const Score *s = nullptr; Slot *slot = nullptr; u32 *where = nullptr, *order = nullptr; i32 *from = nullptr, *to = nullptr; int slots = 0, most_ = 0; i64 paged = 0; u32 turn = 1; Lock lock;     // (where: by chunk, its slot + 1; order: the file's chunks by time; from, to: when their first notes start)
    bool make(const Score *s, i64 bytes); ~Pages() { if (slot) for (int i = 0; i < most_; i++) give(slot[i].w); give(slot); give(where); give(order); give(from); give(to); }
    const u64 *read(i64 chunk, i64 at, u64 *into); bool bring(i64 chunk);
    /// Has what begins from a to b (in the song's units), as far as there is room: for a thread of its own.
    void ahead(i32 a, i32 b, const bool &stop);
    /// Keeps no more than that much from now on.
    void less(i64 bytes);
};
struct Score {
    int tracks = 0, division = 0, format = 0, colors = 0, minNote = 127, maxNote = 0; i64 notes = 0, events = 0, totalUs = 0, firstNoteUs = 0; Clock clock;
    struct Span { i64 from, to; } *span = nullptr;
    struct Change { i64 tick; int track, type, value; }; List<Change> change;       // tempo (0x51) and time signature (0x58) changes, in order
    /// The blocks of key k: from keyAt[k] to keyAt[k + 1]. peak: the latest end in all blocks of a key up to and with every 16th.
    i64 keyAt[129] = {}, keyNotes[128] = {}; i32 *first = nullptr, *last = nullptr, *peak = nullptr; u32 *at = nullptr;
    /// Where the chunks are: an address, or the place in the page file * 2 + 1.
    u64 *table = nullptr; i64 chunks = 0, held = 0, paged = 0, file = -1; Pages pages; struct Short { i64 chunk; int words; }; List<Short> shorts;       // (shorts: those with fewer words than the others)
    int size(i64 chunk) const { for (i64 i = 0; i < shorts.n; i++) if (shorts.a[i].chunk == chunk) return shorts.a[i].words; return CHUNK; }
    int bin = 1000, bins = 0; Tally begun, ended, ccs; Peaks nps, poly; List<Mark> marks;
    ~Score() {
        if (table) for (i64 i = 0; i < chunks; i++) if (!(table[i] & 1)) give((void *)table[i]);
        give(table); give(span); change.free(); give(first); give(last); give(peak); give(at); give(clock.part); begun.free(); ended.free(); ccs.free(); nps.s.free(); poly.s.free(); for (i64 i = 0; i < marks.n; i++) { give(marks.a[i].at); give(marks.a[i].set); } marks.free(); shorts.free();
        if (file != -1) diskClose(file);
    }
    i64 binOf(i64 us) const { return least<i64>(bins - 1, us / bin); }
    /// Moves notes from memory to the page file until no more than that is held, where the system is short of memory. Nobody may be looking at them meanwhile. age: how often that was done.
    /// To give memory back while the song is in use, in three steps: copies notes to the page file until no more than keep stay (nobody has to wait; stop ends it); then, while nobody looks at them, they are taken from there (the short part);
    /// and what they took in memory is given back. Null: there is nothing to do, or it can't be done.
    struct Moved { u64 *at = nullptr; i64 end = 0, less = 0; }; Moved copy(i64 keep, const char *folder, const bool &stop); void swap(Moved &m); void drop(Moved &m); u32 age = 0;
};

// ------------------------------------------------------------------ reading the file

/// A track as it is read: from memory, or a buffer at a time.
struct Tape {
    const u8 *p = nullptr, *e = nullptr; i64 at = 0, end = 0, tick = 0; u8 *buf = nullptr; int room = 0, run = 0;       // p: the next event (its delta is read: it is due at tick); at: the file's place of e; run: the running status
    i64 pos() const { return at - (e - p); }
};
/// The song's file, open, or its bytes; and how its tracks are read.
struct Source {
    i64 file = -1; const u8 *whole = nullptr;
    /// Has the next 32 bytes in the buffer, if there are as many.
    void fill(Tape &k) const {
        if (k.e - k.p >= 32 || k.at >= k.end) return;
        const int left = (int)(k.e - k.p); for (int i = 0; i < left; i++) k.buf[i] = k.p[i];
        const i64 want = least<i64>(k.room - left, k.end - k.at), got = diskRead(file, k.at, k.buf + left, want); k.p = k.buf; k.e = k.buf + left + got; k.at += got; if (got < want) k.end = k.at;
    }
    void start(Tape &k, i64 pos, i64 end, i64 tick, int run) const { k.tick = tick; k.run = run; k.end = end; if (whole) { k.p = whole + pos; k.e = whole + end; k.at = end; } else { k.p = k.e = k.buf; k.at = pos; } }
    static i64 var(Tape &k, bool &bad) { i64 v = 0; for (int i = 0; i < 5; i++) { if (k.p >= k.e) { bad = true; return 0; } const int c = *k.p++; v = v << 7 | (c & 127); if (c < 128) return v; } return v; }
    static int over(Tape &k) { k.p = k.e; k.at = k.end; return -1; }
    bool delta(Tape &k) const { fill(k); if (k.p >= k.e) return false; bool bad = false; const i64 d = var(k, bad); if (bad || k.p >= k.e) { over(k); return false; } k.tick += d; return k.tick < LONGEST; }
    /// A note's beginning or end, and the delta after it, where that is as simple as nearly always: the same as event and delta. False: nothing was read, those have to.
    static inline __attribute__((always_inline)) bool note(Tape &k, int &st, int &d1, int &d2) {
        const u8 *p = k.p; if (k.e - p < 40) return false;
        int c = *p; if (c >= 128) { if ((c & 0xE0) != 0x80) return false; p++; } else { c = k.run; if ((c & 0xE0) != 0x80) return false; }
        if ((p[0] | p[1]) & 0x80) return false; 
        i64 d = p[2]; const u8 *q = p + 3; if (d & 0x80) { if (*q & 0x80) return false; d = (d & 0x7F) << 7 | *q++; } if (k.tick + d >= LONGEST) return false;
        d1 = p[0]; d2 = p[1]; k.run = st = c; k.p = q; k.tick += d; return true;
    }
    /// Reads the event after its delta. 1: a channel event (st, d1, d2); 2: tempo or time signature (st its type, d1 its value); 0: another; -1: the track's end, or where it is damaged.
    static int event(Tape &k, int &st, int &d1, int &d2) {
        int c = *k.p++; if (c < 128) { if (!k.run) return over(k); k.p--; c = k.run; }
        if (c < 0xF0) { k.run = st = c; const bool one = (c & 0xE0) == 0xC0; if (k.e - k.p < (one ? 1 : 2)) return over(k); d1 = *k.p++; d2 = one ? 0 : least<int>(127, *k.p++); return d1 >= 128 ? 0 : 1; }      // (keys past 127: dropped)
        k.run = 0; const bool meta = c == 0xFF; int type = 0; if (meta) { if (k.p >= k.e) return over(k); type = *k.p++; } else if (c != 0xF0 && c != 0xF7) return over(k);
        bool bad = false; const i64 n = var(k, bad); if (bad || n > k.e - k.p + (k.end - k.at)) return over(k);
        const u8 *a = k.p; if (n <= k.e - k.p) k.p += n; else { k.at += n - (k.e - k.p); k.p = k.e; }
        if (!meta) return 0;
        if (type == 0x2F) return over(k);
        if (type == 0x51 && n == 3) { d1 = a[0] << 16 | a[1] << 8 | a[2]; st = type; return d1 > 0 ? 2 : 0; }
        if (type == 0x58 && n == 4) { d1 = a[0] << 8 | a[1]; st = type; return 2; }
        return 0;
    }
};
struct Reader;
/// Where one thread writes packed blocks: a chunk of its own at a time.
struct Pen {
    Reader *r = nullptr; bool brief = false; u64 *w = nullptr, *own = nullptr; i64 chunk = 0; int used = CHUNK; u32 mark = 0, *seen = nullptr; int hint = 0; i64 kept = -1;     // (kept: its last full chunk in memory; seen: by colour, mark << 7 | its place in the block's list)
    u64 *room(int words, u32 &at) { if (used + words >= CHUNK && !next()) return nullptr; at = (u32)(chunk << 15 | used); u64 *p = w + used; used += words; return p; }     // (a word is left: unpack may look there)
    bool next(); bool flush();
    bool block(const Rec *x, int n, i64 base, Block &b);
    void free() { give(own); give(seen); own = nullptr; seen = nullptr; w = nullptr; }
};
/// A block that isn't full yet, or has notes that still sound.
struct Raw { i64 base, block; int n, missing, key; bool full; Rec r[EACH]; };
/// A stretch of the song, read by one thread.
struct Part {
    i64 from, to, first = INT64_MAX, events = 0; List<Block> key[128]; i64 notes[128] = {};
    struct Stray { u32 place; i64 tick; }; List<Stray> strays;      // ends of notes that began before it (place: track * 16 + channel, and the key)
    struct Rest { u32 place; int slot; i64 block, tick; }; List<Rest> rest;       // its own notes that sound on, of each place the oldest first
    List<u64> late;     // its blocks (key << 36 | block) with such notes: packed for now, and once more when the ends are known
    List<Mark> marks; u32 set[16 * 131];
};
struct Worker {
    Rec *a = nullptr, *b = nullptr; int n = 0, room = 0, touch = 0, blocks = 0; i32 head[2048], touched[2048]; List<Raw *> raw; List<int> idle; int tail[128];
    struct Left { u32 place; int id; }; List<Left> left; u32 *page = nullptr; List<u32> heads, slots; Pen pen, late; Tape *tape = nullptr; u8 *buffer = nullptr; int *live = nullptr;
    struct Tick { u32 on, off, cc; } *ticks = nullptr; u32 tickRoom = 0; bool byTick = false; i64 setTick[16 * 131]; int hint = 0;
};

struct Reader : Source {
    enum { FINE, NOT_MIDI, DAMAGED, NO_TRACKS, MEMORY, NO_FILE, NO_ROOM, LARGE, UNREADABLE };
    // --- given: the open file, the folder for the page file, most bytes of notes in memory (0: all go to the file), how much memory the system has to have left all the time, how many threads will work, most bytes for reading
    Score *s = nullptr; i64 size = 0; const char *folder = ""; i64 memory = INT64_MAX, lack = 0, buffers = 48 << 20; int cores = 1; i64 partEvents = 1000000, leastUnit = 1 << 17;      // (the last two: smaller ones for tests)
    // --- told, while it works
    i64 pulled = 0, counted = 0, events = 0, ons = 0, tracksDone = 0, built = 0, placed = 0; int error = FINE; bool stop = false;
    void fail(int why) { int none = FINE; __atomic_compare_exchange_n(&error, &none, why, false, __ATOMIC_RELAXED, __ATOMIC_RELAXED); put(stop, true); }

    u8 *mine = nullptr; int *order_ = nullptr; Score::Change *spare = nullptr; Lock lock, disk;
    enum { CELLS = 4096 }; struct Density { i64 all[CELLS], sound[CELLS]; int grain; } *density = nullptr;       // (events, and notes begun less notes ended, in each 1 << grain ticks)
    struct Place { i64 pos, tick; int run; }; List<Place> *places = nullptr; int placesOf = 0; u32 *used = nullptr; int *colorOf = nullptr; i64 lastTick = 0, gap = 256; int grain = 0;
    Part *part = nullptr; int parts = 0; Worker *worker = nullptr; i64 next = 0, unitEvents = 0, apart = 0; u32 *begun = nullptr, *ended = nullptr, *ccs = nullptr; int per = 1;
    struct Patch { u64 where; i64 tick; }; List<Patch> patches; List<i64> brief;      // (where: part << 50 | key << 43 | block << 7 | slot; brief: chunks that are needed only while reading)

    ~Reader();
    // --- in this order; each: called by every thread at once with its number, the others by one
    bool open(); bool wantsWhole() const { return size <= least<i64>(buffers * 2, most<i64>(memory / 4, 16 << 20)); }
    bool room(); void pull(int); void count(int me); bool plan(); void build(int me); bool join(); void patch(int me); bool finish();

    // --- a track
    struct Sum { i64 events, ons; u32 used; };
    bool tally(Tape &k, i64 limit, Sum &c, List<Score::Change> *change, int track);

    // --- a stretch of the song
    /// One track in one unit: where its notes go. said: how many of them are counted; off: ends that are not.
    struct Hand { Worker *w; Part *x; i64 from; u32 limit, place, off, look[16]; Worker::Tick *ticks; int n, said; };
    void said(Hand &g, u32 t); void begin(Hand &g, u32 c, u32 t, u32 v); void end(Hand &g, u32 c, u32 t); void other(Hand &g, u32 t, u32 st, u32 d1, u32 d2); bool wider(Worker &w); u32 quick(Hand &g, Tape &k, u32 t);
    void stretch(Worker &w, Part &x); bool gather(Worker &w, Part &x, Tape &k, i64 from, i64 to, int track); void sort(Worker &w, u32 span, u32 *keys); bool deal(Worker &w, Part &x, i64 from, const u32 *keys); bool full(Worker &w, Part &x, int id, bool late = false); bool older(Worker &w, Part &x, u32 place, i64 tick);
    void bins(Worker &w, i64 from, u32 span); int raw(Worker &w); bool mark(Worker &w, Part &x, i64 from); void hit(u32 *a, i64 tick, int d, int &hint) { hint = s->clock.find(tick, hint); add<u32>(a[least<i64>(s->bins - 1, s->clock.time(tick, hint) / per)], (u32)d); }
};

// ------------------------------------------------------------------ writing packed blocks

inline bool Pen::flush() {
    if (!w || w != own) return true;      // (one in memory can be gone on with)
    const i64 to = (i64)(r->s->table[chunk] >> 1); w = nullptr; const int n = used; used = CHUNK; if (diskWrite(r->s->file, to, own, (i64)(n + 1) * 8)) return true;
    r->fail(Reader::NO_ROOM); return false;
}
inline bool Pen::next() {
    Score &s = *r->s; if (w && w != own) kept = chunk; if (!flush()) return false;
    chunk = add<i64>(s.chunks, 1); if (chunk >= CHUNKS) { r->fail(Reader::LARGE); return false; } s.table[chunk] = 0; if (brief) { r->lock.in(); const bool ok = r->brief.add(chunk); r->lock.out(); if (!ok) { r->fail(Reader::MEMORY); return false; } }
    // (in memory while there is room for it, and the system still has plenty)
    if (add<i64>(s.held, CHUNK * 8) + CHUNK * 8 <= r->memory && ((chunk & 15) || memoryLeft() > r->lack)) { w = (u64 *)take(CHUNK * 8); if (w) { s.table[chunk] = (u64)w; used = 0; return true; } r->memory = 0; }
    add<i64>(s.held, -CHUNK * 8); r->lock.in(); if (s.file == -1) s.file = diskTemp(r->folder); const bool ok = s.file != -1; r->lock.out(); if (!ok) { r->fail(Reader::NO_FILE); return false; }
    // (where not even a buffer can be had, its last chunk goes to the file and leaves its place)
    if (!own && !(own = (u64 *)take(CHUNK * 8))) { if (kept < 0) { r->fail(Reader::MEMORY); return false; } const i64 to = add<i64>(s.paged, CHUNK * 8); own = (u64 *)s.table[kept]; s.table[kept] = (u64)to << 1 | 1; add<i64>(s.held, -CHUNK * 8); if (!diskWrite(s.file, to, own, CHUNK * 8)) { r->fail(Reader::NO_ROOM); return false; } kept = -1; }
    const i64 at = add<i64>(s.paged, CHUNK * 8); s.table[chunk] = (u64)at << 1 | 1; if (!(at >> 18 & 63) && diskLeft(r->folder) < 200 << 20) { r->fail(Reader::NO_ROOM); return false; }
    w = own; used = 0; return true;
}
inline bool Pen::block(const Rec *x, int n, i64 base, Block &b) {
    u32 S[EACH + 4], L[EACH], C[EACH], V[EACH], any = 0, l0 = ~0u, l1 = 0, c0 = ~0u, c1 = 0, v0 = 15, v1 = 0, ends = 0, open = 0; const u32 t0 = x[0].t;
    for (int i = 0; i < n; i++) {
        const u32 t = x[i].t, e = x[i].e, k = x[i].look, never = 0u - (e >> 31), l = (e - t + 1) & ~never; L[i] = l; l0 = least(l0, l); l1 = most(l1, l); ends = most(ends, e & ~never); open = most(open, never & (u32)(i + 1));
        const u32 c = k & 65535, v = ((k >> 16 & 127) * 15 + 63) * 8257 >> 20; C[i] = c; V[i] = v; c0 = least(c0, c); c1 = most(c1, c); v0 = least(v0, v); v1 = most(v1, v); S[i] = t;
    }
    Head h; h.n = n; h.tick = base + t0; h.c0 = (u16)c0; h.v0 = (int)v0; h.nc = h.nl = 1; h.listL = h.listC = false; h.how = 0; const u32 far = S[n - 1] - t0;
    for (int i = n - 1; i > 0; i--) any |= S[i] - S[i - 1]; h.steps = wide(any) < wide(far); if (h.steps) for (int i = n - 1; i > 0; i--) S[i] -= S[i - 1]; else { any = 0; for (int i = 0; i < n; i++) any |= S[i] -= t0; } S[0] = 0;
    h.gs = grid(S, n, any); h.ws = wide(any / times(h.gs)); 
    any = 0; if (l1 != l0) for (int i = 0; i < n; i++) any |= L[i] -= l0; h.gl = grid(L, n, any); h.wl = wide((l1 - l0) / times(h.gl));
    // --- few different lengths, colours or velocities: a list of them, and each note's place in it
    u16 lens[32], cols[EACH]; u8 vels[EACH];
    if (h.wl > 2 && h.wl <= 16) {
        u32 tag[64] = {}; int k = 0; const int more = least(32, n * (h.wl - 1) / 20); u8 at[EACH];
        for (int i = 0; i < n; i++) { u32 o = L[i] * 0x9E3779B1u >> 26; while (tag[o] && lens[tag[o] - 1] != L[i]) o = (o + 1) & 63; if (!tag[o]) { if (k == more || (i == 31 && k > 16)) { k = 0; break; } lens[k++] = (u16)L[i]; tag[o] = (u32)k; } at[i] = (u8)(tag[o] - 1); }
        if (k) { const int wk = wide((u32)k - 1); if (k * 16 + n * wk < n * h.wl) { h.listL = true; h.nl = k; h.wl = wk; for (int i = 0; i < n; i++) L[i] = at[i]; } }
    }
    h.wc = wide(c1 - c0); u32 there = 0, by = 0; for (int i = 0; i < n; i++) there |= 1u << V[i]; h.wv = wide(v1 - v0); const int nv = __builtin_popcount(there), wm = wide((u32)nv - 1); int cost = n * h.wv; if (16 + n * wm < cost) { h.how = 1; cost = 16 + n * wm; }
    if (h.wc > 1) {
        mark += 2; if (mark >= 1u << 25) { clear(seen, 65536); mark = brief ? 3 : 2; } int k = 0; const int more = least<int>(EACH, n * h.wc / 17); u8 at[EACH];
        for (int i = 0; i < n; i++) { u32 &o = seen[C[i]]; if (o >> 7 != mark) { if (k == more || (i < 32 && k > 2 * h.wc + 6)) { k = 0; break; } o = mark << 7 | (u32)k; vels[k] = (u8)V[i]; cols[k++] = (u16)C[i]; } at[i] = (u8)(o & 127); by |= vels[at[i]] ^ V[i]; }
        if (k) {
            const int wk = wide((u32)k - 1), plain = n * h.wc + cost, bits = k * 16 + n * wk, joint = by ? 1 << 30 : (k + 1) / 2 * 8;
            if (bits + least(cost, joint) < plain) { h.listC = true; h.nc = k; h.wc = wk; if (joint < cost) { h.how = 2; h.wv = 0; } for (int i = 0; i < n; i++) C[i] = at[i]; }
        }
    }
    if (!h.listC && h.wc) for (int i = 0; i < n; i++) C[i] -= c0;
    if (h.how == 0) { if (h.wv) for (int i = 0; i < n; i++) V[i] -= v0; } else if (h.how == 1) { h.wv = wm; for (int i = 0; i < n; i++) V[i] = (u32)__builtin_popcount(there & ((1u << V[i]) - 1)); }
    // --- down with it
    u64 *o = room(h.words(), b.at); if (!o) return false;
    h.write(o); o += 2; const int loose = h.loose(); o[(loose - 1) >> 3] = 0; u8 *p = (u8 *)o; __builtin_memcpy(p, &l0, 4); p += 4;
    if (h.listL) { __builtin_memcpy(p, lens, (size_t)h.nl * 2); p += h.nl * 2; } if (h.listC) { __builtin_memcpy(p, cols, (size_t)h.nc * 2); p += h.nc * 2; }
    if (h.how == 1) { const u16 m = (u16)there; __builtin_memcpy(p, &m, 2); } else if (h.how == 2) for (int i = 0; i < h.nc; i += 2) p[i >> 1] = (u8)(vels[i] | (i + 1 < h.nc ? vels[i + 1] << 4 : 0));
    o += (loose + 7) >> 3; o = pack(S, n, h.ws, o); o = pack(L, n, h.wl, o); o = pack(C, n, h.wc, o); pack(V, n, h.wv, o);
    const Clock &c = r->s->clock; int q = c.find(h.tick, hint); hint = q; b.first = c.time(h.tick, q); q = c.find(base + ends, q); b.last = l1 ? c.time(base + ends, q) : INT32_MIN; if (open) { const i64 t = base + x[open - 1].t; b.last = most(b.last, c.time(t, c.find(t, q)) - 1); }
    return true;
}

// ------------------------------------------------------------------ reading: the file, then each track once to count it

inline Reader::~Reader() {
    give(mine); give(order_); if (places) for (int i = 0; i < placesOf; i++) places[i].free(); give(places); give(used); give(colorOf); give(density); patches.free(); brief.free(); give(begun); give(ended); give(ccs);
    if (worker) for (int i = 0; i < cores; i++) { Worker &w = worker[i]; give(w.a); give(w.b); for (i64 k = 0; k < w.raw.n; k++) give(w.raw.a[k]); w.raw.free(); w.idle.free(); w.left.free(); give(w.page); w.heads.free(); w.slots.free(); w.pen.free(); w.late.seen = nullptr; w.late.free(); give(w.tape); give(w.buffer); give(w.live); give(w.ticks); } give(worker);
    if (part) for (int i = 0; i < parts; i++) { Part &x = part[i]; for (List<Block> &k : x.key) k.free(); x.strays.free(); x.rest.free(); x.late.free(); for (i64 k = 0; k < x.marks.n; k++) { give(x.marks.a[k].at); give(x.marks.a[k].set); } x.marks.free(); } give(part);
}
/// Counts events from the next one on up to the first at limit or after. False: the track has ended.
inline bool Reader::tally(Tape &k, const i64 limit, Sum &c, List<Score::Change> *change, int track) {
    const u8 *q = k.p, *safe = k.e - 32; i64 t = k.tick, n = 0, on = 0; u32 run = (u32)k.run, used = c.used; bool more = true;
    while (t < limit) {
        if (q > safe) { k.p = q; fill(k); q = k.p; safe = k.e - 32; }
        if (q <= safe) {
            u64 w = load(q);
            // (two notes at once, each with its status, or with that of the last)
            if ((w & 0x808080E0808080E0ull) == 0x0000008000000080ull) {
                const i64 t2 = t + (i64)(w >> 24 & 255);
                if (t2 < limit) { const u32 a = (u32)(w >> 4) & ((u32)(w >> 16 & 255) + 127) >> 7 & 1, b = (u32)(w >> 36) & ((u32)(w >> 48 & 255) + 127) >> 7 & 1; on += a + b; used |= a << (w & 15) | b << (w >> 32 & 15); run = (u32)(w >> 32 & 255); n += 2; t = t2 + (i64)(w >> 56); q += 8; continue; }
            } else if (!(w & 0x808080808080ull) && (run & 0xE0) == 0x80) {
                const i64 t2 = t + (i64)(w >> 16 & 255);
                if (t2 < limit) { const u32 a = run >> 4 & ((u32)(w >> 8 & 255) + 127) >> 7 & 1, b = run >> 4 & ((u32)(w >> 32 & 255) + 127) >> 7 & 1; on += a + b; used |= (a | b) << (run & 15); n += 2; t = t2 + (i64)(w >> 40 & 255); q += 6; continue; }
            }
            const u8 *z = q; const u32 st = (u32)(w & 255);
            if (st < 0xF0 && (st >= 128 || run)) {
                if (st >= 128) { run = st; w >>= 8; z++; }
                const u32 d1 = (u32)(w & 255); u32 d2 = 0; if ((run & 0xE0) != 0xC0) { d2 = (u32)(w >> 8 & 255); w >>= 16; z += 2; } else { w >>= 8; z++; }
                if (d1 < 128) { n++; if ((run & 0xF0) == 0x90 && d2) { on++; used |= 1u << (run & 15); } }
                u32 d = (u32)(w & 255); z++; if (d < 128) t += d; else { i64 v = d & 127; for (int i = 0; i < 4; i++) { d = *z++; v = v << 7 | (d & 127); if (d < 128) break; } t += v; }
                q = z; continue;
            }
        }
        k.p = q; k.tick = t; k.run = (int)run; if (q >= k.e) { more = false; break; } int st, d1, d2; const int kind = event(k, st, d1, d2); if (kind < 0) { more = false; break; }
        if (kind == 1) { n++; if ((st & 0xF0) == 0x90 && d2) { on++; used |= 1u << (st & 15); } } else if (kind == 2 && change && !change->add({ t, track, st, d1 })) { fail(MEMORY); more = false; break; }
        if (!delta(k)) { more = false; break; }
        q = k.p; safe = k.e - 32; t = k.tick; run = (u32)k.run;
    }
    if (more) { k.p = q; k.tick = t; k.run = (int)run; more = t < LONGEST; }
    c.events += n; c.ons += on; c.used = used; return more;
}
inline bool Reader::open() {
    u8 d[14] = {}; i64 o = 0; const auto be = [](const u8 *b) { return (i64)((u32)b[0] << 24 | (u32)b[1] << 16 | (u32)b[2] << 8 | b[3]); };
    if (diskRead(file, 0, d, 12) == 12 && be(d) == 0x52494646 && be(d + 8) == 0x524D4944) for (i64 at = 12; at + 8 <= size; ) { u8 h[8]; if (diskRead(file, at, h, 8) < 8) break; if (be(h) == 0x64617461) { o = at + 8; break; } const i64 n = (i64)((u32)h[4] | (u32)h[5] << 8 | (u32)h[6] << 16 | (u32)h[7] << 24); at += 8 + n + (n & 1); }       // (.rmi: the song is in a RIFF file)
    if (diskRead(file, o, d, 14) < 14 || be(d) != 0x4D546864) { fail(NOT_MIDI); return false; }
    s->format = d[8] << 8 | d[9]; s->division = d[12] << 8 | d[13]; if (s->format > 2 || s->division == 0) { fail(DAMAGED); return false; }
    if (s->division & 0x8000) { int fps = -(int)(signed char)(s->division >> 8) * 100; if (fps == 2900) fps = 2997; s->clock.div = (i64)(s->division & 255) * fps; if (s->clock.div <= 0) { fail(DAMAGED); return false; } } else s->clock.div = s->division;
    List<Score::Span> l; for (i64 pos = o + 8 + most<i64>(6, be(d + 4)); pos + 8 <= size && l.n < 1 << 20; ) { u8 h[8]; if (diskRead(file, pos, h, 8) < 8) break; const i64 end = least(pos + 8 + be(h + 4), size); if (be(h) == 0x4D54726B && !l.add({ pos + 8, end })) { fail(MEMORY); break; } pos = end; }
    s->span = l.a; s->tracks = (int)l.n; if (!stop && !l.n) fail(NO_TRACKS); return !stop;
}
/// What the threads need. (whole: set if the file is to be read into memory at once)
inline bool Reader::room() {
    const size_t T = (size_t)s->tracks; order_ = (int *)take(T * 4); used = (u32 *)take(T * 4); colorOf = (int *)take(T * 64); places = (List<Place> *)take(T * sizeof *places); density = (Density *)take((size_t)cores * sizeof *density); worker = (Worker *)take((size_t)cores * sizeof *worker); s->table = (u64 *)take(CHUNKS * 8);
    if (places) { placesOf = (int)T; for (size_t i = 0; i < T; i++) places[i] = {}; } if (worker) for (int i = 0; i < cores; i++) new_(worker[i]);
    if (!order_ || !used || !colorOf || !places || !density || !worker || !s->table) { fail(MEMORY); return false; }
    clear(used, T); clear(colorOf, T * 16); clear(density, (size_t)cores); for (size_t i = 0; i < T; i++) order_[i] = (int)i;
    // (the longest track first, so that none is left to the end)
    int *tmp = (int *)take(T * 4); if (!tmp) { fail(MEMORY); return false; } order(order_, tmp, (i64)T, [this](int i) { return (u64)(size - (s->span[i].to - s->span[i].from)); }); give(tmp);
    gap = most<i64>(256, size / 1000000); if (wantsWhole()) mine = (u8 *)take((size_t)size + 8); next = 0; return true;
}
inline void Reader::pull(int) {
    const i64 piece = 4 << 20; if (!mine) return;
    for (i64 at; !stop && (at = add<i64>(next, 1) * piece) < size; ) { const i64 n = least(piece, size - at); if (diskRead(file, at, mine + at, n) < n) { fail(UNREADABLE); return; } add<i64>(pulled, n); }
}
inline void Reader::count(int me) {
    Density &d = density[me]; Tape k; List<Score::Change> mine; i64 far = 0; if (!whole) { k.room = 1 << 18; k.buf = (u8 *)take((size_t)k.room); if (!k.buf) { fail(MEMORY); return; } }
    for (i64 o; !stop && (o = add<i64>(next, 1)) < s->tracks; ) {
        const int i = order_[o]; const Score::Span &z = s->span[i]; List<Place> &pl = places[i]; Sum c = {}; i64 was = z.from, told = 0, sang = 0, placed = 0; int step = 0; start(k, z.from, z.to, 0, 0); mine.n = 0;
        bool more = delta(k); if (more && !pl.add({ k.pos(), k.tick, k.run })) fail(MEMORY);
        while (more && !stop) {
            while (k.tick >> d.grain >= CELLS) { for (int x = 0; x < CELLS; x++) { const int y = x * 2; d.all[x] = y < CELLS ? d.all[y] + d.all[y + 1] : 0; d.sound[x] = y < CELLS ? d.sound[y] + d.sound[y + 1] : 0; } d.grain++; }
            const int cell = (int)(k.tick >> d.grain), end = least<int>(CELLS, ((cell >> step) + 1) << step); const Sum b = c; more = tally(k, (i64)end << d.grain, c, &mine, i);
            const i64 n = c.events - b.events, on = c.ons - b.ons, each = n / (end - cell); for (int x = cell; x < end; x++) d.all[x] += each; d.all[cell] += n - each * (end - cell); d.sound[cell] += 2 * on - n;
            if (n < 8) step = least(step + 1, 6); else if (n > 64 && step) step--;
            if (more && c.events - placed >= gap) { placed = c.events; if (!pl.add({ k.pos(), k.tick, k.run })) fail(MEMORY); }
            if (c.events - told > 200000) { const i64 p = k.pos(); add(events, c.events - told); add(ons, c.ons - sang); add(counted, p - was); told = c.events; sang = c.ons; was = p; }
        }
        add(events, c.events - told); add(ons, c.ons - sang); add(counted, z.to - was); add<i64>(tracksDone, 1); used[i] = c.used; far = most(far, least(k.tick, LONGEST));
        lock.in(); for (i64 x = 0; x < mine.n; x++) if (!s->change.add(mine.a[x])) fail(MEMORY); lock.out();
    }
    lock.in(); lastTick = most(lastTick, far); lock.out(); mine.free(); give(k.buf);
}
inline bool Reader::plan() {
    if (stop) return false;
    const int T = s->tracks; for (int i = 0; i < T; i++) for (int c = 0; c < 16; c++) if (used[i] >> c & 1) colorOf[i * 16 + c] = s->colors++;
    List<Score::Change> &ch = s->change; Clock &k = s->clock; { Score::Change *tmp = (Score::Change *)take((size_t)(ch.n + 1) * sizeof *tmp); if (!tmp) { fail(MEMORY); return false; } order(ch.a, tmp, ch.n, [](const Score::Change &a) { return (u64)a.tick << 24 | (u64)a.track; }); give(tmp); }
    // --- the clock
    k.part = (Clock::Part *)take((size_t)(ch.n + 1) * sizeof *k.part); if (!k.part) { fail(MEMORY); return false; } const bool smpte = s->division & 0x8000; k.part[0] = { 0, 0, smpte ? 100000000 : 500000, 0, 0, 0 }; k.n = 1;
    if (!smpte) for (i64 i = 0; i < ch.n; i++) if (ch.a[i].type == 0x51) { const Clock::Part &p = k.part[k.n - 1]; const i64 sum = p.sum + (ch.a[i].tick - p.tick) * p.each; if (ch.a[i].tick == p.tick) k.n--; k.part[k.n] = { ch.a[i].tick, sum, ch.a[i].value, 0, 0, 0 }; k.n++; }
    s->events = events; s->totalUs = k.us(lastTick, k.find(lastTick)); while (s->totalUs / k.unit > INT32_MAX - 1000000) k.unit *= 10; k.ready();
    int bin = 1000; if (k.unit > 1000) bin = (int)least<i64>(k.unit, 1000000000); while (s->totalUs / bin > 1000000 && bin < 1000000000) bin *= 10; s->bin = bin; s->bins = (int)(s->totalUs / bin) + 2; per = (int)most<i64>(1, bin / k.unit);
    begun = (u32 *)take((size_t)s->bins * 4); ended = (u32 *)take((size_t)s->bins * 4); ccs = (u32 *)take((size_t)s->bins * 4); if (!begun || !ended || !ccs) { fail(MEMORY); return false; } clear(begun, (size_t)s->bins); clear(ended, (size_t)s->bins); clear(ccs, (size_t)s->bins);
    // --- how the events are spread over the song
    Density &d = density[0]; grain = 0; for (int i = 0; i < cores; i++) grain = most(grain, density[i].grain);
    for (int i = 0; i < cores; i++) { Density &x = density[i]; const int f = grain - x.grain; for (int c = 0; c < CELLS; c++) { const int to = c >> f; const i64 a = x.all[c], b = x.sound[c]; if (i == 0 && f == 0) continue; if (i == 0) { x.all[c] = x.sound[c] = 0; } d.all[to] += a; d.sound[to] += b; } }
    // --- stretches with about as many events each; fewer where very many notes sound on from one to the next
    const int cells = (int)least<i64>(CELLS, (lastTick >> grain) + 1); int want = (int)most<i64>(cores > 1 ? least<i64>(cores * 6, events / partEvents + 1) : 1, least<i64>(events / 32000000 + 1, 500)); int *cut = (int *)take((size_t)(want + 1) * 4); if (!cut) { fail(MEMORY); return false; }
    for (; ; want = most(1, want * 2 / 3)) {
        parts = 0; i64 in = 0, sound = 0, over = 0; cut[parts++] = 0;
        for (int c = 0; c < cells; c++) { if (parts < want && in * want >= events * parts && c > cut[parts - 1]) { cut[parts++] = c; over += most<i64>(0, sound); } in += d.all[c]; sound += d.sound[c]; }
        if (over < 4000000 || want <= 2) break;
    }
    part = (Part *)take((size_t)parts * sizeof *part); if (!part) { give(cut); fail(MEMORY); return false; }
    for (int i = 0; i < parts; i++) { new_(part[i]); part[i].from = (i64)cut[i] << grain; part[i].to = i + 1 < parts ? (i64)cut[i + 1] << grain : least(lastTick + 1, LONGEST); } give(cut);
    unitEvents = most(leastUnit, least<i64>(T * 64LL, 1 << 20)); apart = most<i64>(20000, events / most<i64>(4, least<i64>(500, (8LL << 20) / (T * 12LL + 2000)))); next = 0; return true;
}

// ------------------------------------------------------------------ reading: the song's stretches side by side, each in units of time that fit the processor's memory

inline int Reader::raw(Worker &w) {
    if (w.idle.n) return w.idle.a[--w.idle.n];
    Raw *q = (Raw *)take(sizeof(Raw)); if (!q || !w.raw.add(q)) { give(q); fail(MEMORY); return -1; } return (int)w.raw.n - 1;
}
/// A raw block has all there is to know of its notes: packed.
inline bool Reader::full(Worker &w, Part &x, int id, bool late) {
    Raw &q = *w.raw.a[id]; const bool ok = (late ? w.late : w.pen).block(q.r, q.n, q.base, x.key[q.key].a[q.block]) && w.idle.add(id) && (!late || x.late.add((u64)q.key << 36 | (u64)q.block)); q.n = 0; if (!ok) fail(MEMORY); return ok;
}
/// The end of a note from an earlier unit, if there is one: the last that began.
inline bool Reader::older(Worker &w, Part &x, u32 place, i64 tick) {
    const u32 at = w.page[place >> 7]; u32 *h = at ? &w.heads.a[(at - 1) * 128 + (place & 127)] : nullptr;
    if (!h || !*h) { if (!x.strays.add({ place, tick })) fail(MEMORY); return false; }
    const u32 id = *h - 1; Raw &q = *w.raw.a[id / EACH]; Rec &v = q.r[id % EACH]; *h = v.e & ~OPEN; v.e = (u32)least<i64>(tick - q.base, OPEN - 1); if (--q.missing == 0 && q.full) full(w, x, (int)(id / EACH)); return true;
}
/// A track's events until to; its notes go to the unit's list. False: the track has ended.
inline bool Reader::gather(Worker &w, Part &x, Tape &k, const i64 from, const i64 to, int track) {
    Hand g; g.w = &w; g.x = &x; g.from = from; g.limit = (u32)(to - from); g.place = (u32)track << 11; g.ticks = w.byTick ? w.ticks : nullptr; g.n = g.said = w.n; g.off = 0; for (int c = 0; c < 16; c++) g.look[c] = (u32)colorOf[track * 16 + c] & 65535;
    u32 t = (u32)(k.tick - from); bool more = true;
    while (true) {
        fill(k);
        if (k.e - k.p >= 32) { t = quick(g, k, t); if (t >= g.limit) break; if (k.e - k.p < 32) continue; }
        // (what it leaves: anything but notes with short deltas, and the last bytes there are)
        if (k.p >= k.e) { more = false; break; } int st, d1, d2; k.tick = from + t; const int kind = event(k, st, d1, d2); if (kind < 0) { more = false; break; }
        if (kind == 1) { if (st < 0xA0) { const u32 c = (u32)(st & 15) << 7 | (u32)d1; if (st & 16 && d2) begin(g, c, t, (u32)d2); else end(g, c, t); } else other(g, t, (u32)st, (u32)d1, (u32)d2); }
        if (!delta(k)) { more = false; break; }
        if (k.tick - from != t) said(g, t);
        if (k.tick >= to) break;
        t = (u32)(k.tick - from);
    }
    said(g, least(t, g.limit - 1)); const int n = g.n; if (!more) { k.p = k.e; k.at = k.end; k.tick = LONGEST; }
    // --- what sounds on, of each place the oldest first
    Rec *a = w.a; for (int i = 0; i < w.touch; i++) {
        const int c = w.touched[i]; const i64 z = w.left.n; for (i32 h = w.head[c]; h >= 0; h = (i32)a[h].e) if (!w.left.add({ g.place | (u32)c, h })) fail(MEMORY); w.head[c] = -1;
        Worker::Left *l = w.left.a; for (i64 y = z; y < w.left.n; y++) a[l[y].id].e = OPEN | (u32)(z + w.left.n - 1 - y); for (i64 y = z, v = w.left.n - 1; y < v; y++, v--) { const Worker::Left b = l[y]; l[y] = l[v]; l[v] = b; }
    }
    w.touch = 0; w.n = n; return more;
}
/// The counts of the notes at tick t.
inline void Reader::said(Hand &g, u32 t) {
    const u32 on = (u32)(g.n - g.said), off = g.off; if (!(on | off)) return;
    if (g.ticks) { g.ticks[t].on += on; g.ticks[t].off += off; } else { if (on) hit(begun, g.from + t, (int)on, g.w->hint); if (off) hit(ended, g.from + t, (int)off, g.w->hint); } g.said = g.n; g.off = 0;
}
inline void Reader::begin(Hand &g, u32 c, u32 t, u32 v) {
    Worker &w = *g.w; if (g.n == w.room && !wider(w)) return;
    i32 &h = w.head[c]; if (h == -1) { w.touched[w.touch++] = (i32)c; h = -2; } w.a[g.n] = { t, (u32)h, g.look[c >> 7] | v << 16 | (c & 127) << 24 }; h = g.n++;
}
inline void Reader::end(Hand &g, u32 c, u32 t) { Worker &w = *g.w; i32 &h = w.head[c]; if (h >= 0) { Rec &y = w.a[h]; h = (i32)y.e; y.e = t; g.off++; } else if (older(w, *g.x, g.place | c, g.from + t)) g.off++; }
inline void Reader::other(Hand &g, u32 t, u32 st, u32 d1, u32 d2) {
    Worker &w = *g.w; const u32 ty = st & 0xF0; if (ty < 0xB0) return; const u32 o = (st & 15) * 131 + (ty == 0xB0 ? d1 : ty == 0xC0 ? 128 : ty == 0xD0 ? 129 : 130); const i64 at = g.from + t;
    if (at >= w.setTick[o]) { w.setTick[o] = at; g.x->set[o] = st | d1 << 8 | d2 << 16; } if (ty == 0xB0) { if (g.ticks) g.ticks[t].cc++; else hit(ccs, at, 1, w.hint); }
}
inline bool Reader::wider(Worker &w) { const int r = w.room * 2; Rec *b = (Rec *)take((size_t)r * sizeof(Rec)); if (!b) { fail(MEMORY); return false; } __builtin_memcpy((void *)b, w.a, (size_t)w.room * sizeof(Rec)); give(w.a); w.a = b; w.room = r; return true; }
/// The usual, as fast as it goes: notes, from tick t on, up to the first other thing, the last bytes of the buffer, or the unit's end. Gives the tick it has come to.
inline u32 Reader::quick(Hand &g, Tape &k, u32 t) {
    Worker &w = *g.w; const u8 *q = k.p, *const safe = k.e - 32; u32 run = (u32)k.run; Rec *a = w.a; i32 *const head = w.head; Worker::Tick *const ticks = g.ticks; int n = g.n, room = w.room; const u32 limit = g.limit; u32 off = g.off;
    #define INLINE __attribute__((always_inline))
    const auto note = [&](u32 is, u32 ch, u32 key, u32 v) INLINE {
        const u32 c = ch << 7 | key; i32 h = head[c];
        if (is && v) { if (__builtin_expect(h == -1, 0)) { w.touched[w.touch++] = (i32)c; h = -2; } Rec &o = a[n]; o.t = t; o.e = (u32)h; o.look = g.look[ch] | v << 16 | key << 24; head[c] = n++; }
        else if (__builtin_expect(h >= 0, 1)) { Rec &o = a[h]; head[c] = (i32)o.e; o.e = t; off++; }
        else { g.off = off; end(g, c, t); off = g.off; }
    };
    /// On by a delta. False: that is where the unit ends.
    const auto on = [&](u32 d) INLINE {
        if (!d) return true;
        if (ticks) { ticks[t].on += (u32)(n - g.said); ticks[t].off += off; g.said = n; } else { g.n = n; g.off = off; said(g, t); } off = 0;
        if (d >= limit - t) { k.tick = g.from + t + d; t = limit; return false; } t += d; return true;
    };
    while (q <= safe) {
        if (__builtin_expect(n + 2 > room, 0)) { g.n = n; if (!wider(w)) { t = limit; break; } a = w.a; room = w.room; }
        const u64 z = load(q);
        if ((z & 0x808080E0808080E0ull) == 0x0000008000000080ull) {       // (two notes at once, each with its status, or with that of the last)
            const u32 x = (u32)z, y = (u32)(z >> 32); run = y & 255; q += 4; note(x & 16, x & 15, x >> 8 & 127, x >> 16 & 127); if (!on(x >> 24)) { run = x & 255; break; } q += 4; note(y & 16, y & 15, y >> 8 & 127, y >> 16 & 127); if (!on(y >> 24)) break;
        } else if ((run & 0xE0) == 0x80 && !(z & 0x808080808080ull)) {
            const u32 x = (u32)z, y = (u32)(z >> 24), is = run & 16, ch = run & 15; q += 3; note(is, ch, x & 127, x >> 8 & 127); if (!on(x >> 16 & 127)) break; q += 3; note(is, ch, y & 127, y >> 8 & 127); if (!on(y >> 16 & 127)) break;
        } else {
            u32 x = (u32)z; int size = 3; u32 st = run; if (x & 128) { st = x & 255; x = (u32)(z >> 8); size = 4; } if ((st & 0xE0) != 0x80 || x & 0x8080) break;
            u32 d = x >> 16 & 255; if (d >= 128) { const u32 e = (u32)(z >> (size * 8)) & 255; d = (d & 127) << 7 | (e & 127); size++; if (e >= 128) { const u32 f = (u32)(z >> (size * 8)) & 255; if (f >= 128) break; d = d << 7 | f; size++; } }
            run = st; q += size; note(st & 16, st & 15, x & 127, x >> 8 & 127); if (!on(d)) break;
        }
    }
    k.p = q; k.run = (int)run; g.n = n; g.off = off; return t;
}
/// By key, then time, then track (they come track by track): from the lowest digit up. keys: where each key's notes begin.
inline void Reader::sort(Worker &w, u32 span, u32 *keys) {
    const int n = w.n; if (w.blocks < w.room) { give(w.b); w.b = (Rec *)take((size_t)w.room * sizeof(Rec)); w.blocks = w.b ? w.room : 0; if (!w.b) { fail(MEMORY); return; } }
    int at = 0, bits = wide(span - 1); { const Rec *a = w.a; u32 was = 0; int i = 0; while (i < n && a[i].t >= was) was = a[i++].t; if (i == n) at = bits; }        // (in order already)
    // (the key and the four highest bits of the time go last; before that 11 bits at a time, with the first pass counting for the last one too)
    const int top = least(4, bits - at), low = bits - top; u32 c[2049], z[2049]; clear(z, (128u << top) + 1); bool counted = false;
    const auto turn = [&] { Rec *f = w.a; w.a = w.b; w.b = f; const int r = w.room; w.room = w.blocks; w.blocks = r; };
    while (at < low) {
        const int d = least(11, low - at); const u32 mask = (1u << d) - 1; clear(c, mask + 2); const Rec *f = w.a; Rec *o = w.b;
        if (counted) for (int i = 0; i < n; i++) c[(f[i].t >> at & mask) + 1]++; else for (int i = 0; i < n; i++) { const u32 t = f[i].t; c[(t >> at & mask) + 1]++; z[(f[i].look >> 24 << top | t >> low) + 1]++; }
        counted = true; for (u32 i = 0; i < mask; i++) c[i + 1] += c[i]; for (int i = 0; i < n; i++) o[c[f[i].t >> at & mask]++] = f[i]; turn(); at += d;
    }
    const Rec *f = w.a; Rec *o = w.b; const int sh = bits - top; if (!counted) for (int i = 0; i < n; i++) z[(f[i].look >> 24 << top | (top ? f[i].t >> sh : 0)) + 1]++;
    for (u32 i = 0; i < (128u << top) - 1; i++) z[i + 1] += z[i]; for (int i = 0; i < 128; i++) keys[i] = z[i << top]; keys[128] = (u32)n; for (int i = 0; i < n; i++) o[z[f[i].look >> 24 << top | (top ? f[i].t >> sh : 0)]++] = f[i]; turn();
}
/// The sorted notes into blocks.
inline bool Reader::deal(Worker &w, Part &x, const i64 from, const u32 *keys) {
    for (int key = 0; key < 128; key++) {
        const Rec *r = w.a + keys[key], *z = w.a + keys[key + 1]; List<Block> &l = x.key[key]; x.notes[key] += z - r;
        while (r < z) {
            int id = w.tail[key];
            if (id < 0 && z - r >= EACH) { u32 any = 0; for (int i = 0; i < EACH; i++) any |= r[i].e; if (!(any & OPEN)) { if (!l.add({})) { fail(MEMORY); return false; } if (!w.pen.block(r, EACH, from, l.a[l.n - 1])) return false; r += EACH; continue; } }
            if (id < 0) { id = raw(w); if (id < 0) return false; Raw &q = *w.raw.a[id]; q.base = from; q.n = q.missing = 0; q.key = key; q.full = false; q.block = l.n; if (!l.add({})) { fail(MEMORY); return false; } w.tail[key] = id; }
            Raw &q = *w.raw.a[id]; const i64 move = from - q.base; const int k = move > 1 << 29 ? 0 : (int)least<i64>(EACH - q.n, z - r);       // (none where its first note is too long ago)
            for (int i = 0; i < k; i++) { Rec v = r[i]; v.t += (u32)move; if (v.e & OPEN) { w.left.a[v.e & ~OPEN].id = id * EACH + q.n; q.missing++; } else v.e += (u32)move; q.r[q.n++] = v; }
            r += k; if (k == 0 || q.n == EACH) { q.full = true; w.tail[key] = -1; if (!q.missing && !full(w, x, id)) return false; }
        }
    }
    for (i64 i = 0; i < w.left.n; i++) {
        const Worker::Left &l = w.left.a[i]; u32 &page = w.page[l.place >> 7]; if (!page) { if (!w.heads.fit(w.heads.n + 128) || !w.slots.add(l.place >> 7)) { fail(MEMORY); return false; } clear(w.heads.a + w.heads.n, 128); w.heads.n += 128; page = (u32)(w.heads.n / 128); }
        u32 &h = w.heads.a[(page - 1) * 128 + (l.place & 127)]; w.raw.a[l.id / EACH]->r[l.id % EACH].e = OPEN | h; h = (u32)l.id + 1;
    }
    w.left.n = 0; return true;
}
/// The unit's counts, by tick, into the song's bins.
inline void Reader::bins(Worker &w, i64 from, u32 span) {
    const Clock &c = s->clock; int p = c.find(from, w.hint), bin = -1; u32 on = 0, off = 0, cc = 0; const auto down = [&] { if (on) add(begun[bin], on); if (off) add(ended[bin], off); if (cc) add(ccs[bin], cc); on = off = cc = 0; };
    for (u32 i = 0; i < span; i++) { const Worker::Tick &t = w.ticks[i]; if (!(t.on | t.off | t.cc)) continue; p = c.find(from + i, p); const int b = least(s->bins - 1, c.time(from + i, p) / per); if (b != bin) { if (bin >= 0) down(); bin = b; } on += t.on; off += t.off; cc += t.cc; }
    if (bin >= 0) down(); w.hint = p;
}
/// Where every track is at from: for playing on from there.
inline bool Reader::mark(Worker &w, Part &x, i64 from) {
    const int T = s->tracks; int sets = 0; for (u32 v : x.set) sets += v != 0; Mark m = { from, (u32 *)take((size_t)T * 12), (u32 *)take((size_t)(sets + 1) * 8), sets }; if (!m.at || !m.set || !x.marks.add(m)) { give(m.at); give(m.set); fail(MEMORY); return false; }
    for (int i = 0; i < T; i++) { const Tape &k = w.tape[i]; u32 *o = m.at + i * 3; if (k.p >= k.e && k.at >= k.end) { o[0] = o[1] = o[2] = ~0u; continue; } const u64 pos = (u64)((whole ? k.p - whole : k.pos()) - s->span[i].from), d = (u64)(k.tick - from); o[0] = (u32)pos; o[1] = (u32)(pos >> 32 & 255) | (u32)k.run << 8 | (u32)(d & 65535) << 16; o[2] = (u32)(d >> 16); }
    int n = 0; for (u32 i = 0; i < 16 * 131; i++) if (x.set[i]) { m.set[n * 2] = i; m.set[n++ * 2 + 1] = x.set[i]; } return true;
}
inline void Reader::stretch(Worker &w, Part &x) {
    const int T = s->tracks; int live = 0; clear(x.set, 16 * 131); for (i64 &t : w.setTick) t = -1; for (int &t : w.tail) t = -1;
    for (int i = 0; i < T && !stop; i++) {      // (each track from its last place at or before the beginning)
        const List<Place> &pl = places[i]; Tape &k = w.tape[i]; if (!pl.n) { k.p = k.e = nullptr; k.at = k.end = 0; continue; } i64 lo = 0, hi = pl.n; while (hi - lo > 1) { const i64 m = (lo + hi) / 2; if (pl.a[m].tick <= x.from) lo = m; else hi = m; }
        start(k, pl.a[lo].pos, s->span[i].to, pl.a[lo].tick, pl.a[lo].run); fill(k); if (k.p >= k.e) continue; Sum c = {}; if (k.tick < x.from && !tally(k, x.from, c, nullptr, i)) { over(k); continue; } if (k.tick < x.to) w.live[live++] = i;
    }
    const i64 *all = density[0].all; int cell = (int)(x.from >> grain); i64 from = x.from, inside = 0, since = apart; u32 keys[129];        // (inside: ticks to a unit where a cell has events for several)
    while (from < x.to && !stop) {
        i64 to, about; if (inside && (from & ((1LL << grain) - 1))) { to = from + inside; about = unitEvents; if (to >> grain != from >> grain) { to = ((from >> grain) + 1) << grain; cell = (int)(to >> grain); inside = 0; } }
        else { about = 0; inside = 0; to = from; do { about += all[cell++]; to = (i64)cell << grain; } while (to < x.to && cell < CELLS && about + all[cell] <= unitEvents && to - from < 1 << 28); if (about > unitEvents * 2) { inside = most<i64>(1, ((1LL << grain) * unitEvents + about - 1) / about); if (inside < 1LL << grain) { to = from + inside; about = unitEvents; } else inside = 0; } }
        to = least(to, x.to); if (to - from > 1 << 29) { inside = 1 << 29; to = from + inside; } const u32 span = (u32)(to - from);
        if (since >= apart) { since = 0; if (!mark(w, x, from)) return; } since += about;
        // --- the notes of all tracks
        w.byTick = span <= most<i64>(65536, about); if (w.byTick) { if (w.tickRoom < span) { give(w.ticks); w.ticks = (Worker::Tick *)take(span * sizeof *w.ticks); w.tickRoom = w.ticks ? span : 0; if (!w.ticks) { fail(MEMORY); return; } } clear(w.ticks, span); }
        w.n = 0; int stay = 0; for (int i = 0; i < live && !get(stop); i++) { const int t = w.live[i]; Tape &k = w.tape[t]; if (k.tick < to && !gather(w, x, k, from, to, t)) continue; if (k.tick < x.to) w.live[stay++] = t; } live = stay; if (stop) return;
        if (x.first == INT64_MAX && w.n) { u32 low = ~0u; for (int i = 0; i < w.n; i++) low = least(low, w.a[i].t); x.first = from + low; }
        add(built, about); sort(w, span, keys); if (stop || !deal(w, x, from, keys)) return; if (w.byTick) bins(w, from, span); add(placed, about); from = to;
    }
    // --- what sounds on after it, of each place the oldest first; and the blocks that wait for that, for now without
    for (i64 i = 0; i < w.slots.n && !stop; i++) {
        const u32 slot = w.slots.a[i], *h = w.heads.a + (w.page[slot] - 1) * 128; w.page[slot] = 0;
        for (u32 key = 0; key < 128; key++) { const i64 z = x.rest.n; for (u32 id = h[key]; id; ) { const Raw &q = *w.raw.a[--id / EACH]; const Rec &v = q.r[id % EACH]; if (!x.rest.add({ slot << 7 | key, (int)(id % EACH), q.block, q.base + v.t })) { fail(MEMORY); return; } id = v.e & ~OPEN; } for (i64 a = z, b = x.rest.n - 1; a < b; a++, b--) { const Part::Rest y = x.rest.a[a]; x.rest.a[a] = x.rest.a[b]; x.rest.a[b] = y; } }
    }
    w.slots.n = w.heads.n = 0; for (int i = 0; i < (int)w.raw.n && !stop; i++) if (w.raw.a[i]->n) full(w, x, i, w.raw.a[i]->missing > 0);
}
inline void Reader::build(int me) {
    Worker &w = worker[me]; const size_t T = (size_t)s->tracks; w.room = w.blocks = (int)unitEvents; w.pen.r = w.late.r = this; w.late.brief = true; w.late.mark = 1; for (i32 &h : w.head) h = -1;
    w.a = (Rec *)take((size_t)w.room * sizeof(Rec)); w.b = (Rec *)take((size_t)w.room * sizeof(Rec)); w.page = (u32 *)take(T * 64); w.tape = (Tape *)take(T * sizeof(Tape)); w.live = (int *)take(T * 4); w.pen.seen = w.late.seen = (u32 *)take(65536 * 4); const int each = (int)most<i64>(128, least<i64>(1 << 18, buffers / (i64)(T * (size_t)cores)));
    if (!whole) w.buffer = (u8 *)take(T * (size_t)each); if (!w.a || !w.b || !w.page || !w.tape || !w.live || !w.pen.seen || (!whole && !w.buffer)) { fail(MEMORY); return; }
    clear(w.page, T * 16); clear(w.pen.seen, 65536); for (size_t i = 0; i < T; i++) { new_(w.tape[i]); if (!whole) { w.tape[i].buf = w.buffer + i * (size_t)each; w.tape[i].room = each; } }
    for (i64 i; !stop && (i = add<i64>(next, 1)) < parts; ) stretch(w, part[i]);
    if (!stop) { w.pen.flush(); w.late.flush(); } w.late.seen = nullptr; w.late.free();
    give(w.a); give(w.b); give(w.page); give(w.tape); give(w.live); give(w.buffer); give(w.ticks); w.a = w.b = nullptr; w.page = nullptr; w.tape = nullptr; w.live = nullptr; w.buffer = nullptr; w.ticks = nullptr; for (i64 k = 0; k < w.raw.n; k++) give(w.raw.a[k]); w.raw.free(); w.idle.free(); w.left.free(); w.heads.free(); w.slots.free();
}

// ------------------------------------------------------------------ reading: the stretches put together

/// Which end belongs to which note, from one stretch to the next: the last one that began ends first.
inline bool Reader::join() {
    if (stop) return false;
    struct Node { i64 tick; u64 where; u32 next; }; List<Node> node; List<u32> heads; u32 idle = 0; const size_t T = (size_t)s->tracks; u32 *page = (u32 *)take(T * 64); if (!page) { fail(MEMORY); return false; } clear(page, T * 16); int hint = 0; bool ok = true; u32 set[16 * 131] = {};
    for (int i = 0; i < parts && ok; i++) {
        Part &x = part[i];
        for (i64 k = 0; k < x.strays.n && ok; k++) {
            const Part::Stray &y = x.strays.a[k]; const u32 at = page[y.place >> 7]; u32 *h = at ? &heads.a[(at - 1) * 128 + (y.place & 127)] : nullptr; if (!h || !*h) continue;
            Node &o = node.a[*h - 1]; ok = patches.add({ o.where, y.tick }); hit(ended, y.tick, 1, hint); const u32 me = *h; *h = o.next; o.next = idle; idle = me;
        }
        for (i64 k = 0; k < x.rest.n && ok; k++) {
            const Part::Rest &y = x.rest.a[k]; u32 &at = page[y.place >> 7]; if (!at) { ok = heads.fit(heads.n + 128); if (!ok) break; clear(heads.a + heads.n, 128); heads.n += 128; at = (u32)(heads.n / 128); }
            u32 &h = heads.a[(at - 1) * 128 + (y.place & 127)]; const Node v = { y.tick, (u64)i << 50 | (u64)(y.place & 127) << 43 | (u64)y.block << 7 | (u64)y.slot, h };
            if (idle) { const u32 me = idle; idle = node.a[me - 1].next; node.a[me - 1] = v; h = me; } else { ok = node.add(v); h = (u32)node.n; }
        }
        x.strays.free(); x.rest.free();
        // (what the channels were set to: in a mark what is new since its stretch began, and before that what the stretches before it left)
        for (i64 k = 0; k < x.marks.n && ok; k++) {
            Mark &m = x.marks.a[k]; int more = 0; for (u32 v : set) more += v != 0; u32 *b = (u32 *)take((size_t)(more + m.sets + 1) * 8); if (!b) { ok = false; break; } int n = 0, a = 0;
            for (u32 o = 0; o < 16 * 131; o++) { u32 v = set[o]; if (a < m.sets && m.set[a * 2] == o) v = m.set[a++ * 2 + 1]; if (v) { b[n * 2] = o; b[n++ * 2 + 1] = v; } } give(m.set); m.set = b; m.sets = n; ok = s->marks.add(m); if (ok) { m.at = nullptr; m.set = nullptr; }
        }
        for (int o = 0; o < 16 * 131; o++) if (x.set[o]) set[o] = x.set[o];
    }
    // (notes that are never let go do not count)
    if (ok) for (i64 a = 0; a < heads.n; a++) for (u32 h = heads.a[a]; h; h = node.a[h - 1].next) hit(begun, node.a[h - 1].tick, -1, hint);
    if (ok) { Patch *tmp = (Patch *)take((size_t)(patches.n + 1) * sizeof *tmp); ok = tmp; if (ok) order(patches.a, tmp, patches.n, [](const Patch &p) { return p.where; }); give(tmp); }
    node.free(); heads.free(); give(page); if (!ok) fail(MEMORY); next = 0; return ok && !stop;
}
/// The words of a block, wherever it is; into: room for them where they have to be read from the file.
static inline const u64 *words(const Score &s, u32 at, u64 *into) {
    const u64 c = s.table[at >> 15]; const i64 o = at & (CHUNK - 1); if (!(c & 1)) return (const u64 *)c + o;
    return s.pages.slot ? const_cast<Pages &>(s.pages).read(at >> 15, o, into) : diskRead(s.file, (i64)(c >> 1) + o * 8, into, least<i64>(MOST, CHUNK - o) * 8) < 16 ? nullptr : into;
}
/// A block's notes again as they were given: ticks from its first. Colours and velocities too.
static inline int again(const u64 *p, Rec *x, i64 &base) {
    Head h; h.read(p); p += 2; const u8 *b = (const u8 *)p; u32 l0; __builtin_memcpy(&l0, b, 4); b += 4; const u8 *lens = b; if (h.listL) b += h.nl * 2; const u8 *cols = b; if (h.listC) b += h.nc * 2; const u8 *vels = b; p += (h.loose() + 7) >> 3; const auto two = [](const u8 *q, u32 i) { return (u32)(q[i * 2] | q[i * 2 + 1] << 8); };
    u32 S[EACH], L[EACH], C[EACH], V[EACH]; const int n = h.n; unpack(p, n, h.ws, S); p += Head::words(n, h.ws); unpack(p, n, h.wl, L); p += Head::words(n, h.wl); unpack(p, n, h.wc, C); p += Head::words(n, h.wc); unpack(p, n, h.wv, V); const u32 gs = times(h.gs), gl = times(h.gl), there = h.how == 1 ? two(vels, 0) : 0; u32 t = 0;
    for (int i = 0; i < n; i++) {
        t = h.steps ? t + S[i] * gs : S[i] * gs; const u32 l = l0 + (h.listL ? two(lens, L[i]) : L[i]) * gl; u32 v; if (h.how == 2) v = vels[C[i] >> 1] >> (C[i] & 1) * 4 & 15; else if (h.how == 1) { u32 m = there; for (u32 k = V[i]; k; k--) m &= m - 1; v = (u32)__builtin_ctz(m); } else v = (u32)h.v0 + V[i];
        x[i] = { t, l ? t + l - 1 : OPEN, (h.listC ? two(cols, C[i]) : h.c0 + C[i]) | (v * 127 + 7) / 15 << 16 };
    }
    base = h.tick; return n;
}
/// Blocks some of whose ends lie in later stretches are packed once more, with them.
inline void Reader::patch(int me) {
    Pen &pen = worker[me].pen; pen.r = this; u64 into[MOST]; List<u64> tmp;
    for (i64 i; !stop && (i = add<i64>(next, 1)) < parts; ) {
        List<u64> &l = part[i].late; if (!tmp.fit(l.n + 1)) { fail(MEMORY); break; } order(l.a, tmp.a, l.n, [](u64 v) { return v; });
        i64 a = 0, z = patches.n; while (a < z) { const i64 m = (a + z) / 2; if ((i64)(patches.a[m].where >> 50) < i) a = m + 1; else z = m; }
        for (i64 k = 0; k < l.n && !stop; k++) {
            const u64 w = l.a[k]; Block &b = part[i].key[w >> 36].a[w & ((1ULL << 36) - 1)]; Rec x[EACH]; i64 base; const u64 *p = words(*s, b.at, into); if (!p) { fail(UNREADABLE); break; } const int n = again(p, x, base);
            for (; a < patches.n && patches.a[a].where >> 7 == ((u64)i << 43 | w); a++) x[patches.a[a].where & 127].e = (u32)least<i64>(patches.a[a].tick - base, OPEN - 1); if (!pen.block(x, n, base, b)) break;
        }
        l.free();
    }
    if (!stop) pen.flush(); tmp.free();
}
inline bool Reader::finish() {
    if (stop) return false;
    for (i64 i = 0; i < brief.n; i++) { u64 &c = s->table[brief.a[i]]; if (c && !(c & 1)) { give((void *)c); c = 0; s->held -= CHUNK * 8; } }
    // (a chunk that is not full takes only what it needs)
    for (int i = 0; i < cores; i++) { Pen &p = worker[i].pen; if (p.w && p.w != p.own && p.used < CHUNK - 512) { const size_t n = (size_t)p.used + 1; u64 *b = (u64 *)take(n * 8); if (b && s->shorts.add({ p.chunk, (int)n })) { __builtin_memcpy(b, p.w, n * 8); give(p.w); s->table[p.chunk] = (u64)b; s->held -= CHUNK * 8 - (i64)n * 8; } else give(b); } p.w = nullptr; p.used = CHUNK; p.free(); }
    i64 all = 0; for (int k = 0; k < 128; k++) { s->keyAt[k] = all; for (int i = 0; i < parts; i++) { all += part[i].key[k].n; s->keyNotes[k] += part[i].notes[k]; } s->notes += s->keyNotes[k]; if (s->keyNotes[k]) { s->minNote = least(s->minNote, k); s->maxNote = most(s->maxNote, k); } } s->keyAt[128] = all; if (!s->notes) { s->minNote = 21; s->maxNote = 108; }
    s->first = (i32 *)take((size_t)(all + 1) * 4); s->last = (i32 *)take((size_t)(all + 1) * 4); s->at = (u32 *)take((size_t)(all + 1) * 4); s->peak = (i32 *)take((size_t)(all / 16 + 1) * 4); if (!s->first || !s->last || !s->at || !s->peak) { fail(MEMORY); return false; }
    i64 o = 0; for (int k = 0; k < 128; k++) for (int i = 0; i < parts; i++) { List<Block> &l = part[i].key[k]; for (i64 b = 0; b < l.n; b++, o++) { s->first[o] = l.a[b].first; s->last[o] = l.a[b].last; s->at[o] = l.a[b].at; } l.free(); }
    for (int k = 0; k < 128; k++) { i32 top = INT32_MIN; for (i64 b = s->keyAt[k]; b < s->keyAt[k + 1]; b++) { top = most(top, s->last[b]); if ((b & 15) == 15) s->peak[b >> 4] = top; } }
    i64 first = INT64_MAX; for (int i = parts - 1; i >= 0; i--) if (part[i].first != INT64_MAX) first = part[i].first; s->firstNoteUs = first == INT64_MAX ? 0 : most<i64>(0, s->clock.us(first, s->clock.find(first)));
    // --- how many notes there are when
    const int n = s->bins, sec = most(1, 1000000 / s->bin); for (int i = 1; i < n; i++) { begun[i] += begun[i - 1]; ended[i] += ended[i - 1]; ccs[i] += ccs[i - 1]; } int nps = 0, poly = 0;
    for (int i = 0; i < n; i++) { const int a = (int)(begun[i] - (i >= sec ? begun[i - sec] : 0)), p = (int)(begun[i] - ended[i]); if (a > nps && !s->nps.s.add({ i, nps = a })) { fail(MEMORY); return false; } if (p > poly && !s->poly.s.add({ i, poly = p })) { fail(MEMORY); return false; } }
    s->begun.make(begun, n); s->ended.make(ended, n); s->ccs.make(ccs, n); begun = ended = ccs = nullptr; return true;
}

// ------------------------------------------------------------------ the page file

inline bool Pages::make(const Score *o, i64 bytes) {
    s = o; if (!s->paged) return true;
    const size_t n = (size_t)s->chunks; most_ = (int)least<i64>(1 << 14, most<i64>(4, bytes / (CHUNK * 8))); Slot *l = (Slot *)take((size_t)most_ * sizeof *l); where = (u32 *)take(n * 4); order = (u32 *)take(n * 4); from = (i32 *)take(n * 4); to = (i32 *)take(n * 4); u32 *tmp = (u32 *)take(n * 4);
    if (!l || !where || !order || !from || !to || !tmp) { give(l); give(tmp); return false; }       // (then blocks are read one by one)
    for (int i = 0; i < most_; i++) l[i] = { nullptr, -1, 0, 0 }; clear(where, n); for (size_t i = 0; i < n; i++) { from[i] = INT32_MAX; to[i] = INT32_MIN; }
    for (i64 b = 0; b < s->keyAt[128]; b++) { const u32 c = s->at[b] >> 15; from[c] = least(from[c], s->first[b]); to[c] = most(to[c], s->first[b]); }
    for (size_t i = 0; i < n; i++) if (s->table[i] & 1 && from[i] <= to[i]) order[paged++] = (u32)i; notes::order(order, tmp, paged, [this](u32 c) { return (u64)((i64)from[c] - INT32_MIN); }); give(tmp); slots = most_; put(slot, l); return true;
}
/// Reads a chunk into the slot that has not been looked at for longest. False: there is none, or it can't be read.
inline bool Pages::bring(i64 chunk) {
    lock.in(); if (get(where[chunk])) { lock.out(); return true; }
    int best = -1; for (int i = 0; i < slots; i++) { const Slot &x = slot[i]; if (get(x.pins)) continue; if (!x.w) { best = i; break; } if (best < 0 || (i32)(get(x.used) - get(slot[best].used)) < 0) best = i; }
    i32 none = 0; if (best < 0 || !__atomic_compare_exchange_n(&slot[best].pins, &none, -1, false, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) { lock.out(); return false; }
    Slot &x = slot[best]; if (x.chunk >= 0) put(where[x.chunk], 0u); x.chunk = -1; if (!x.w && !(x.w = (u64 *)take(CHUNK * 8))) { put(slots, most(0, best)); put(x.pins, 0); lock.out(); return false; }       // (no memory for more: it makes do with what it has)
    x.chunk = chunk; put(x.used, add(turn, 1u)); put(where[chunk], (u32)best + 1); lock.out();
    const bool ok = diskRead(s->file, (i64)(s->table[chunk] >> 1), x.w, CHUNK * 8) >= 16; if (!ok) { lock.in(); put(where[chunk], 0u); x.chunk = -1; lock.out(); } put(x.pins, 0); return ok;
}
inline const u64 *Pages::read(i64 chunk, i64 at, u64 *into) {
    for (int i = 0; i < 2; i++) {
        const u32 w = get(where[chunk]);
        if (w) {
            Slot &x = slot[w - 1]; i32 p = get(x.pins); while (p >= 0 && !__atomic_compare_exchange_n(&x.pins, &p, p + 1, true, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) { }
            if (p >= 0) {
                const bool right = x.chunk == chunk; if (right) { Head h; const u64 *q = x.w + at; h.read(q); __builtin_memcpy(into, q, (size_t)least<i64>(h.words() + 1, CHUNK - at) * 8); const u32 t = get(turn); if (get(x.used) != t) put(x.used, t); }
                __atomic_fetch_sub(&x.pins, 1, __ATOMIC_RELEASE); if (right) return into;
            } else break;       // (another reads it just now: only the block, then)
        }
        if (!bring(chunk)) break;
    }
    return diskRead(s->file, (i64)(s->table[chunk] >> 1) + at * 8, into, least<i64>(MOST, CHUNK - at) * 8) < 16 ? nullptr : into;
}
inline void Pages::ahead(i32 a, i32 b, const bool &stop) { if (!get(slot)) return; int n = 0; for (i64 i = 0; i < paged && !get(stop); i++) { const u32 c = order[i]; if (from[c] > b || n > get(slots) / 2) return; if (to[c] < a) continue; n++; if (!get(where[c]) && !bring(c)) return; } }
inline void Pages::less(i64 bytes) {
    if (!get(slot)) return;
    lock.in(); put(slots, (int)least<i64>(slots, bytes / (CHUNK * 8))); for (int i = slots; i < most_; i++) { Slot &x = slot[i]; i32 none = 0; if (!x.w || !__atomic_compare_exchange_n(&x.pins, &none, -1, false, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) continue; if (x.chunk >= 0) put(where[x.chunk], 0u); x.chunk = -1; give(x.w); x.w = nullptr; put(x.pins, 0); } lock.out();
}

inline Score::Moved Score::copy(i64 keep, const char *folder, const bool &stop) {
    Moved m; if (held <= keep || !chunks || (file == -1 && (file = diskTemp(folder)) == -1)) return m;
    u64 *at = (u64 *)take((size_t)chunks * 8); if (!at) return m;
    clear(at, (size_t)chunks); m.end = paged; i64 moved = 0; for (i64 i = chunks - 1; i >= 0 && held - m.less > keep; i--) {
        const u64 p = table[i]; if (!p || p & 1) continue; if (get(stop) || (!(moved++ & 63) && diskLeft(folder) < 200 << 20)) break;
        if (!diskWrite(file, m.end, (const void *)p, (i64)size(i) * 8)) break; at[i] = (u64)m.end << 1 | 1; m.end += CHUNK * 8; m.less += (i64)size(i) * 8;
    }
    if (!m.less || get(stop)) { give(at); return Moved(); } m.at = at; return m;
}
/// (from here on at has what is to be given back)
inline void Score::swap(Moved &m) {
    for (i64 i = 0; i < chunks; i++) if (m.at[i]) { const u64 p = table[i]; table[i] = m.at[i]; m.at[i] = p; } put(paged, m.end); put(held, held - m.less);
    age++; i64 was = (i64)pages.most_ * CHUNK * 8; if (!was) was = 32 << 20; pages.~Pages(); ::new (At{ &pages }) Pages(); pages.make(this, was);
}
inline void Score::drop(Moved &m) { if (m.at) for (i64 i = 0; i < chunks; i++) if (m.at[i]) give((void *)m.at[i]); give(m.at); m.at = nullptr; }

// ------------------------------------------------------------------ looking at the notes

/// One user's sight of a song's notes: a block at a time, in the song's units of time. Only what is asked for is unpacked.
struct Sight {
    const Score *s = nullptr; i64 block = -1; int n = 0; i32 start[EACH], end[EACH]; u32 S[EACH];      // (S: ticks from the block's first note; start, end: after all())
    void over(const Score *o) { s = o; block = -1; part = 0; }
    /// False: it can't be read (the page file is gone).
    bool open(i64 b) {
        if (b == block && age == s->age) return true;
        const u64 *p = words(*s, s->at[b], own); if (!p) { block = -1; n = 0; return false; } age = s->age;
        block = b; both = false; h.read(p); n = h.n; p += 2; const u8 *q = (const u8 *)p; __builtin_memcpy(&l0, q, 4); q += 4; lens = q; if (h.listL) q += h.nl * 2; cols = q; if (h.listC) q += h.nc * 2; vels = q; p += (h.loose() + 7) >> 3;
        unpack(p, n, h.ws, S); L = p + Head::words(n, h.ws); C = L + Head::words(n, h.wl); V = C + Head::words(n, h.wc); const u32 gs = times(h.gs); if (h.steps) { u32 t = 0; for (int i = 0; i < n; i++) S[i] = t += S[i] * gs; } else if (gs > 1) for (int i = 0; i < n; i++) S[i] *= gs;
        part = s->clock.find(h.tick, part); return true;
    }
    /// The times of all its notes.
    void all() {
        if (both) return;
        both = true; u32 D[EACH], far = 0; unpack(L, n, h.wl, D); const u32 gl = times(h.gl); if (h.listL) for (int i = 0; i < n; i++) D[i] = (u32)(lens[D[i] * 2] | lens[D[i] * 2 + 1] << 8); for (int i = 0; i < n; i++) { D[i] = l0 + D[i] * gl; far = most(far, S[i] + D[i]); }
        // (at once where all of the block is under one tempo)
        const Clock &c = s->clock; int k = part; const Clock::Part &a = c.part[k]; const i64 d0 = h.tick - a.tick;
        if ((k + 1 >= c.n || h.tick + far <= c.part[k + 1].tick) && far < 1u << 31 && (double)(d0 + far) * a.m < 1e15) {
            const double m = a.m, r = a.r + (double)d0 * m, inv = c.inv; const i32 z = (i32)a.q;
            for (int i = 0; i < n; i++) { start[i] = z + (i32)((r + (double)(i32)S[i] * m) * inv); end[i] = z + (i32)((r + (double)(i32)(S[i] + D[i] - (D[i] != 0)) * m) * inv) - (D[i] == 0); }
        } else for (int i = 0; i < n; i++) { const i64 t = h.tick + S[i], e = t + D[i] - 1; while (k + 1 < c.n && c.part[k + 1].tick <= t) k++; start[i] = c.time(t, k); int j = k; if (D[i]) { for (int y = 0; y < 4 && j + 1 < c.n && c.part[j + 1].tick <= e; y++) j++; end[i] = c.time(e, c.find(e, j)); } else end[i] = start[i] - 1; }
    }
    /// One note's start and end.
    void one_(int i, i32 &b, i32 &e) const { if (both) { b = start[i]; e = end[i]; return; } const Clock &c = s->clock; const i64 t = h.tick + S[i]; const int k = c.find(t, part); b = c.time(t, k); u32 d = one(L, i, h.wl); if (h.listL) d = (u32)(lens[d * 2] | lens[d * 2 + 1] << 8); d = l0 + d * times(h.gl); e = d ? c.time(t + d - 1, c.find(t + d - 1, k)) : b - 1; }
    /// How many of the first x begin before that tick.
    int until(int x, i64 tick) const { const i64 o = tick - h.tick; if (o <= 0) return 0; if (o > (i64)S[n - 1]) return x; int a = 0; while (a < x) { const int m = (a + x) >> 1; if ((i64)S[m] < o) a = m + 1; else x = m; } return a; }
    /// The last note of a key that begins at t or before: opens its block and gives where it is there; block -1: there is none.
    int before(int key, i32 t) {
        i64 lo = s->keyAt[key], hi = s->keyAt[key + 1]; const i64 a = lo; while (lo < hi) { const i64 m = (lo + hi) / 2; if (s->first[m] <= t) lo = m + 1; else hi = m; }
        if (lo == a) { block = -1; return -1; } if (!open(lo - 1)) return -1; if (s->clock.time(h.tick + S[n - 1], s->clock.find(h.tick + S[n - 1], part)) <= t) return n - 1; return until(n, s->clock.tick((i64)t + 1)) - 1;
    }
    /// Nothing in the key's blocks up to b lasts until t. (told at every 16th only)
    bool past(i64 b, i32 t) const { return (b & 15) == 15 && s->peak[b >> 4] < t; }
    int color(int i) const { const u32 v = one(C, i, h.wc); return h.listC ? cols[v * 2] | cols[v * 2 + 1] << 8 : h.c0 + (int)v; }
    /// Of 127.
    int velocity(int i) const { u32 v; if (h.how == 2) { const u32 k = one(C, i, h.wc); v = vels[k >> 1] >> (k & 1) * 4 & 15; } else if (h.how == 1) { u32 m = (u32)(vels[0] | vels[1] << 8); for (u32 k = one(V, i, h.wv); k; k--) m &= m - 1; v = (u32)__builtin_ctz(m); } else v = (u32)h.v0 + one(V, i, h.wv); return (int)(v * 127 + 7) / 15; }
private:
    bool both = false; int part = 0; u32 age = 0; Head h; u32 l0 = 0; const u64 *L = nullptr, *C = nullptr, *V = nullptr; const u8 *lens = nullptr, *cols = nullptr, *vels = nullptr; u64 own[MOST];
};

/// Notes for a picture: when, and in which colour.
struct Seen { i32 start, end; int color; };

// --- the flat view: rows of pixels from the top down, a note over all that begin before it

struct Flat { i64 time, rnd, span; float ny, ncy, u; bool clean; };        // (as in Scene: the time at the keys, the same as lines are drawn by, and how much of it there is above them; where the notes' field is; a line's width)
/// A key's notes that own a row, the latest first: at most as many as there are rows. gap: room for two numbers a row. lit: the colour of the note that sounds at the keys, or -1.
static inline int flat(Sight &g, const Flat &f, int key, Seen *out, int *gap, int &lit) {
    const Score &s = *g.s; const i64 a = s.keyAt[key], U = s.clock.unit; lit = -1; if (a == s.keyAt[key + 1]) return 0;
    const i32 t = (i32)(f.time / U - (f.time % U < 0)), top = (i32)least<i64>(INT32_MAX, (f.time + f.span) / U + 1); int j = g.before(key, t); i64 b = g.block; i32 x, e;
    for (; b >= a && lit < 0 && !g.past(b, t); b--, j = EACH) { if (s.last[b] <= t) continue; if (!g.open(b)) break; for (j = least(j, g.n - 1); j >= 0; j--) { g.one_(j, x, e); if (e > t) { lit = g.color(j); break; } } }
    const int rows = (int)f.ncy; int n = 0, gaps = 0, at = 0; const float ny = f.ny, ncy = f.ncy, span = (float)f.span; const double per = (double)f.span / ncy; const auto near = [](float v) { return (float)__builtin_floor((double)(v + 0.5f)); };
    i32 since = INT32_MAX, until = INT32_MIN; i64 most_ = 0, tick = 0; bool known = false; float was = -1e9f;     // (at: rows from here on have not been looked at. A note that begins at since or later, so in the row of the last one, and ends by until lies in rows that are taken)
    const i64 z = s.keyAt[key + 1]; const i32 crowd = (i32)least(1e9, per * 10 / (double)U + 1); j = g.before(key, top); b = g.block; if (b < 0) return 0;      // (crowd: a block that begins and is over in less time is of few rows only)
    for (; b >= a && !g.past(b, t); b--, j = EACH) {
        if (s.last[b] < t || (s.first[b] >= since && s.last[b] <= until && f.clean)) continue;
        if (!g.open(b)) break; const bool dense = f.clean && b + 1 < z && s.first[b + 1] - s.first[b] < crowd;
        for (j = least(j, g.n - 1); j >= 0; j--) {
            if (dense && s.last[b] <= until) { if (!known) { known = true; tick = s.clock.tick(since); } j = g.until(j + 1, tick) - 1; if (j < 0) break; g.one_(j, x, e); }       // (none ends too late: on to the first that begins before)
            else { g.all(); x = g.start[j]; e = g.end[j]; if (x >= since && e <= until && (f.clean || (i64)e - x <= most_)) continue; }
            if (e < x || e < t) continue;
            float y = ny + ncy * (1 - (float)((i64)x * U - f.rnd) / span), cy; y = (float)__builtin_floor((double)(y + 0.5f)); if (f.clean) cy = most(f.u, y - near(ny + ncy * (1 - (float)((i64)e * U - f.rnd) / span))); else cy = near(ncy * ((float)((i64)(e - x) * U) / span));
            if (cy < 1) continue;
            const int r0 = most(0, (int)(y - cy - ny)), r1 = least(rows, (int)(y - ny)); bool own = false;
            if (r1 > r0) {
                if (r1 > at) { if (gaps && gap[gaps * 2 - 1] == at) gap[gaps * 2 - 1] = r1; else { gap[gaps * 2] = at; gap[gaps++ * 2 + 1] = r1; } at = r1; }
                while (gaps && gap[gaps * 2 - 1] > r0) { own = true; if (gap[gaps * 2 - 2] < r0) { gap[gaps * 2 - 1] = r0; break; } gaps--; }
                if (own) { out[n++] = { x, e, g.color(j) }; if (at == rows && !gaps) return n; }
            }
            if (y != was || own) {
                was = y; known = false; since = (i32)least<i64>(x, (i64)(((double)f.rnd + per * ((double)ncy - (y + 0.5 - ny))) / (double)U) + 2);
                if (y - ny > (float)rows || r1 <= r0) { until = e; most_ = (i64)e - x; } else if (!gaps) { until = INT32_MAX; most_ = INT64_MAX; } else { const double v = gap[gaps * 2 - 1] + 1.0; until = (i32)most<i64>(INT32_MIN, (i64)(((double)f.rnd + per * ((double)ncy - v)) / (double)U) - 2); most_ = (i64)(per * (y - ny - v) / (double)U) - 2; }
            }
        }
    }
    return n;
}

// --- the 3D view: rows along the song's time

/// The notes that sound on a key at t, the latest first, at most so many; vel: how hard each was struck.
static inline int sounding(Sight &g, int key, i32 t, Seen *out, int *vel, int many = 16) {
    const Score &s = *g.s; const i64 a = s.keyAt[key]; if (t < 0 || a == s.keyAt[key + 1]) return 0;
    int n = 0, j = g.before(key, t - 1); for (i64 b = g.block; b >= a && n < many && !g.past(b, t + 1); b--, j = EACH) { if (s.last[b] <= t) continue; if (!g.open(b)) break; for (j = least(j, g.n - 1); j >= 0 && n < many; j--) { i32 x, e; g.one_(j, x, e); if (e <= t || e < x) continue; vel[n] = g.velocity(j); out[n++] = { x, e, g.color(j) }; } }
    return n;
}
/// When the first of a key's notes begins that begins after t; INT32_MAX: there is none.
static inline i32 after(Sight &g, int key, i32 t) {
    const Score &s = *g.s; const i64 a = s.keyAt[key], z = s.keyAt[key + 1]; if (a == z) return INT32_MAX; int j = g.before(key, t) + 1; i64 b = g.block; if (b < 0) { if (s.first[a] <= t) return INT32_MAX; b = a; j = 0; }
    for (; b < z; b++, j = 0) { if (!g.open(b)) break; for (; j < g.n; j++) { i32 x, e; g.one_(j, x, e); if (x > t && e >= x) return x; } }
    return INT32_MAX;
}
/// A key's notes that own one of the rows (row r: from at[r] on, up to at[rows]), the latest first; of those that begin by to and last until from. gap: room for two numbers a row.
static inline int along(Sight &g, int key, i32 from, i32 to, const i64 *at, int rows, Seen *out, int *gap) {
    const Score &s = *g.s; const i64 a = s.keyAt[key], z = s.keyAt[key + 1]; if (a == z || rows < 1) return 0;
    int n = 0, gaps = 0, low = rows, j = g.before(key, to); i64 b = g.block, since = INT64_MAX, until = INT64_MIN, tick = 0; bool known = false; if (b < 0) return 0;      // (low: rows below it have not been looked at; gap: the free stretches above, the lowest last. A note that begins at since or later and ends before until lies in rows that are taken)
    for (; b >= a && (low || gaps) && !g.past(b, from); b--, j = EACH) {
        if (s.last[b] < from || (s.first[b] >= since && s.last[b] < until)) continue;
        if (!g.open(b)) break; const bool dense = low > 0 && low < rows && b + 1 < z && at[low + 1] < 1LL << 40 && s.first[b + 1] - s.first[b] < (at[low + 1] - at[low]) * 8;
        for (j = least(j, g.n - 1); j >= 0 && (low || gaps); j--) {
            i32 x, e; if (dense && since != INT64_MAX && s.last[b] < until) { if (!known) { known = true; tick = s.clock.tick(since); } j = g.until(j + 1, tick) - 1; if (j < 0) break; g.one_(j, x, e); } else { g.all(); x = g.start[j]; e = g.end[j]; if (x >= since && e < until) continue; }
            if (e < x || e < from) continue;
            int q = low; while (q > 0 && at[q] > x) q--; if (q == rows) continue;
            int r = q + 1; if (r < rows && at[least(rows, r + 8)] <= e) { int lo = least(rows, r + 8), hi = rows + 1; while (hi - lo > 1) { const int m = (lo + hi) / 2; if (at[m] <= e) lo = m; else hi = m; } r = lo; } while (r < rows && at[r + 1] <= e) r++; r = least(rows, r);
            if (q < low) { if (gaps && gap[gaps * 2 - 2] == low) gap[gaps * 2 - 2] = q; else { gap[gaps * 2] = q; gap[gaps++ * 2 + 1] = low; } low = q; }
            bool own = false; while (gaps && gap[gaps * 2 - 2] < r) { own = true; if (gap[gaps * 2 - 1] > r) { gap[gaps * 2 - 2] = r; break; } gaps--; } if (own) out[n++] = { x, e, g.color(j) };
            const int up = gaps ? gap[gaps * 2 - 2] : rows; const i64 was = since; since = up > q ? at[q] : INT64_MAX; until = up < rows ? at[up + 1] : INT64_MAX; if (since != was) known = false;
        }
    }
    return n;
}
/// What a part of the song's time looks like on one key: how much of it is notes, and the one on top (its start, its colour; -1: none).
struct Row { float cover; i32 start; int color; };
/// 32 rows of 1 << level units each, from from on. A note counts for a row by the part of it that it lasts, all who are in it count, and one that is full needs no more.
static inline void rows32(Sight &g, int key, int level, i64 from, Row *to) {
    const Score &s = *g.s; const i64 a = s.keyAt[key], T0 = from, T1 = T0 + (32LL << level); const float each = 1.f / (float)(1LL << level); for (int i = 0; i < 32; i++) to[i] = { 0, 0, -1 };
    if (T1 <= 0 || T0 > INT32_MAX || a == s.keyAt[key + 1]) return;
    u32 full = 0; const i32 t0 = (i32)most<i64>(T0, INT32_MIN); i64 since = INT64_MAX, until = INT64_MIN; int j = g.before(key, (i32)least<i64>(INT32_MAX - 1, T1 - 1));       // (as above: what begins at since or later and ends by until lies in full rows)
    for (i64 b = g.block; b >= a && ~full && !g.past(b, t0); b--, j = EACH) {
        if (s.last[b] < T0 || (s.first[b] >= since && s.last[b] <= until)) continue;
        if (!g.open(b)) break; g.all();
        for (j = least(j, g.n - 1); j >= 0 && ~full; j--) {
            const i64 e = g.end[j], x = g.start[j]; if (e < x || e < T0 || (e == T0 && x < T0) || (x >= since && e <= until)) continue;
            const i64 y = most(x, T0), z = least(e, T1); const int first = (int)((y - T0) >> level), last = z > y ? (int)((z - 1 - T0) >> level) : first;
            for (int q = first; q <= last; q++) {
                Row &r = to[q]; if (r.color < 0) { r.color = g.color(j); r.start = (i32)x; } else if (r.cover >= 1) continue;
                const i64 s0 = T0 + ((i64)q << level), s1 = s0 + (1LL << level); r.cover += (float)(least(z, s1) - most(y, s0)) * each; if (r.cover >= 1) { r.cover = 1; full |= 1u << q; }
            }
            if (full >> first & 1) { const int up = __builtin_ctzll(~((u64)full >> first)); since = T0 + ((i64)first << level); until = first + up < 32 ? T0 + ((i64)(first + up) << level) : INT64_MAX; } else { since = INT64_MAX; until = INT64_MIN; }
        }
    }
}

// ------------------------------------------------------------------ the events, while playing

/// A song's channel events in order, read from its file as they are needed. One user each.
struct Feed : Source {
    /// The next event: when, in the song's units; status | data1 << 8 | data2 << 16; its track. more: there is one.
    i32 time = 0; u32 msg = 0; int track = 0; bool more = false;
    /// What each channel (c * 131 + x) was last sent before the next event, or -1. x: controllers, then 128 program, 129 pressure, 130 bend.
    i32 set[16 * 131];
    bool make(const Score *o, i64 f, const u8 *w) {
        s = o; file = f; whole = w; const size_t T = (size_t)s->tracks; const int each = w ? 0 : (int)most<i64>(256, least<i64>(1 << 16, (8LL << 20) / (i64)T)); tape = (Tape *)take(T * sizeof(Tape)); q = (int *)take(T * 4); if (each) buffer = (u8 *)take(T * (size_t)each); if (!tape || !q || (each && !buffer)) return false;
        for (size_t i = 0; i < T; i++) { new_(tape[i]); if (each) { tape[i].buf = buffer + i * (size_t)each; tape[i].room = each; } } return true;
    }
    ~Feed() { give(tape); give(q); give(buffer); }
    /// To the first event at us or later.
    void seek(i64 us) { const i64 want = begin(us); for (int i = n / 2 - 1; i >= 0; i--) down(i); tick = -1; part = 0; more = true; msg = 0; next(); while (more && time < want) next(); }
    /// The same, each track for itself: q has those that go on, and only tape, event and delta are used from there.
    void place(i64 us) {
        const i64 from = s->clock.tick(begin(us)); more = false; msg = 0;
        for (int i = 0; i < n; ) { Tape &k = tape[q[i]]; int st, d1, d2; bool on = true; while (on && k.tick < from) { event(k, st, d1, d2); on = delta(k); } if (on) i++; else q[i] = q[--n]; }
    }
    void next() {
        if (msg) { const u32 ty = msg & 0xF0; if (ty >= 0xB0) set[(msg & 15) * 131 + (ty == 0xB0 ? msg >> 8 & 127 : ty == 0xC0 ? 128 : ty == 0xD0 ? 129 : 130)] = (i32)msg; }
        while (n) {
            const int at = q[0]; Tape &k = tape[at]; if (k.tick != tick) { tick = k.tick; part = s->clock.find(tick, part); time = s->clock.time(tick, part); }
            int st, d1, d2; if (note(k, st, d1, d2)) { msg = (u32)(st | d1 << 8 | d2 << 16); track = at; if (k.tick != tick) down(0); return; }
            const bool good = event(k, st, d1, d2) == 1; if (good) { msg = (u32)(st | d1 << 8 | d2 << 16); track = at; } const bool on = delta(k); if (!on) q[0] = q[--n]; if (n && (!on || k.tick != tick)) down(0); if (good) return;
        }
        more = false; msg = 0;
    }
    Tape *tape = nullptr; int *q = nullptr, n = 0;
private:
    const Score *s = nullptr; int part = 0; u8 *buffer = nullptr; i64 tick = -1;       // (q: the tracks as a heap, by when their next event is, then by number)
    /// The tracks from the last mark before us on, in no order. Gives the time in the song's units.
    i64 begin(i64 us) {
        const i64 unit = s->clock.unit, want = us <= 0 ? 0 : (us + unit - 1) / unit, from = s->clock.tick(want); i64 lo = 0, hi = s->marks.n; while (lo < hi) { const i64 m = (lo + hi) / 2; if (s->marks.a[m].tick < from) lo = m + 1; else hi = m; }      // (the last mark before: events of its own tick may come just before it)
        n = 0; for (i32 &v : set) v = -1; const Mark *m = lo ? &s->marks.a[lo - 1] : nullptr; if (m) for (int i = 0; i < m->sets; i++) set[m->set[i * 2]] = (i32)m->set[i * 2 + 1];
        for (int i = 0; i < s->tracks; i++) {
            Tape &k = tape[i]; const Score::Span &z = s->span[i]; const u32 *o = m ? m->at + i * 3 : nullptr; if (o && (o[0] & o[1] & o[2]) == ~0u) continue;
            if (o) { start(k, z.from + (i64)((u64)o[0] | (u64)(o[1] & 255) << 32), z.to, m->tick + (i64)((u64)o[2] << 16 | o[1] >> 16), (int)(o[1] >> 8 & 255)); fill(k); if (k.p < k.e) q[n++] = i; } else { start(k, z.from, z.to, 0, 0); if (delta(k)) q[n++] = i; }
        }
        return want;
    }
    bool later(int a, int b) const { const i64 x = tape[a].tick, y = tape[b].tick; return x != y ? x > y : a > b; }
    void down(int i) { const int v = q[i]; while (true) { int c = 2 * i + 1; if (c >= n) break; if (c + 1 < n && later(q[c], q[c + 1])) c++; if (!later(v, q[c])) break; q[i] = q[c]; i = c; } q[i] = v; }
};
}
