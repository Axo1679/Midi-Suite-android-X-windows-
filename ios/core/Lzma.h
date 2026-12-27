// Unpacks xz, and the LZMA and LZMA2 of 7z archives, from one file into another: what is packed so that parts of it stand alone, by all cores at once. The same file in ios/core and in native, like Notes.h.
// The format is Igor Pavlov's (public domain). What is hard to guess, the bits of the bytes themselves, is worked out without branches, and what comes out lies in one piece of memory, so that nothing has to go around its end.
#pragma once
#include "Notes.h"

namespace notes {
/// One stream's state. win: the last bytes that came out, back to low, up to out; from sent on they have not been handed over yet.
struct Lzma {
    enum { SLACK = 320, INPUT = 24 };       // (what may be written behind the bytes that were asked for, and the most that one step reads)
    u8 *win = nullptr, *out = nullptr, *low = nullptr, *sent = nullptr; size_t room = 0, dict = 0; bool ended = false;     // (ended: it said itself that it is over)
    ~Lzma() { give(win); give(lit); }
    /// d: how far back its matches may reach. all: bytes that will come out; -1: not known. False: there is no memory.
    bool make(u64 d, i64 all) { dict = (size_t)most<u64>(4096, d); if (all >= 0 && (u64)all < dict) dict = (size_t)all + 1; room = dict + most<size_t>(4 << 20, dict / 2); if (all >= 0 && (u64)all < room) room = (size_t)all; room = (room + 15) / 16 * 16; win = (u8 *)take(room + SLACK); out = low = sent = win; return win != nullptr; }
    /// lc, lp and pb in one number, as the files have them.
    bool props(int q) { if (q >= 225) return false; lc = q % 9; q /= 9; lp = q % 5; pb = q / 5; const size_t n = (size_t)0x300 << (lc + lp); if (n > lits) { give(lit); lit = (u16 *)take(n * 2); lits = lit ? n : 0; } return lit != nullptr; }
    void reset() { for (size_t i = 0, n = (size_t)0x300 << (lc + lp); i < n; i++) lit[i] = 1024; u16 *p = (u16 *)&odds; for (size_t i = 0; i < sizeof odds / 2; i++) p[i] = 1024; state = 0; for (u32 &r : rep) r = 0; }
    bool start(const u8 *&in) { if (*in != 0) return false; range = ~0u; code = (u32)in[1] << 24 | (u32)in[2] << 16 | (u32)in[3] << 8 | in[4]; in += 5; return true; }
    /// Room for n more bytes: what matches can't reach any more goes. (All before out has been handed over.)
    void slide(size_t n) {
        if (win + room - out >= (ptrdiff_t)n) return; const size_t keep = least((size_t)(out - low), dict), by = (size_t)(out - win - (ptrdiff_t)keep) / 16 * 16; if (!by) return;
        __builtin_memmove(win, win + by, (size_t)(out - win) - by); out -= by; sent -= by; low = (size_t)(low - win) > by ? low - by : win;
    }
    /// On until many bytes or a few more are out (never more than left), or the input is at stop or after it: INPUT bytes behind that must be readable. False: it is damaged.
    bool run(const u8 *&input, const u8 *stop, size_t many, u64 left) {
        const u8 *in = input; u8 *o = out; u8 *const base = win, *const soft = o + many; const u64 all = (u64)(o - base) + left; u32 r = range, c = code, r0 = rep[0], r1 = rep[1], r2 = rep[2], r3 = rep[3], t, bound; int st = state;
        const u32 pm = (1u << pb) - 1, lm = (1u << lp) - 1; const int across = lc, up = 8 - lc; u16 *const L = lit; Odds &P = odds; bool good = true;
#define NORM if (r < 1u << 24) { r <<= 8; c = c << 8 | *in++; }
#define ASK(p) t = (p); NORM bound = (r >> 11) * t;
#define ZERO(p) { r = bound; (p) = (u16)(t + ((2048 - t) >> 5)); }
#define ONE(p) { r -= bound; c -= bound; (p) = (u16)(t - (t >> 5)); }
#define TAKEN(p, more) { ASK(p) const u32 b_ = c >= bound, k_ = 0u - b_; r = ((r - bound) & k_) | (bound & ~k_); c -= bound & k_; (p) = (u16)(t - ((t + ((31u - 2048u) & ~k_)) >> 5)); m = m * 2 + b_; more }
#define BIT(q) { u16 &p_ = (q)[m]; TAKEN(p_, ) }
        while (o < soft && in < stop) {
            const u32 ps = (u32)(o - base) & pm; u32 m = 1; u16 *p = &P.match[st][ps]; ASK(*p)
            if (c < bound) {
                ZERO(*p) u16 *q = L + (size_t)0x300 * ((((u32)(o - base) & lm) << across) + (o > low ? (u32)o[-1] >> up : 0));
                if (st < 7) { BIT(q) BIT(q) BIT(q) BIT(q) BIT(q) BIT(q) BIT(q) BIT(q) }
                else {      // (after a match: it is not the byte that would have come next in it, which helps to guess this one)
                    u32 w = o[-(ptrdiff_t)r0 - 1], f = 0x100;
#define NEXT { w <<= 1; const u32 g = w & f; u16 &p_ = q[f + g + m]; TAKEN(p_, f &= g ^ ~k_;) }
                    NEXT NEXT NEXT NEXT NEXT NEXT NEXT NEXT
                }
                *o++ = (u8)m; st = st < 4 ? 0 : st < 10 ? st - 3 : st - 6; continue;
            }
            ONE(*p) Len *l; u32 n; p = &P.isRep[st]; ASK(*p)
            if (c < bound) { ZERO(*p) l = &P.len; r3 = r2; r2 = r1; r1 = r0; st = st < 7 ? 7 : 10; }
            else {
                ONE(*p) p = &P.isRep0[st]; ASK(*p)
                if (c < bound) {
                    ZERO(*p) p = &P.isLong[st][ps]; ASK(*p)
                    if (c < bound) { ZERO(*p) if (r0 >= (size_t)(o - low)) { good = false; break; } *o = o[-(ptrdiff_t)r0 - 1]; o++; st = st < 7 ? 9 : 11; continue; }
                    ONE(*p)
                } else {
                    ONE(*p) u32 d; p = &P.isRep1[st]; ASK(*p)
                    if (c < bound) { ZERO(*p) d = r1; } else { ONE(*p) p = &P.isRep2[st]; ASK(*p) if (c < bound) { ZERO(*p) d = r2; } else { ONE(*p) d = r3; r3 = r2; } r2 = r1; } r1 = r0; r0 = d;
                }
                l = &P.repLen; st = st < 7 ? 8 : 11;
            }
            ASK(l->choice)
            if (c < bound) { ZERO(l->choice) u16 *q = l->low[ps]; BIT(q) BIT(q) BIT(q) n = m - 8; }
            else { ONE(l->choice) ASK(l->choice2) if (c < bound) { ZERO(l->choice2) u16 *q = l->mid[ps]; BIT(q) BIT(q) BIT(q) n = m; } else { ONE(l->choice2) u16 *q = l->high; BIT(q) BIT(q) BIT(q) BIT(q) BIT(q) BIT(q) BIT(q) BIT(q) n = m - 256 + 16; } }
            if (l == &P.len) {
                u16 *q = P.slot[least(n, 3u)]; m = 1; BIT(q) BIT(q) BIT(q) BIT(q) BIT(q) BIT(q) const u32 s = m - 64; r0 = s;
                if (s >= 4) {
                    int k = (int)(s >> 1) - 1; r0 = (2 | (s & 1)) << k; m = 1;
                    if (s < 14) { q = P.special + r0 - s; for (int i = 0; i < k; i++) { const u32 was = m; BIT(q) r0 += (m - was * 2) << i; } }
                    else {
                        for (k -= 4; k > 0; k--) { NORM r >>= 1; c -= r; const u32 z = 0u - (c >> 31); c += r & z; r0 += (z + 1) << (k + 3); }
                        for (int i = 0; i < 4; i++) { const u32 was = m; BIT(P.align) r0 += (m - was * 2) << i; } if (r0 == ~0u) { ended = true; break; }
                    }
                }
            }
            n += 2; if (r0 >= (size_t)(o - low) || (u64)(o - base) + n > all) { good = false; break; }
            const size_t d = (size_t)r0 + 1; const u8 *a = o - d; u8 *const z = o + n;
            if (d >= 16) do { __builtin_memcpy(o, a, 16); o += 16; a += 16; } while (o < z);
            else {
                if (d < 8) { static const u8 FAR[8] = { 0, 8, 8, 9, 8, 10, 12, 14 }; for (int i = 0; i < 8; i++) o[i] = a[i]; o += 8; a = o - FAR[d]; }        // (FAR: a multiple of the distance that is no shorter than what is copied at once)
                while (o < z) { __builtin_memcpy(o, a, 8); o += 8; a += 8; }
            }
            o = z;
        }
        NORM
#undef NEXT
#undef BIT
#undef TAKEN
#undef ONE
#undef ZERO
#undef ASK
#undef NORM
        input = in; out = o; range = r; code = c; rep[0] = r0; rep[1] = r1; rep[2] = r2; rep[3] = r3; state = st; return good;
    }
private:
    struct Len { u16 choice, choice2, low[16][8], mid[16][8], high[256]; };
    struct Odds { u16 match[12][16], isRep[12], isRep0[12], isRep1[12], isRep2[12], isLong[12][16], slot[4][64], special[128], align[16]; Len len, repLen; } odds; u16 *lit = nullptr; size_t lits = 0; u32 range = 0, code = 0, rep[4] = {}; int state = 0, lc = 0, lp = 0, pb = 0;
};

/// A checksum of U's bits (CRC-32 or xz's CRC-64), eight bytes at a time, and of long stretches three parts side by side.
template <class U> struct Sum {
    static constexpr U TURN = sizeof(U) == 4 ? (U)0xEDB88320u : (U)0xC96C5795D7870F42ull, FIRST = (U)1 << (sizeof(U) * 8 - 1); enum { PART = 4096 };
    U t[8][256], over;
    Sum() { for (int i = 0; i < 256; i++) { U v = (U)i; for (int k = 0; k < 8; k++) v = v & 1 ? v >> 1 ^ TURN : v >> 1; t[0][i] = v; } for (int k = 1; k < 8; k++) for (int i = 0; i < 256; i++) t[k][i] = t[k - 1][i] >> 8 ^ t[0][t[k - 1][i] & 255]; over = far(PART); }
    U eight(U c, const u8 *p) const { const u64 v = load(p) ^ c; return t[7][v & 255] ^ t[6][v >> 8 & 255] ^ t[5][v >> 16 & 255] ^ t[4][v >> 24 & 255] ^ t[3][v >> 32 & 255] ^ t[2][v >> 40 & 255] ^ t[1][v >> 48 & 255] ^ t[0][v >> 56]; }
    U on(U was, const u8 *p, size_t n) const {
        for (; n >= PART * 3; n -= PART * 3, p += PART * 2) { U a = ~was, b = ~(U)0, c = b; for (const u8 *z = p + PART; p < z; p += 8) { a = eight(a, p); b = eight(b, p + PART); c = eight(c, p + PART * 2); } was = times(times(~a, over) ^ ~b, over) ^ ~c; }
        U c = ~was; for (; n >= 8; n -= 8, p += 8) c = eight(c, p); for (; n; n--) c = c >> 8 ^ t[0][(c ^ *p++) & 255]; return ~c;
    }
    static U times(U a, U b) { U r = 0; for (U m = FIRST; m; m >>= 1) { r ^= b & ((U)0 - (U)((a & m) != 0)); b = b >> 1 ^ (TURN & ((U)0 - (b & 1))); } return r; }
    /// What n bytes more do to a checksum, as a factor.
    static U far(u64 n) { U p = FIRST >> 8, r = FIRST; for (; n; n >>= 1) { if (n & 1) r = times(r, p); p = times(p, p); } return r; }
    /// That of two stretches behind one another, from theirs; n: bytes in the second.
    static U joined(U a, U b, u64 n) { return times(a, far(n)) ^ b; }
};

/// One packed stream of a file, unpacked into another file. Set what is wanted; open; then work, by up to threads() threads at once; then finish.
struct Unpack {
    enum { FINE, DAMAGED, MEMORY, NO_ROOM, OTHER, STOPPED };       // (OTHER: packed in a way that is not done here)
    enum { XZ, LZMA2, LZMA };
    i64 file = -1, out = -1; const char *folder = nullptr; int kind = XZ, cores = 1;
    /// Or from memory, and to a function, in order: then by one thread only.
    const u8 *whole = nullptr; void (*sink)(void *with, const u8 *p, i64 n) = nullptr; void *with = nullptr;
    /// Where it lies in its file. dict, props: as the archive says them (LZMA2: only dict). size: bytes in it (LZMA; -1: not known).
    i64 at = 0, to = 0, dict = 0, size = -1; int props = 0;
    /// Of what comes out, only so many bytes from skip on; -1: all.
    i64 skip = 0, want = -1;
    /// Bytes written so far, and in all (0: not known); the CRC-32 of what was written (not of xz: that is checked here).
    i64 done = 0, total = 0; u32 crc = 0; int error = 0; bool stop = false;
    ~Unpack() { piece.free(); block.free(); }

    bool open() {
        c32(); c64();       // (their tables are made before there are other threads)
        if (kind == XZ) { if (!xz()) return false; }
        else if (sums = 1, kind == LZMA2) { i64 p = at; if (!scan(p, to, (u64)dict)) return false; }
        else if (!piece.add({ at, to, 0, size, (u64)dict, 0, 0, 0 })) return fail(MEMORY);
        total = want >= 0 ? want : kind == LZMA ? most<i64>(0, size) : made - skip; if (want >= 0 && kind != LZMA && made < skip + want) return fail(DAMAGED);
        if (folder && diskLeft(folder) < total + (64 << 20)) return fail(NO_ROOM);
        return true;
    }
    int threads() const { if (sink) return 1; i64 need = 1; for (i64 i = 0; i < piece.n; i++) { const Piece &x = piece.a[i]; const i64 d = (i64)least<u64>(x.dict, 1ull << 40) * 3 / 2 + (5 << 20); need = most(need, x.size >= 0 ? least(d, x.size + (1 << 20)) : d); } return (int)most<i64>(1, least(least<i64>(cores, piece.n), memoryLeft() / 3 / need)); }
    void work() { for (i64 i; !get(stop) && !get(error) && (i = add<i64>(next, 1)) < piece.n; ) { Piece &x = piece.a[i]; if (want >= 0 && (x.from >= skip + want || (x.size >= 0 && x.from + x.size <= skip))) continue; if (kind == LZMA) old(x); else chunks(x); } }
    /// After all threads' work.
    bool finish() {
        if (get(stop)) return fail(STOPPED); if (error) return false; u32 c = 0; for (i64 i = 0; i < piece.n; i++) { const Piece &x = piece.a[i]; if (x.wrote) c = Sum<u32>::joined(c, x.c32, (u64)x.wrote); } crc = c;
        if (kind == XZ) for (i64 i = 0, k = 0; i < block.n; i++) { const Block &b = block.a[i]; u32 x = 0; u64 y = 0; for (; k < b.end; k++) { const Piece &p = piece.a[k]; if (b.sum == 1) x = Sum<u32>::joined(x, p.c32, (u64)p.size); if (b.sum == 4) y = Sum<u64>::joined(y, p.c64, (u64)p.size); } if ((b.sum == 1 && x != (u32)b.said) || (b.sum == 4 && y != b.said)) return fail(DAMAGED); }
        return true;
    }
private:
    struct Piece { i64 at, to, from, size; u64 dict; u32 c32; u64 c64; i64 wrote; };        // (from: where it begins in what comes out)
    struct Block { i64 end; int sum; u64 said; };       // (end: the piece after its last one)
    List<Piece> piece; List<Block> block; i64 next = 0, made = 0; int sums = 0;      // (sums: which checksums are wanted, 1 | 4 as xz numbers them)
    i64 pull(i64 p, void *b, i64 n) const { if (!whole) return diskRead(file, p, b, n); if (n > 0) __builtin_memcpy(b, whole + p, (size_t)n); return n; }
    bool fail(int e) { int none = 0; __atomic_compare_exchange_n(&error, &none, e, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE); return false; }
    static const Sum<u32> &c32() { static const Sum<u32> s; return s; }
    static const Sum<u64> &c64() { static const Sum<u64> s; return s; }

    // --- where the parts are that stand alone

    /// LZMA2 from p to its end mark.
    bool scan(i64 &p, i64 e, u64 d) {
        bool any = false;
        while (true) {
            u8 b[6]; const i64 k = pull(p, b, least<i64>(6, e - p)); if (k < 1) return fail(DAMAGED); const int c = b[0]; if (c == 0) { if (any) piece.a[piece.n - 1].to = p; p++; return true; }
            if (k < 3 || (c > 2 && c < 128) || (c >= 128 && k < 6)) return fail(DAMAGED);
            if (c == 1 || c >= 0xE0) { if (any) piece.a[piece.n - 1].to = p; if (!piece.add({ p, 0, made, 0, d, 0, 0, 0 })) return fail(MEMORY); any = true; } else if (!any) return fail(DAMAGED);
            const i64 n = (c >= 128 ? (c & 31) << 16 : 0) + (b[1] << 8 | b[2]) + 1; p += c >= 128 ? 5 + (c >= 0xC0) + (b[3] << 8 | b[4]) + 1 : 3 + n; if (p >= e) return fail(DAMAGED); piece.a[piece.n - 1].size += n; made += n; if (get(stop)) return fail(STOPPED);
        }
    }
    static bool number(const u8 *&p, const u8 *e, u64 &v) { v = 0; for (int i = 0; i < 9 && p < e; i++) { const u8 c = *p++; v |= (u64)(c & 127) << 7 * i; if (c < 128) return true; } return false; }
    static u32 le(const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }
    bool xz() {
        static const u8 SIZE[16] = { 0, 4, 4, 4, 8, 8, 8, 16, 16, 16, 32, 32, 32, 64, 64, 64 }; u8 b[1100]; i64 p = at;
        while (p < to) {        // (streams behind one another)
            if (pull(p, b, 12) != 12 || b[0] != 0xFD || b[1] != '7' || b[2] != 'z' || b[3] != 'X' || b[4] != 'Z' || b[5] || b[6] || b[7] > 15 || c32().on(0, b + 6, 2) != le(b + 8)) return fail(DAMAGED);
            const int sum = b[7]; const i64 first = block.n; p += 12;
            while (true) {
                const i64 from = p, k = pull(p, b, least<i64>(1024, to - p)); if (k < 8) return fail(DAMAGED); if (b[0] == 0) break;
                const int h = (b[0] + 1) * 4; if (k < h || c32().on(0, b, (size_t)h - 4) != le(b + h - 4)) return fail(DAMAGED);
                const u8 *q = b + 2, *z = b + h - 4; const int f = b[1]; u64 packed = 0, whole = 0, id, n; if ((f & 0x40 && !number(q, z, packed)) || (f & 0x80 && !number(q, z, whole))) return fail(DAMAGED);
                if (f & 0x3F || !number(q, z, id) || id != 0x21) return fail(OTHER); if (!number(q, z, n) || n != 1 || q >= z || (*q & 63) > 40) return fail(DAMAGED);
                const int d = *q & 63; const i64 was = made; p += h; if (!scan(p, to, d == 40 ? 0xFFFFFFFFull : (u64)(2 | (d & 1)) << (d / 2 + 11))) return false; if ((f & 0x40 && packed != (u64)(p - from - h)) || (f & 0x80 && whole != (u64)(made - was))) return fail(DAMAGED);
                p = from + (p - from + 3) / 4 * 4; u8 s[64]; if (pull(p, s, SIZE[sum]) != SIZE[sum]) return fail(DAMAGED); p += SIZE[sum]; if (!block.add({ piece.n, sum, sum == 1 ? le(s) : le(s) | (u64)le(s + 4) << 32 })) return fail(MEMORY); sums |= sum;
            }
            // (the list of its blocks, only counted; and its end)
            i64 q = p + 1; u64 many = 0, x; i64 have = 0, at_ = 0; const auto one = [&](u64 &v) { v = 0; for (int i = 0; i < 9; i++) { if (at_ >= have) { have = pull(q, b, least<i64>(1024, to - q)); at_ = 0; if (have < 1) return false; } const u8 c = b[at_++]; q++; v |= (u64)(c & 127) << 7 * i; if (c < 128) return true; } return false; };
            if (!one(many) || many != (u64)(block.n - first)) return fail(DAMAGED); for (u64 i = 0; i < many * 2; i++) if (!one(x)) return fail(DAMAGED);
            q = p + (q - p + 3) / 4 * 4 + 4; if (pull(q, b, 12) != 12 || b[10] != 'Y' || b[11] != 'Z') return fail(DAMAGED); p = q + 12;
            while (to - p >= 4 && pull(p, b, 4) == 4 && !le(b)) p += 4;
        }
        return true;
    }

    // --- unpacking them

    /// What is read of a piece, some of it at a time; behind it are always a few zeros.
    struct In {
        enum { ROOM = 1 << 18, MORE = 64 }; const Unpack &u; i64 at, to; u8 *b, *p, *e; In(const Unpack &x, i64 a, i64 z) : u(x), at(a), to(z) { b = p = e = (u8 *)take(ROOM + MORE); } ~In() { give(b); }
        /// Whether n bytes are there from p on.
        bool has(size_t n) { if ((size_t)(e - p) < n && at < to) { const size_t k = (size_t)(e - p); __builtin_memmove(b, p, k); p = b; e = b + k; const i64 m = least<i64>(ROOM - (i64)k, to - at); if (u.pull(at, e, m) != m) { at = to; return false; } at += m; e += m; __builtin_memset(e, 0, MORE); } return (size_t)(e - p) >= n; }
    };
    /// What has come out goes to the file.
    bool hand(Lzma &z, Piece &x, i64 &at) {
        const i64 n = z.out - z.sent, a = most(at, skip), b = want < 0 ? at + n : least(at + n, skip + want);
        if (b > a) { const u8 *p = z.sent + (a - at); if (sums & 1) x.c32 = c32().on(x.c32, p, (size_t)(b - a)); if (sums & 4) x.c64 = c64().on(x.c64, p, (size_t)(b - a)); if (sink) sink(with, p, b - a); else if (!diskWrite(out, a - skip, p, b - a)) return fail(NO_ROOM); x.wrote += b - a; add<i64>(done, b - a); }
        z.sent = z.out; at += n; return true;
    }
    bool chunks(Piece &x) {
        Lzma z; In in(*this, x.at, x.to); if (!in.b || !z.make(x.dict, x.size)) return fail(MEMORY); i64 at = x.from; bool known = false; const i64 enough = want < 0 ? INT64_MAX : skip + want;
        while (in.has(1)) {
            if (get(stop) || get(error)) return false; if (!in.has(3)) return fail(DAMAGED); const u8 *p = in.p; const int c = p[0]; size_t n = (size_t)(p[1] << 8 | p[2]) + 1, k = 0; if (c >= 128) { if (!in.has(5)) return fail(DAMAGED); p = in.p; n += (size_t)(c & 31) << 16; k = (size_t)(p[3] << 8 | p[4]) + 1; }
            const size_t h = c < 128 ? 3 : c < 0xC0 ? 5 : 6; if (!in.has(h + (c < 128 ? n : k))) return fail(DAMAGED); p = in.p; if (z.win + z.room - z.out < (ptrdiff_t)n) { if (!hand(z, x, at)) return false; z.slide(n); if (z.win + z.room - z.out < (ptrdiff_t)n) return fail(DAMAGED); }
            if (c < 128) { __builtin_memcpy(z.out, p + 3, n); z.out += n; in.p += h + n; }
            else {
                if (c >= 0xC0) { if (!z.props(p[5])) return fail(p[5] >= 225 ? DAMAGED : MEMORY); known = true; } if (!known) return fail(DAMAGED); if (c >= 0xA0) z.reset();
                const u8 *q = p + h, *const e = q + k; u8 *const o = z.out; if (k < 5 || !z.start(q) || !z.run(q, e + 1, n, n) || z.out != o + n || q != e) return fail(DAMAGED); in.p += h + k;
            }
            if (z.out - z.sent >= 1 << 18 && !hand(z, x, at)) return false; if (at >= enough) return true;
        }
        return hand(z, x, at) && (at == x.from + x.size || fail(DAMAGED));
    }
    /// LZMA as it was before: one stream, that may say itself where it ends.
    bool old(Piece &x) {
        Lzma z; In in(*this, x.at, x.to); if (!in.b || !z.make(x.dict, x.size)) return fail(MEMORY); if (!z.props(props)) return fail(props >= 225 ? DAMAGED : MEMORY); z.reset(); if (!in.has(5)) return fail(DAMAGED);
        const u8 *p = in.p; if (!z.start(p)) return fail(DAMAGED); in.p = (u8 *)p; i64 at = 0; const i64 enough = want < 0 ? INT64_MAX : skip + want;
        while (!z.ended && (x.size < 0 || at + (z.out - z.sent) < x.size)) {
            if (get(stop) || get(error)) return false; in.has(4096); const i64 have = at + (z.out - z.sent); const u64 left = x.size < 0 ? 1ull << 62 : (u64)(x.size - have); const size_t some = (size_t)least<u64>(left, 1 << 18);
            if (z.win + z.room - z.out < (ptrdiff_t)some) { if (!hand(z, x, at)) return false; z.slide(some); }
            const u8 *q = in.p, *const end = in.at < in.to ? in.e - Lzma::INPUT : in.e + 1, *const was = z.out; if (q >= end || !z.run(q, end, some, left) || q > in.e) return fail(DAMAGED);
            if (q == in.p && z.out == was) return fail(DAMAGED); in.p = (u8 *)q; if (z.out - z.sent >= 1 << 18 && !hand(z, x, at)) return false; if (at >= enough) return true;
        }
        return hand(z, x, at) && ((x.size < 0 || at == x.size) || fail(DAMAGED));
    }
};
}
