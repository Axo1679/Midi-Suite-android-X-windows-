// 7z, rar and bz2 for Unpack.cpp: the port of the Android app's pack package.
#include "Unpack.h"
#include "Lzma.h"
#include <climits>
#pragma GCC diagnostic ignored "-Wparentheses"
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#include <zlib.h>

static const char *const DAMAGED = "This archive is damaged.", *const LOCKED = "This archive is locked with a password. Unpack it first.", *const PARTS = "This rar is one part of several. Join them into one archive first.", *const ROOM = "This archive needs more memory than there is.";
typedef std::function<void(const u8 *, size_t)> Out;
void lzma2(const u8 *d, int64_t n, size_t dict, const Out &out); void lzma(const u8 *d, int64_t n, int props, size_t dict, int64_t size, const Out &out); void inflateTo(const u8 *d, int64_t n, int bits, const Out &out);       // (Unpack.cpp's)
static uint64_t le(const u8 *p, int n) { uint64_t v = 0; for (int i = 0; i < n; i++) v |= (uint64_t)p[i] << 8 * i; return v; }
static int le32(const u8 *p) { return (int)(uint32_t)le(p, 4); }
static void put32(u8 *p, int v) { for (int i = 0; i < 4; i++) p[i] = (u8)((uint32_t)v >> 8 * i); }

namespace {
/// Bits from the highest of each byte on. Past the end there are zeros, for a while.
struct Bits {
    const u8 *b; int64_t n, p = 0; int bit = 0;
    Bits(const u8 *d, int64_t size) : b(d), n(size) {}
    /// The next 16 bits, without taking them.
    int peek() const { if (p + 3 <= n) return (b[p] << 16 | b[p + 1] << 8 | b[p + 2]) >> (8 - bit) & 0xFFFF; if (p > n + 64) throw Fail(DAMAGED); int v = 0; for (int i = 0; i < 3; i++) v = v << 8 | (p + i < n ? b[p + i] : 0); return v >> (8 - bit) & 0xFFFF; }
    void skip(int c) { bit += c; p += bit >> 3; bit &= 7; }
    uint32_t get(int c) { if (c == 0) return 0; if (c > 16) { const uint32_t hi = get(c - 16); return hi << 16 | get(16); } const int v = peek() >> (16 - c); skip(c); return (uint32_t)v; }
    void align() { if (bit > 0) { bit = 0; p++; } }
    int64_t at() const { return p * 8 + bit; }
};
/// A Huffman code of at most 15 bits.
struct Code {
    int top[17] = {}, pos[17] = {}; std::vector<uint16_t> num; uint16_t quick[1024] = {};       // (quick: symbol << 4 | length)
    Code() {}
    Code(const u8 *len, int n) : num((size_t)n) {
        int c[16] = {}; for (int i = 0; i < n; i++) c[len[i] & 15]++;
        c[0] = 0; for (int i = 1, up = 0; i < 16; i++) { up += c[i]; top[i] = up << (16 - i); up <<= 1; pos[i] = pos[i - 1] + c[i - 1]; }
        int q[17]; memcpy(q, pos, sizeof q); for (int i = 0; i < n; i++) { const int l = len[i] & 15; if (l > 0) num[(size_t)q[l]++] = (uint16_t)i; }
        for (int i = 0; i < 1024; i++) { const int v = i << 6; int l = 1; while (l < 11 && v >= top[l]) l++; if (l <= 10) { const int k = pos[l] + ((v - top[l - 1]) >> (16 - l)); if (k >= 0 && k < n) quick[i] = (uint16_t)(num[(size_t)k] << 4 | l); } }
    }
    int next(Bits &b) const {
        const int v = b.peek() & 0xFFFE, q = quick[v >> 6]; if (q) { b.skip(q & 15); return q >> 4; }
        int l = 1; while (l < 15 && v >= top[l]) l++;
        b.skip(l); const int k = pos[l] + ((v - top[l - 1]) >> (16 - l)); return k < 0 || k >= (int)num.size() ? 0 : num[(size_t)k];
    }
};
/// Code lengths of a code's own lengths: 20 of 4 bits, 15 then a count for zeros.
Code lengths(Bits &b) { u8 l[20] = {}; for (int i = 0; i < 20; ) { const int v = (int)b.get(4); if (v == 15) { const int z = (int)b.get(4); if (z == 0) l[i++] = 15; else i += z + 2; } else l[i++] = (u8)v; } return Code(l, 20); }

struct Ppmd {
    static constexpr int BIN[8] = { 0x3CDD, 0x1F3F, 0x59BF, 0x48F3, 0x64A1, 0x5ABC, 0x6632, 0x6051 }, EXP[16] = { 25, 14, 9, 7, 5, 5, 4, 4, 4, 3, 3, 3, 2, 2, 2, 2 };
    typedef std::function<int()> In;
    static const int UNIT = 12, INDEXES = 38, MAX = 124;
    std::vector<u8> m; const int size, maxOrder, start; const In in; const bool rar;
    int i2u[INDEXES] = {}, u2i[128] = {}, ns2bs[256] = {}, ns2i[256] = {}, free[INDEXES] = {}, bin[128 * 64] = {};
    int sum[401] = {}, shift[401] = {}, count[401] = {};
    int ps[256] = {}, up[64] = {}; bool mask[256] = {};
    int minC = 0, maxC = 0, found = 0, orderFall = 0, initEsc = 0, prevOk = 0, hiBits = 0, run = 0, initRun = 0, glued = 0, text = 0, units = 0, lo = 0, hi = 0, freq = 0;
    uint32_t low = 0, range = 0, code = 0, bottom = 0;

    static int fits(int size, int order) { if (size < 1 << 11 || size > 1 << 29 || order < 2 || order > 64) throw Fail(size > 1 << 29 ? "This archive needs more memory than there is." : DAMAGED); return size; }
    Ppmd(int size_, int order, In in_, bool rar_) : size(fits(size_, order)), maxOrder(order), start(4 - (size_ & 3)), in(std::move(in_)), rar(rar_) {
        m.assign((size_t)start + size + UNIT, 0);
        for (int i = 0, k = 0; i < INDEXES; i++) { int s = i >= 12 ? 4 : (i >> 2) + 1; do u2i[k++] = i; while (--s > 0); i2u[i] = k; }
        ns2bs[1] = 2; std::fill(ns2bs + 2, ns2bs + 11, 4); std::fill(ns2bs + 11, ns2bs + 256, 6);
        for (int i = 0; i < 3; i++) ns2i[i] = i;
        for (int i = 3, n = 3, k = 1; i < 256; i++) { ns2i[i] = n; if (--k == 0) k = ++n - 2; }
        again(); restart();
        shift[400] = 7; count[400] = 64;
    }
    /** The range decoder starts anew, the model stays. */
    void again() { if (!rar && in() != 0) throw Fail(DAMAGED); low = code = 0; range = 0xFFFFFFFFu; for (int i = 0; i < 4; i++) code = code << 8 | (uint32_t)in(); bottom = rar ? 0x8000 : 0; }
    void escape(int e) { initEsc = e; }

    int b8(int p) const { return m[p]; }
    int u16(int p) const { return m[p] | m[p + 1] << 8; }
    int i32(int p) const { return (int)(m[p] | m[p + 1] << 8 | m[p + 2] << 16 | (uint32_t)m[p + 3] << 24); }
    void w16(int p, int v) { m[p] = (u8) v; m[p + 1] = (u8) (v >> 8); }
    void w32(int p, int v) { w16(p, v); w16(p + 2, (int)((uint32_t)v >> 16)); }
    void copy(int to, int from, int n) { memmove(&m[to], &m[from], (size_t)n); }

    // ------------------------------------------------------------------ memory

    void insert(int p, int i) { w32(p, free[i]); free[i] = p; }
    int remove(int i) { int p = free[i]; free[i] = i32(p); return p; }
    void split(int p, int from, int to) {
        int n = i2u[from] - i2u[to], i = u2i[n - 1]; p += i2u[to] * UNIT;
        if (i2u[i] != n) { int k = i2u[--i]; insert(p + k * UNIT, n - k - 1); }
        insert(p, i);
    }
    void join() {
        const int head = start + size; int n = head;
        glued = 255;
        for (int i = 0; i < INDEXES; i++) { int next = free[i]; free[i] = 0; while (next != 0) { int p = next; w32(p + 4, n); w32(n + 8, p); n = p; next = i32(p); w16(p, 0); w16(p + 2, i2u[i]); } }
        w16(head, 1); w32(head + 4, n); w32(n + 8, head);
        if (lo != hi) w16(lo, 1);
        while (n != head) {
            int nu = u16(n + 2);
            while (true) {
                int b = n + nu * UNIT; nu += u16(b + 2);
                if (u16(b) != 0 || nu >= 0x10000) break;
                w32(i32(b + 8) + 4, i32(b + 4)); w32(i32(b + 4) + 8, i32(b + 8)); w16(n + 2, nu);
            }
            n = i32(n + 4);
        }
        for (n = i32(head + 4); n != head; ) {
            int next = i32(n + 4), nu = u16(n + 2), p = n;
            for (; nu > 128; nu -= 128, p += 128 * UNIT) insert(p, INDEXES - 1);
            int i = u2i[nu - 1];
            if (i2u[i] != nu) { int k = i2u[--i]; insert(p + k * UNIT, nu - k - 1); }
            insert(p, i); n = next;
        }
    }
    int rare(int i) {
        if (glued == 0) { join(); if (free[i] != 0) return remove(i); }
        int k = i;
        do if (++k == INDEXES) { int n = i2u[i] * UNIT; glued--; return units - text > n ? units -= n : 0; } while (free[k] == 0);
        int p = remove(k); split(p, k, i); return p;
    }
    int alloc(int i) { if (free[i] != 0) return remove(i); int n = i2u[i] * UNIT; if (n <= hi - lo) { int p = lo; lo += n; return p; } return rare(i); }
    int shrink(int p, int from, int to) {
        int a = u2i[from - 1], b = u2i[to - 1];
        if (a == b) return p;
        if (free[b] != 0) { int q = remove(b); copy(q, p, to * UNIT); insert(p, a); return q; }
        split(p, a, b); return p;
    }

    // ------------------------------------------------------------------ the model

    void restart() {
        std::fill(free, free + INDEXES, 0);
        text = start; hi = text + size; lo = units = hi - size / 8 / UNIT * 7 * UNIT; glued = 0;
        orderFall = maxOrder; run = initRun = -std::min(maxOrder, 12) - 1; prevOk = 0;
        minC = maxC = hi -= UNIT; w32(minC + 8, 0); w16(minC, 256); w16(minC + 2, 257);
        found = lo; lo += 128 * UNIT; w32(minC + 4, found);
        for (int i = 0; i < 256; i++) { int s = found + i * 6; m[s] = (u8) i; m[s + 1] = 1; w32(s + 2, 0); }
        for (int i = 0; i < 128; i++) for (int k = 0; k < 8; k++) for (int j = 0; j < 64; j += 8) bin[i * 64 + k + j] = (1 << 14) - BIN[k] / (i + 2);
        for (int i = 0; i < 25; i++) for (int k = 0; k < 16; k++) { int s = i * 16 + k; shift[s] = 3; sum[s] = 5 * i + 10 << 3; count[s] = 4; }
    }
    int successors(bool skip) {
        int c = minC, branch = i32(found + 2), n = 0, sym = m[found];
        if (!skip) up[n++] = found;
        while (i32(c + 8) != 0) {
            c = i32(c + 8); int s;
            if (u16(c) != 1) for (s = i32(c + 4); m[s] != sym; s += 6) { } else s = c + 2;
            int next = i32(s + 2);
            if (next != branch) { c = next; if (n == 0) return c; break; }
            up[n++] = s;
        }
        int symbol = m[branch], f;
        if (u16(c) == 1) f = m[c + 3];
        else {
            int s = i32(c + 4); while (m[s] != symbol) s += 6;
            int cf = b8(s + 1) - 1, s0 = u16(c + 2) - u16(c) - cf;
            f = 1 + (2 * cf <= s0 ? 5 * cf > s0 ? 1 : 0 : (2 * cf + 3 * s0 - 1) / (2 * s0));
        }
        while (n != 0) {
            int q;
            if (hi != lo) q = hi -= UNIT; else if (free[0] != 0) q = remove(0); else if ((q = rare(0)) == 0) return 0;
            w16(q, 1); m[q + 2] = (u8) symbol; m[q + 3] = (u8) f; w32(q + 4, branch + 1); w32(q + 8, c);
            w32(up[--n] + 2, q); c = q;
        }
        return c;
    }
    void swap(int a, int b) { for (int i = 0; i < 6; i++) { u8 t = m[a + i]; m[a + i] = m[b + i]; m[b + i] = t; } }
    void update() {
        int next = i32(found + 2), sym = m[found], ff = b8(found + 1);
        if (ff < MAX / 4 && i32(minC + 8) != 0) {
            int c = i32(minC + 8);
            if (u16(c) == 1) { if (b8(c + 3) < 32) m[c + 3]++; }
            else {
                int s = i32(c + 4);
                if (m[s] != sym) { do s += 6; while (m[s] != sym); if (b8(s + 1) >= b8(s - 5)) { swap(s, s - 6); s -= 6; } }
                if (b8(s + 1) < MAX - 9) { m[s + 1] += 2; w16(c + 2, u16(c + 2) + 2); }
            }
        }
        if (orderFall == 0) { minC = maxC = successors(true); if (minC == 0) { restart(); return; } w32(found + 2, minC); return; }
        m[text++] = (u8) sym; int succ = text;
        if (text >= units) { restart(); return; }
        if (next != 0) {
            if (next <= succ) { next = successors(false); if (next == 0) { restart(); return; } }
            if (--orderFall == 0) { succ = next; if (maxC != minC) text--; }
        } else { w32(found + 2, succ); next = minC; }
        ff = b8(found + 1);
        const int ns = u16(minC), s0 = u16(minC + 2) - ns - (ff - 1);
        for (int c = maxC; c != minC; c = i32(c + 8)) {
            int n = u16(c);
            if (n != 1) {
                if ((n & 1) == 0) {
                    int nu = n >> 1, i = u2i[nu - 1];
                    if (i != u2i[nu]) { int p = alloc(i + 1); if (p == 0) { restart(); return; } int o = i32(c + 4); copy(p, o, nu * UNIT); insert(o, i); w32(c + 4, p); }
                }
                int sf = u16(c + 2); w16(c + 2, sf + (2 * n < ns ? 1 : 0) + (4 * n <= ns && sf <= 8 * n ? 2 : 0));
            } else {
                int s = alloc(0); if (s == 0) { restart(); return; }
                copy(s, c + 2, 6); w32(c + 4, s);
                int f = b8(s + 1); f = f < MAX / 4 - 1 ? f << 1 : MAX - 4; m[s + 1] = (u8) f; w16(c + 2, f + initEsc + (ns > 3 ? 1 : 0));
            }
            int cs = u16(c + 2), cf = 2 * ff * (cs + 6), sf = s0 + cs;
            if (cf < 6 * sf) { cf = 1 + (cf > sf ? 1 : 0) + (cf >= 4 * sf ? 1 : 0); w16(c + 2, cs + 3); }
            else { cf = 4 + (cf >= 9 * sf ? 1 : 0) + (cf >= 12 * sf ? 1 : 0) + (cf >= 15 * sf ? 1 : 0); w16(c + 2, cs + cf); }
            int s = i32(c + 4) + n * 6; w32(s + 2, succ); m[s] = (u8) sym; m[s + 1] = (u8) cf; w16(c, n + 1);
        }
        maxC = minC = next;
    }
    u8 tmp[6];
    void rescale() {
        const int stats = i32(minC + 4); int s = found;
        memcpy(tmp, &m[s], 6); copy(stats + 6, stats, s - stats); memcpy(&m[stats], tmp, 6); s = stats;
        int escape = u16(minC + 2) - b8(s + 1), add = orderFall != 0 ? 1 : 0, all = b8(s + 1) + 4 + add >> 1; m[s + 1] = (u8) all;
        int i = u16(minC) - 1;
        do {
            s += 6; escape -= b8(s + 1); int f = b8(s + 1) + add >> 1; m[s + 1] = (u8) f; all += f;
            if (f > b8(s - 5)) { int q = s; do q -= 6; while (q != stats && f > b8(q - 5)); memcpy(tmp, &m[s], 6); copy(q + 6, q, s - q); memcpy(&m[q], tmp, 6); }
        } while (--i != 0);
        if (m[s + 1] == 0) {
            int n = u16(minC); do { i++; s -= 6; } while (m[s + 1] == 0);
            escape += i; w16(minC, n - i);
            if (n - i == 1) {
                int sym = m[stats], f = b8(stats + 1), next = i32(stats + 2);
                do { f -= f >> 1; escape >>= 1; } while (escape > 1);
                insert(stats, u2i[(n + 1 >> 1) - 1]); found = minC + 2; m[found] = (u8) sym; m[found + 1] = (u8) f; w32(found + 2, next);
                return;
            }
            int a = n + 1 >> 1, b = n - i + 1 >> 1; if (a != b) w32(minC + 4, shrink(stats, a, b));
        }
        w16(minC + 2, all + escape - (escape >> 1)); found = i32(minC + 4);
    }
    void go() { int c = i32(found + 2); if (orderFall == 0 && c > text) minC = maxC = c; else update(); }
    void more() { w16(minC + 2, u16(minC + 2) + 4); m[found + 1] += 4; }

    // ------------------------------------------------------------------ the range decoder

    int threshold(int total) { range /= (uint32_t)total; return (int)std::min<uint32_t>(INT_MAX, (code - low) / std::max<uint32_t>(1, range)); }
    void normal() {
        while (true) {
            if ((low ^ (low + range)) >> 24 != 0) { if (range >= bottom) break; range = (0u - low) & (bottom - 1); }
            code = code << 8 | (uint32_t)in(); range <<= 8; low <<= 8;
        }
    }
    void decode(int from, int n) { if (rar) low += (uint32_t)from * range; else code -= (uint32_t)from * range; range *= (uint32_t)n; normal(); }
    bool bit(int zero) {
        if (rar) { bool one = threshold(1 << 14) >= zero; decode(one ? zero : 0, one ? (1 << 14) - zero : zero); return one; }
        const uint32_t b = (range >> 14) * (uint32_t)zero; const bool one = code >= b;
        if (one) { code -= b; range -= b; } else range = b;
        normal(); return one;
    }

    /** The next byte; -1: the end, -2: damaged. */
    int next() {
        int n = u16(minC);
        if (n != 1) {
            int s = i32(minC + 4), all = u16(minC + 2), c = threshold(all), h = b8(s + 1);
            if (c < h) {
                decode(0, h); found = s; int r = b8(s);
                prevOk = 2 * h > all ? 1 : 0; run += prevOk; more(); if (b8(s + 1) > MAX) rescale();
                go(); return r;
            }
            prevOk = 0;
            for (int i = n - 1; i > 0; i--) {
                s += 6; int f = b8(s + 1);
                if ((h += f) > c) {
                    decode(h - f, f); found = s; int r = b8(s); more();
                    if (b8(s + 1) > b8(s - 5)) { swap(s, s - 6); found = s -= 6; if (b8(s + 1) > MAX) rescale(); }
                    go(); return r;
                }
            }
            if (c >= all) return -2;
            hiBits = b8(found) >= 0x40 ? 8 : 0; decode(h, all - h);
            std::fill(mask, mask + 256, false); for (int i = 0, q = i32(minC + 4); i < n; i++, q += 6) mask[b8(q)] = true;
        } else {
            int s = minC + 2; hiBits = b8(found) >= 0x40 ? 8 : 0;
            int k = (b8(s + 1) - 1) * 64 + prevOk + ns2bs[u16(i32(minC + 8)) - 1] + hiBits + (b8(s) >= 0x40 ? 16 : 0) + (run >> 26 & 32), p = bin[k];
            if (!bit(p)) { bin[k] = p + 128 - (p + 32 >> 7) & 0xFFFF; found = s; int r = b8(s); if (b8(s + 1) < 128) m[s + 1]++; prevOk = 1; run++; go(); return r; }
            bin[k] = p -= p + 32 >> 7; initEsc = EXP[p >> 10];
            std::fill(mask, mask + 256, false); mask[b8(s)] = true; prevOk = 0;
        }
        while (true) {
            int masked = u16(minC);
            do { orderFall++; int x = i32(minC + 8); if (x == 0) return -1; minC = x; } while (u16(minC) == masked);
            n = u16(minC); int h = 0, left = n - masked, k = 0;
            for (int s = i32(minC + 4); k < left; s += 6) if (!mask[b8(s)]) { h += b8(s + 1); ps[k++] = s; }
            int see = 400, e = 1;
            if (n != 256) {
                see = ns2i[left - 1] * 16 + (left < u16(i32(minC + 8)) - n ? 1 : 0) + (u16(minC + 2) < 11 * n ? 2 : 0) + (masked > left ? 4 : 0) + hiBits;
                int r = sum[see] >> shift[see]; sum[see] = sum[see] - r & 0xFFFF; e = r == 0 ? 1 : r;
            }
            int all = e + h, c = threshold(all);
            if (c < h) {
                int j = 0, t = 0; while ((t += b8(ps[j] + 1)) <= c) j++;
                int s = ps[j], f = b8(s + 1); decode(t - f, f);
                if (shift[see] < 7 && --count[see] == 0) { sum[see] = sum[see] << 1 & 0xFFFF; count[see] = 3 << shift[see]++ & 255; }
                found = s; int r = b8(s); more(); if (b8(s + 1) > MAX) rescale();
                run = initRun; update(); return r;
            }
            if (c >= all) return -2;
            decode(h, all - h); sum[see] = sum[see] + all & 0xFFFF;
            while (k > 0) mask[b8(ps[--k])] = true;
        }
    }
};

/// Unpacks bzip2, also several streams one after another.
void bunzip(Bits b, const Out &out) {
    std::vector<uint32_t> t; std::vector<u8> o; o.reserve(1 << 18); int size = 0; int64_t left = 0; uint32_t at = 0; int run = 0, prev = -1;
    auto begin = [&](bool first) { if (b.p + 10 > b.n && !first) return false; if (b.get(8) != 'B' || b.get(8) != 'Z' || b.get(8) != 'h') return false; const int l = (int)b.get(8) - '0'; if (l < 1 || l > 9) return false; size = l * 100000; if ((int)t.size() < size) t.resize((size_t)size); return true; };
    auto put = [&](u8 c) { o.push_back(c); if (o.size() == 1 << 18) { out(o.data(), o.size()); o.clear(); } };
    if (!begin(true)) throw Fail(DAMAGED);
    while (true) {
        const uint32_t a = b.get(24), c = b.get(24);
        if (a == 0x177245 && c == 0x385090) { b.get(32); b.align(); if (!begin(false)) break; run = 0; prev = -1; continue; }
        if (a != 0x314159 || c != 0x265359) throw Fail(DAMAGED);
        b.get(32); if (b.get(1) != 0) throw Fail(DAMAGED);
        const int from = (int)b.get(24), used = (int)b.get(16); int n = 0; u8 sym[256] = {};
        for (int i = 0; i < 16; i++) if (used >> (15 - i) & 1) { const int m = (int)b.get(16); for (int j = 0; j < 16; j++) if (m >> (15 - j) & 1) sym[n++] = (u8)(i * 16 + j); }
        const int groups = (int)b.get(3), many = (int)b.get(15); if (n == 0 || groups < 2 || groups > 6 || many == 0) throw Fail(DAMAGED);
        std::vector<u8> sel((size_t)many); u8 mtf[6] = { 0, 1, 2, 3, 4, 5 }; for (u8 &x : sel) { int j = 0; while (b.get(1) == 1) if (++j >= groups) throw Fail(DAMAGED); const u8 v = mtf[j]; memmove(mtf + 1, mtf, (size_t)j); mtf[0] = v; x = v; }
        const int all = n + 2; static thread_local int top[6][21], base[6][21], perm[6][258]; memset(top, 0, sizeof top); memset(base, 0, sizeof base); memset(perm, 0, sizeof perm);
        for (int g = 0; g < groups; g++) {
            int len[258], k[22] = {}, l = (int)b.get(5); for (int i = 0; i < all; i++) { while (b.get(1) == 1) { l += b.get(1) == 0 ? 1 : -1; if (l < 1 || l > 20) throw Fail(DAMAGED); } if (l < 1 || l > 20) throw Fail(DAMAGED); len[i] = l; k[l]++; }
            for (int i = 1, code = 0, q = 0; i <= 20; i++) { base[g][i] = q - code; for (int j = 0; j < all; j++) if (len[j] == i) perm[g][q++] = j; code += k[i]; top[g][i] = code; code <<= 1; }
        }
        u8 list[256]; memcpy(list, sym, 256); uint32_t count[256] = {}; int64_t puts = 0, rep = 0, bit = 1; int in = 0, s = 0, g = 0;
        while (true) {
            if (in == 0) { if (s >= many) throw Fail(DAMAGED); g = sel[(size_t)s++]; in = 50; }
            in--; int v = 0, l = 0; do { if (++l > 20) throw Fail(DAMAGED); v = v << 1 | (int)b.get(1); } while (v >= top[g][l]);
            const int at2 = v + base[g][l]; if (at2 < 0 || at2 >= all) throw Fail(DAMAGED); const int k = perm[g][at2];
            if (k < 2) { rep += bit << k; bit <<= 1; if (rep > size) throw Fail(DAMAGED); continue; }
            if (rep > 0) { const u8 x = list[0]; if (puts + rep > size) throw Fail(DAMAGED); count[x] += (uint32_t)rep; while (rep-- > 0) t[(size_t)puts++] = x; rep = 0; bit = 1; }
            if (k == n + 1) break;
            const u8 x = list[k - 1]; memmove(list + 1, list, (size_t)k - 1); list[0] = x; if (puts >= size) throw Fail(DAMAGED); count[x]++; t[(size_t)puts++] = x;
        }
        if (from >= puts) throw Fail(DAMAGED);
        for (int i = 0, z = 0; i < 256; i++) { const int k = (int)count[i]; count[i] = (uint32_t)z; z += k; }
        for (int64_t i = 0; i < puts; i++) t[count[t[(size_t)i] & 255]++] |= (uint32_t)i << 8;
        at = t[(size_t)from] >> 8; run = 0; prev = -1;
        for (left = puts; left > 0; left--) {
            const uint32_t v = t[at]; at = v >> 8; const int x = v & 255;
            if (run == 4) { for (int i = 0; i < x; i++) put((u8)prev); run = 0; prev = -1; continue; }       // (after four alike comes how many more)
            put((u8)x); if (x == prev) run++; else { prev = x; run = 1; }
        }
    }
    if (!o.empty()) out(o.data(), o.size());
}

/// What rar's methods unpack into: the last bytes, which later ones refer back to, and the filters over them.
struct Lz {
    typedef std::function<std::vector<u8>(std::vector<u8>, int64_t)> Filter;        // (the second: where the bytes begin in the file)
    struct Part { int64_t start; int n; Filter f; };
    std::vector<u8> w; size_t mask; std::vector<Part> parts; size_t first = 0; int64_t done = 0, from = 0, look = 0, pos = 0; Out o;
    /// back: the farthest a reference goes; total: all that will be unpacked.
    Lz(int64_t back, int64_t total) { int64_t n = 1 << 16; const int64_t want = std::min(std::max<int64_t>(back, 16 << 20), std::max<int64_t>(1, total)); while (n < want) n <<= 1; if (n > 1 << 30) throw Fail(ROOM); w.resize((size_t)n); mask = (size_t)n - 1; }
    void begin(Out to) { o = std::move(to); from = done = pos; parts.clear(); first = 0; look = pos + (1 << 20); }
    void literal(int b) { w[(size_t)pos & mask] = (u8)b; if (++pos >= look) flush(false); }
    void copy(int64_t back, int n) {
        if (back <= 0 || back > (int64_t)w.size() || back > pos) throw Fail(DAMAGED);
        size_t s = (size_t)(pos - back) & mask, d = (size_t)pos & mask;
        if (back >= n && s + n <= w.size() && d + n <= w.size()) memcpy(&w[d], &w[s], (size_t)n); else for (int i = 0; i < n; i++) { w[d] = w[s]; s = (s + 1) & mask; d = (d + 1) & mask; }
        if ((pos += n) >= look) flush(false);
    }
    void filter(int64_t start, int n, Filter f) { if (n < 0 || n > 4 << 20 || start < done || start > pos + (8 << 20)) throw Fail(DAMAGED); parts.push_back({ start, n, std::move(f) }); }
    void unfilter() { parts.clear(); first = 0; }
    void put(int64_t to) { while (done < to) { const size_t i = (size_t)done & mask, n = (size_t)std::min<int64_t>(to - done, (int64_t)(w.size() - i)); o(&w[i], n); done += (int64_t)n; } }
    void flush(bool end) {
        while (first < parts.size()) {
            const int64_t start = parts[first].start; const int n = parts[first].n; put(std::min(pos, std::max(done, start)));
            if (start + n > pos || start < done) { if (start < done || end) throw Fail(DAMAGED); break; }
            std::vector<u8> b((size_t)n); for (int i = 0; i < n; ) { const size_t s = (size_t)(start + i) & mask; const int k = (int)std::min<int64_t>(n - i, (int64_t)(w.size() - s)); memcpy(&b[(size_t)i], &w[s], (size_t)k); i += k; }
            do { b = parts[first].f(std::move(b), start - from); first++; } while (first < parts.size() && parts[first].start == start && parts[first].n == n);
            o(b.data(), b.size()); done += (int64_t)b.size();
        }
        if (first == parts.size()) { parts.clear(); first = 0; put(pos); }
        look = pos + (1 << 20);
    }
};

typedef std::vector<u8> Bytes;
Lz::Filter deltaOf(int channels) { return [channels](Bytes b, int64_t) { Bytes r(b.size()); size_t s = 0; for (int c = 0; c < channels; c++) { u8 v = 0; for (size_t i = (size_t)c; i < b.size(); i += (size_t)channels) r[i] = v = (u8)(v - b[s++]); } return r; }; }
Lz::Filter x86(bool e9) {
    return [e9](Bytes b, int64_t at) {
        for (size_t i = 0; i + 4 < b.size(); i++) {
            if (b[i] != 0xE8 && !(e9 && b[i] == 0xE9)) continue;
            const int here = (int)((at + (int64_t)i + 1) & 0xFFFFFF), a = le32(&b[i + 1]); if (a < 0) { if (a + here >= 0) put32(&b[i + 1], a + 0x1000000); } else if (a < 0x1000000) put32(&b[i + 1], a - here);
            i += 4;
        }
        return b;
    };
}
Lz::Filter arm() { return [](Bytes b, int64_t at) { for (size_t i = 0; i + 3 < b.size(); i += 4) if (b[i + 3] == 0xEB) { const int a = (le32(&b[i]) & 0xFFFFFF) - (int)((at + (int64_t)i) / 4); b[i] = (u8)a; b[i + 1] = (u8)(a >> 8); b[i + 2] = (u8)(a >> 16); } return b; }; }
Lz::Filter rgbOf(int stride, int red) {
    return [stride, red](Bytes b, int64_t) {
        const int n = (int)b.size(); Bytes r(b.size()); size_t s = 0;
        for (int c = 0; c < 3; c++) {
            int v = 0;
            for (int i = c; i < n; i += 3) {
                const int64_t p = (int64_t)i - stride;
                if (p >= 0 && p < n) { const int up = p + 3 < n ? r[(size_t)p + 3] : 0, dia = r[(size_t)p], pa = std::abs(up - dia), pb = std::abs(v - dia), pc = std::abs(up - dia + v - dia); if (pa > pb || pa > pc) v = pb <= pc ? up : dia; }
                v = (v - b[s++]) & 255; r[(size_t)i] = (u8)v;
            }
        }
        for (int i = std::max(0, red); i < n - 2; i += 3) { r[(size_t)i] = (u8)(r[(size_t)i] + r[(size_t)i + 1]); r[(size_t)i + 2] = (u8)(r[(size_t)i + 2] + r[(size_t)i + 1]); }
        return r;
    };
}
Lz::Filter audioOf(int channels) {
    return [channels](Bytes b, int64_t) {
        Bytes r(b.size()); size_t s = 0;
        for (int c = 0; c < channels; c++) {
            int d0 = 0, d1 = 0, d2 = 0, step = 0, prev = 0, k[3] = {}, e[7] = {}, count = 0;
            for (size_t i = (size_t)c; i < b.size(); i += (size_t)channels, count++) {
                const int x = (int8_t)b[s++]; d2 = d1; d1 = step - d0; d0 = step; const int guess = (8 * prev + k[0] * d0 + k[1] * d1 + k[2] * d2) >> 3 & 255, v = (guess - x) & 255, m = x * 8;
                e[0] += std::abs(m); e[1] += std::abs(m - d0); e[2] += std::abs(m + d0); e[3] += std::abs(m - d1); e[4] += std::abs(m + d1); e[5] += std::abs(m - d2); e[6] += std::abs(m + d2);
                step = (int8_t)(v - prev); prev = v; r[i] = (u8)v; if (count & 31) continue;
                int best = 0; for (int j = 1; j < 7; j++) if (e[j] < e[best]) best = j;
                memset(e, 0, sizeof e); if (best > 0) { const int j = (best - 1) / 2; if (best & 1) { if (k[j] >= -16) k[j]--; } else if (k[j] < 16) k[j]++; }
            }
        }
        return r;
    };
}

/// Reads rar archives: version 5 (and 7's), and version 4's as WinRAR 3 and 4 made them.
struct Rar : Packed {
    struct Entry { std::string name; int64_t at = 0, packed = 0, window = 0, size = 0; int method = 0, version = 0; uint32_t crc = 0; bool checked = false, solid = false, locked = false, split = false, dir = false; };
    const u8 *d; const int64_t n; std::vector<Entry> all; std::vector<size_t> shown; bool five;
    std::unique_ptr<Lz> w; std::unique_ptr<Bits> b; Code main, dist, low, rep; u8 lens[404] = {}; int64_t old[4] = {}; int lastLen = 0; bool tables = false, ppm = false; int esc = 2, lowLast = 0, lowAgain = 0; std::unique_ptr<Ppmd> model;
    Rar(const u8 *d, int64_t n) : d(d), n(n) { need(0, 8); five = d[6] == 1; const bool locked = five ? list5() : list4(); if (locked && all.empty()) throw Fail(LOCKED); for (size_t i = 0; i < all.size(); i++) if (!all[i].dir) { shown.push_back(i); names.push_back(all[i].name); } }
    const u8 *need(int64_t at, int64_t k) const { if (at < 0 || k < 0 || at + k > n) throw Fail(DAMAGED); return d + at; }

    static int64_t vint(const u8 *b, size_t size, size_t &p) { uint64_t r = 0; for (int i = 0; i < 10; i++) { if (p >= size) throw Fail(DAMAGED); const u8 c = b[p++]; r |= (uint64_t)(c & 127) << 7 * i; if (c < 128) break; } return (int64_t)r; }
    /// True: its names are locked.
    bool list5() {
        for (int64_t at = 8; at + 7 <= n; ) {
            const u8 *h = d + at; size_t p = 4; const int64_t size = vint(h, (size_t)std::min<int64_t>(12, n - at), p); if (size <= 0 || size > 2 << 20) throw Fail(DAMAGED);
            const int64_t body = at + (int64_t)p; const u8 *q = need(body, size); const size_t z = (size_t)size; p = 0; const int type = (int)vint(q, z, p), flags = (int)vint(q, z, p); int64_t extra = 0, data = 0;
            if (flags & 1) extra = vint(q, z, p);
            if (flags & 2) data = vint(q, z, p);
            if (extra < 0 || data < 0) throw Fail(DAMAGED);
            at = body + size; if (type == 4) return true; if (type == 5) return false;
            if (type == 2) {
                Entry e; e.at = at; e.packed = data; e.split = (flags & 0x18) != 0; const int ff = (int)vint(q, z, p); const int64_t un = vint(q, z, p); e.size = ff & 8 ? -1 : un; vint(q, z, p); if (ff & 2) p += 4;
                if (ff & 4) { if (p + 4 > z) throw Fail(DAMAGED); e.crc = (uint32_t)le(q + p, 4); e.checked = true; p += 4; }
                const int c = (int)vint(q, z, p); vint(q, z, p); const int64_t l = vint(q, z, p); if (l < 0 || p > z || l > (int64_t)(z - p)) throw Fail(DAMAGED);
                e.name.assign((const char *)q + p, (size_t)l); p += (size_t)l; e.dir = ff & 1; e.version = c & 63; e.solid = c & 64; e.method = c >> 7 & 7; e.window = 0x20000LL << (c >> 10 & (e.version == 0 ? 15 : 31)); if (e.version == 1) e.window += e.window / 32 * (c >> 15 & 31);
                p = (size_t)std::max<int64_t>((int64_t)p, size - extra); while (p + 1 < z) { const int64_t s = vint(q, z, p); if (s <= 0) break; const size_t next = p + (size_t)std::min<int64_t>(s, size); if (vint(q, z, p) == 1) { e.locked = true; e.checked = false; } p = next; }
                all.push_back(e);
            }
            if (data > n) break; at += data;
        }
        return false;
    }
    bool list4() {
        for (int64_t at = 7; at + 7 <= n; ) {
            const u8 *h = d + at; const int type = h[2], flags = (int)le(h + 3, 2), size = (int)le(h + 5, 2); if (size < 7) throw Fail(DAMAGED);
            const int64_t have = std::min<int64_t>(size, n - at); if (type == 0x73 && flags & 0x80) return true; if (type == 0x7B) return false;
            int64_t data = flags & 0x8000 && have >= 11 ? (int64_t)le(h + 7, 4) : 0;
            if (type == 0x74) {
                if (have < 40) { if (have < 32) throw Fail(DAMAGED); }
                Entry e; e.at = at + size; e.size = (int64_t)le(h + 11, 4); e.crc = (uint32_t)le(h + 16, 4); e.checked = true; e.version = h[24]; e.method = h[25] - 0x30; const int l = (int)le(h + 26, 2); int p = 32;
                if (flags & 0x100) { if (have < 40) throw Fail(DAMAGED); data += (int64_t)le(h + 32, 4) << 32; e.size += (int64_t)le(h + 36, 4) << 32; p = 40; }
                if (data < 0 || e.size < 0 || p + l > have) throw Fail(DAMAGED);
                int z = 0; while (z < l && h[p + z]) z++;
                const bool wide = (flags & 0x200) && z == l; if (wide) e.name.assign((const char *)h + p, (size_t)z); else for (int i = 0; i < z; i++) { const u8 c = h[p + i]; if (c < 128) e.name += (char)c; else { e.name += (char)(0xC0 | c >> 6); e.name += (char)(0x80 | (c & 63)); } }
                for (char &c : e.name) if (c == '\\') c = '/';
                e.packed = data; e.split = flags & 3; e.locked = flags & 4; e.solid = flags & 0x10; e.dir = (flags & 0xE0) == 0xE0; e.window = 4 << 20; all.push_back(e);
            }
            if (data > n) break; at += size + data;
        }
        return false;
    }
    void write(size_t item, const Out &o, uint32_t *crc, bool *checked) override {
        const size_t k = shown[item]; size_t a = k; const Entry &t = all[k]; *crc = t.crc; *checked = t.checked; if (t.split) throw Fail(PARTS);
        if (t.method == 0) { if (t.locked) throw Fail(LOCKED); const u8 *x = need(t.at, t.packed); for (int64_t i = 0; i < t.packed; i += 1 << 20) o(x + i, (size_t)std::min<int64_t>(1 << 20, t.packed - i)); return; }
        // (in a solid archive the files before it are needed: unpacked too, and thrown away)
        while (a > 0 && all[a].solid) a--;
        int64_t total = 0, back = 0; for (size_t i = a; i <= k; i++) { const Entry &e = all[i]; if (e.dir || e.method == 0) continue; back = std::max(back, e.window); total = e.size < 0 || total < 0 || e.size > INT64_MAX / 2 - total ? -1 : total + e.size; }
        w.reset(new Lz(back, total < 0 ? INT64_MAX : total + 1024)); fresh();
        for (size_t i = a; i <= k; i++) {
            const Entry &e = all[i]; if (e.dir || e.method == 0 || e.size == 0) continue; if (e.locked) throw Fail(LOCKED); if (e.split) throw Fail(PARTS);
            if (i == k) w->begin(o); else w->begin([](const u8 *, size_t) {});
            const int64_t end = e.size < 0 ? INT64_MAX : w->pos + e.size; b.reset(new Bits(need(e.at, e.packed), e.packed));
            if (five) { if (e.version > 1) throw Fail("This rar archive needs a newer version of MIDI Suite."); unpack5(end, e.version == 0 ? 64 : 80); } else { if (e.version < 29) throw Fail("This rar archive was made by a version too old to be read here."); unpack4(end); }
            w->flush(true);
        }
        w.reset(); b.reset(); model.reset();
    }
    void fresh() { memset(old, 0, sizeof old); lastLen = 0; tables = false; memset(lens, 0, sizeof lens); ppm = false; model.reset(); esc = 2; programs.clear(); lastProgram = 0; }
    int64_t take(int i) { const int64_t x = old[i]; for (; i > 0; i--) old[i] = old[i - 1]; return old[0] = x; }
    void push(int64_t x) { old[3] = old[2]; old[2] = old[1]; old[1] = old[0]; old[0] = x; }

    int length5(int s) { if (s < 8) return s + 2; const int k = s / 4 - 1; return 2 + ((4 | (s & 3)) << k) + (int)b->get(k); }
    uint32_t number5() { const int c = (int)b->get(2) + 1; uint32_t v = 0; for (int i = 0; i < c; i++) v |= b->get(8) << 8 * i; return v; }
    void unpack5(int64_t end, int slots) {
        int64_t stop = 0; bool over = false;
        while (w->pos < end) {
            if (b->at() >= stop) {
                if (over) break;
                b->align(); const int f = (int)b->get(8); int sum = (int)b->get(8) ^ f ^ 0x5A, c = (f >> 3 & 3) + 1, z = 0; if (c == 4) throw Fail(DAMAGED);
                for (int i = 0; i < c; i++) { const int v = (int)b->get(8); z |= v << 8 * i; sum ^= v; } if (sum & 255) throw Fail(DAMAGED);
                stop = b->at() + z * 8LL - (8 - ((f & 7) + 1)); over = f & 0x40;
                if (f & 0x80) {
                    const Code p = lengths(*b); const int many = 306 + slots + 16 + 44; Bytes l((size_t)many);
                    for (int i = 0; i < many; ) { const int s = p.next(*b); if (s < 16) { l[(size_t)i++] = (u8)s; continue; } int r = (s & 1) == 0 ? 3 + (int)b->get(3) : 11 + (int)b->get(7); if (s < 18 && i == 0) throw Fail(DAMAGED); const u8 v = s < 18 ? l[(size_t)i - 1] : 0; while (r-- > 0 && i < many) l[(size_t)i++] = v; }
                    main = Code(l.data(), 306); dist = Code(&l[306], slots); low = Code(&l[(size_t)(306 + slots)], 16); rep = Code(&l[(size_t)(322 + slots)], 44); tables = true;
                }
                if (!tables) throw Fail(DAMAGED);
                continue;
            }
            const int s = main.next(*b); if (s < 256) { w->literal(s); continue; }
            if (s == 256) {
                const int64_t at = w->pos + number5(); const uint32_t z = number5(); const int kind = (int)b->get(3); if (kind > 3 || z > 4u << 20) throw Fail(DAMAGED);
                w->filter(at, (int)z, kind == 0 ? deltaOf((int)b->get(5) + 1) : kind == 1 ? x86(false) : kind == 2 ? x86(true) : arm()); continue;
            }
            if (s == 257) { if (lastLen) w->copy(old[0], lastLen); continue; }
            if (s < 262) { const int64_t x = take(s - 258); lastLen = length5(rep.next(*b)); w->copy(x, lastLen); continue; }
            int z = length5(s - 262); const int q = dist.next(*b); int64_t x = 1;
            if (q < 4) x += q; else { const int y = q / 2 - 1; x += (int64_t)(2 | (q & 1)) << y; if (y < 4) x += b->get(y); else { if (y > 4) x += (y - 4 > 24 ? ((int64_t)b->get(y - 28) << 24 | b->get(24)) : (int64_t)b->get(y - 4)) << 4; x += low.next(*b); } }
            if (x > 0x100) z++; if (x > 0x2000) z++; if (x > 0x40000) z++;
            push(x); lastLen = z; w->copy(x, z);
        }
    }

    void tables4() {
        b->align(); tables = true;
        if ((ppm = b->get(1) == 1)) {
            const int f = (int)b->get(7); int mb = 0; if (f & 0x20) mb = (int)b->get(8) + 1; else if (!model) throw Fail(DAMAGED);
            int e = -1; if (f & 0x40) e = (int)b->get(8); esc = e < 0 ? 2 : e;
            if (mb > 0) { int o = (f & 31) + 1; if (o > 16) o = 16 + (o - 16) * 3; if (o == 1) throw Fail(DAMAGED); model.reset(new Ppmd(mb << 20, o, [this] { return (int)b->get(8); }, true)); } else model->again();
            if (e >= 0) model->escape(e);
            return;
        }
        if (b->get(1) == 0) memset(lens, 0, sizeof lens);
        const Code p = lengths(*b);
        for (int i = 0; i < 404; ) { const int s = p.next(*b); if (s < 16) { lens[i] = (u8)((lens[i] + s) & 15); i++; continue; } int r = (s & 1) == 0 ? 3 + (int)b->get(3) : 11 + (int)b->get(7); if (s < 18 && i == 0) throw Fail(DAMAGED); const u8 v = s < 18 ? lens[i - 1] : 0; while (r-- > 0 && i < 404) lens[i++] = v; }
        main = Code(lens, 299); dist = Code(lens + 299, 60); low = Code(lens + 359, 17); rep = Code(lens + 376, 28); lowLast = lowAgain = 0;
    }
    void unpack4(int64_t end) {
        static const int LEN[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 20, 24, 28, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224 }, MORE[] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5 }, NEAR[] = { 0, 4, 8, 16, 32, 64, 128, 192 }, NEAR_BITS[] = { 2, 2, 3, 4, 5, 6, 6, 6 };
        struct Far { int at[60], bits[60]; Far() { for (int i = 0, a = 0; i < 60; i++) { at[i] = a; bits[i] = i < 4 ? 0 : i < 36 ? i / 2 - 1 : i < 48 ? 16 : 18; a += 1 << bits[i]; } } }; static const Far DIST;
        if (!tables) tables4();
        while (true) {
            if (ppm) {
                int c = model->next(); if (c < 0) throw Fail(DAMAGED); if (c != esc) { if (w->pos >= end) return; w->literal(c); continue; }
                c = model->next(); if (c == 0) { tables4(); continue; } if (c == 2) { tables = false; return; } if (c == 3) { program(true); continue; }
                if (c == 4) { int x = 0; for (int i = 0; i < 3; i++) x = x << 8 | next(true); const int z = next(true) + 32; w->copy(x + 2, z); continue; }
                if (c == 5) { w->copy(1, next(true) + 4); continue; } if (c < 0) throw Fail(DAMAGED); w->literal(esc); continue;
            }
            const int s = main.next(*b); if (s != 256 && w->pos >= end) return; if (s < 256) { w->literal(s); continue; }
            if (s == 256) { if (b->get(1) == 1) { tables4(); continue; } tables = b->get(1) == 0; return; }
            if (s == 257) { program(false); continue; } if (s == 258) { if (lastLen) w->copy(old[0], lastLen); continue; }
            int z; int64_t x;
            if (s < 263) { x = take(s - 259); const int l = rep.next(*b); z = LEN[l] + 2 + (int)b->get(MORE[l]); } else if (s < 271) { x = NEAR[s - 263] + 1 + (int)b->get(NEAR_BITS[s - 263]); z = 2; push(x); }
            else {
                z = LEN[s - 271] + 3 + (int)b->get(MORE[s - 271]); const int q = dist.next(*b), y = DIST.bits[q]; x = DIST.at[q] + 1;
                if (q > 9) { if (y > 4) x += b->get(y - 4) << 4; if (lowAgain > 0) { lowAgain--; x += lowLast; } else { const int l = low.next(*b); if (l == 16) { lowAgain = 15; x += lowLast; } else x += lowLast = l; } } else x += b->get(y);
                if (x >= 0x2000) z++; if (x >= 0x40000) z++; push(x);
            }
            lastLen = z; w->copy(x, z);
        }
    }
    // rar 4 sends its filters as programs; only the usual ones are known, by their sums
    struct Program { uint64_t sum; int last; }; std::vector<Program> programs; int lastProgram = 0;
    int next(bool m) { const int v = m ? model->next() : (int)b->get(8); if (v < 0) throw Fail(DAMAGED); return v; }
    static uint32_t number(Bits &v) { switch (v.get(2)) { case 0: return v.get(4); case 1: { const uint32_t x = v.get(8); return x >= 16 ? x : 0xFFFFFF00u | x << 4 | v.get(4); } case 2: return v.get(16); default: return v.get(32); } }
    void program(bool m) {
        const int f = next(m); int z = (f & 7) + 1; if (z == 7) z = next(m) + 7; else if (z == 8) { z = next(m) << 8; z |= next(m); } Bytes c((size_t)z + 1); for (int i = 0; i < z; i++) c[(size_t)i] = (u8)next(m);
        Bits v(c.data(), z); int64_t k = lastProgram; if (f & 0x80) { k = number(v); if (k == 0) { programs.clear(); w->unfilter(); } else k--; } if (k < 0 || k > (int64_t)programs.size() || k > 1024) throw Fail(DAMAGED); lastProgram = (int)k;
        const bool fresh2 = k == (int64_t)programs.size(); int64_t at = w->pos + number(v); if (f & 0x40) at += 258; const int size = f & 0x20 ? (int)number(v) : fresh2 ? 0 : programs[(size_t)k].last; int r[8] = {}; r[4] = size;
        if (f & 0x10) { const int mask = (int)v.get(7); for (int i = 0; i < 7; i++) if (mask >> i & 1) r[i] = (int)number(v); }
        if (fresh2) { const int l = (int)number(v); if (l <= 0 || l > 0x10000) throw Fail(DAMAGED); Bytes code((size_t)l); for (u8 &x : code) x = (u8)v.get(8); programs.push_back({ (uint64_t)l << 32 | (uint32_t)crc32(0, code.data(), (uInt)l), 0 }); }
        Program &p = programs[(size_t)k]; p.last = size; Lz::Filter x; if (p.sum == 0x1D0E06077DULL) { if (r[0] > 0) x = deltaOf(r[0]); } else if (p.sum == 0x35AD576887ULL) x = x86(false); else if (p.sum == 0x393CD7E57EULL) x = x86(true); else if (p.sum == 0x951C2C5DC8ULL) x = rgbOf(r[0], r[1]); else if (p.sum == 0xD8BC85E701ULL) { if (r[0] > 0) x = audioOf(r[0]); }
        if (!x) throw Fail("This rar archive uses a filter that can't be undone here. Pack it again without one."); w->filter(at, r[4], x);
    }
};

/// Reads 7z archives: LZMA, LZMA2, PPMd, BZip2, Deflate and stored.
struct Seven : Packed {
    struct Coder { uint64_t id = 0; Bytes props; int ins = 1, outs = 1; }; struct Folder { std::vector<Coder> coders; std::vector<int> bindIn, bindOut; int packs = 0, firstPack = 0; std::vector<int64_t> sizes; int files = 1; bool checked = false; uint32_t crc = 0; };
    struct Entry { int folder; int64_t skip, size; bool checked; uint32_t crc; };
    const u8 *d; const int64_t n; const u8 *h = nullptr; int64_t hn = 0, p = 0; Bytes head; int64_t packAt = 0; std::vector<int64_t> packs, sizes; std::vector<Folder> folders; std::vector<std::pair<bool, uint32_t>> crcs; std::vector<Entry> all;
    Seven(const u8 *d, int64_t n) : d(d), n(n) {
        need(0, 32); const int64_t at = (int64_t)le(d + 12, 8), z = (int64_t)le(d + 20, 8); if (z == 0) return; if (at < 0 || at > n) throw Fail(DAMAGED); h = need(32 + at, count(z)); hn = z;
        for (int i = 0; ; i++) {
            const int id = u(); if (id == 1) break; if (id != 0x17 || i > 8) throw Fail(DAMAGED); streams(); if (folders.size() != 1) throw Fail(DAMAGED);
            const Folder f = folders[0]; Bytes b; b.reserve((size_t)count(total(f))); const int64_t want = total(f); open(f, [&](const u8 *x, size_t k) { if ((int64_t)(b.size() + k) > want) k = (size_t)want - b.size(); b.insert(b.end(), x, x + k); }); if ((int64_t)b.size() != want) throw Fail(DAMAGED); head.swap(b); h = head.data(); hn = (int64_t)head.size(); p = 0;
        }
        int id = u(); if (id == 2) { while (u() != 0) p += count(num()); id = u(); } if (id == 3) { streams(); id = u(); } if (id == 4) { streams(); id = u(); } else { folders.clear(); sizes.clear(); } if (id == 5) files();
    }
    const u8 *need(int64_t at, int64_t k) const { if (at < 0 || k < 0 || at > n || k > n - at) throw Fail(DAMAGED); return d + at; }
    static int64_t count(int64_t v) { if (v < 0 || v > 1 << 28) throw Fail(DAMAGED); return v; }
    int u() { if (p < 0 || p >= hn) throw Fail(DAMAGED); return h[p++]; }
    int64_t num() { const int a = u(); int m = 128; uint64_t v = 0; for (int i = 0; i < 8; i++, m >>= 1) { if (!(a & m)) return (int64_t)(v | (uint64_t)(a & (m - 1)) << 8 * i); v |= (uint64_t)u() << 8 * i; } return (int64_t)v; }
    int64_t many() { const int64_t v = count(num()); if (v > hn) throw Fail(DAMAGED); return v; }       // (each takes a byte at least)
    uint32_t u32() { uint32_t v = 0; for (int i = 0; i < 4; i++) v |= (uint32_t)u() << 8 * i; return v; }
    std::vector<bool> bits(size_t k) { std::vector<bool> b(k); int v = 0; for (size_t i = 0; i < k; i++) { if ((i & 7) == 0) v = u(); b[i] = v << (i & 7) & 128; } return b; }
    std::vector<bool> some(size_t k) { if (u() == 0) return bits(k); return std::vector<bool>(k, true); }
    void streams() {
        packs.clear(); folders.clear(); sizes.clear(); crcs.clear(); int id = u();
        if (id == 6) { packAt = 32 + count(0) + num(); packs.resize((size_t)many()); while ((id = u()) != 0) { if (id == 9) for (int64_t &x : packs) x = num(); else if (id == 10) { for (bool b : some(packs.size())) if (b) u32(); } else throw Fail(DAMAGED); } id = u(); }
        if (id == 7) {
            if (u() != 11) throw Fail(DAMAGED); const size_t k = (size_t)many(); if (u() != 0) throw Fail(DAMAGED); int pack = 0; for (size_t i = 0; i < k; i++) { folders.push_back(folder()); folders.back().firstPack = pack; pack += folders.back().packs; }
            while ((id = u()) != 0) { if (id == 12) { for (Folder &f : folders) for (int64_t &x : f.sizes) x = num(); } else if (id == 10) { const auto b = some(k); for (size_t i = 0; i < k; i++) if (b[i]) { folders[i].checked = true; folders[i].crc = u32(); } } else throw Fail(DAMAGED); } id = u();
        }
        if (id == 8) {
            id = u(); if (id == 13) { for (Folder &f : folders) f.files = (int)count(num()); id = u(); }
            for (Folder &f : folders) { int64_t left = total(f); for (int i = 0; i < f.files; i++) { int64_t s = left; if (i < f.files - 1) { if (id != 9) throw Fail(DAMAGED); s = num(); } sizes.push_back(s); left -= s; } } if (id == 9) id = u();
            size_t unknown = 0; for (Folder &f : folders) if (f.files != 1 || !f.checked) unknown += (size_t)f.files; std::vector<std::pair<bool, uint32_t>> c(unknown);
            for (; id != 0; id = u()) if (id == 10) { const auto b = some(unknown); for (size_t i = 0; i < unknown; i++) if (b[i]) c[i] = { true, u32() }; } else throw Fail(DAMAGED);
            size_t k = 0; for (Folder &f : folders) if (f.files == 1 && f.checked) crcs.push_back({ true, f.crc }); else for (int i = 0; i < f.files; i++) crcs.push_back(c[k++]); id = u();
        } else for (Folder &f : folders) { sizes.push_back(total(f)); crcs.push_back({ f.checked, f.crc }); }
        if (id != 0) throw Fail(DAMAGED);
    }
    Folder folder() {
        Folder f; const int64_t k = many(); int in = 0, out = 0; if (k < 1 || k > 32) throw Fail(DAMAGED);
        for (int64_t i = 0; i < k; i++) { Coder c; const int a = u(); for (int j = a & 15; j > 0; j--) c.id = c.id << 8 | (uint64_t)u(); if (a & 16) { c.ins = (int)count(num()); c.outs = (int)count(num()); if (c.ins > 32 || c.outs > 32) throw Fail(DAMAGED); } if (a & 32) { c.props.resize((size_t)many()); for (u8 &x : c.props) x = (u8)u(); } in += c.ins; out += c.outs; f.coders.push_back(c); }
        if (out < 1) throw Fail(DAMAGED); f.sizes.resize((size_t)out); for (int i = 0; i < out - 1; i++) { f.bindIn.push_back((int)count(num())); f.bindOut.push_back((int)count(num())); } f.packs = in - (out - 1); if (f.packs < 1) throw Fail(DAMAGED); if (f.packs > 1) for (int i = 0; i < f.packs; i++) num(); return f;
    }
    /// The coder whose output nobody else takes gives the folder's files.
    static int last(const Folder &f) { for (int i = 0; i < (int)f.sizes.size(); i++) { bool bound = false; for (int b : f.bindOut) bound |= b == i; if (!bound) return i; } return 0; }
    static int64_t total(const Folder &f) { return f.sizes[(size_t)last(f)]; }
    void files() {
        const size_t k = (size_t)many(); std::vector<std::string> named(k); std::vector<bool> empty(k);
        for (int id; (id = u()) != 0; ) {
            const int64_t next = count(num()) + p; if (id == 14) empty = bits(k);
            else if (id == 17) { if (u() != 0) throw Fail(DAMAGED); for (std::string &s : named) { uint32_t high = 0; for (int c; c = u(), (c |= u() << 8) != 0; ) { uint32_t x = (uint32_t)c; if (x >= 0xD800 && x < 0xDC00) { high = x; continue; } if (x >= 0xDC00 && x < 0xE000 && high) x = 0x10000 + ((high - 0xD800) << 10) + (x - 0xDC00); high = 0; if (x < 0x80) s += (char)x; else if (x < 0x800) { s += (char)(0xC0 | x >> 6); s += (char)(0x80 | (x & 63)); } else if (x < 0x10000) { s += (char)(0xE0 | x >> 12); s += (char)(0x80 | (x >> 6 & 63)); s += (char)(0x80 | (x & 63)); } else { s += (char)(0xF0 | x >> 18); s += (char)(0x80 | (x >> 12 & 63)); s += (char)(0x80 | (x >> 6 & 63)); s += (char)(0x80 | (x & 63)); } } } }
            p = next;
        }
        size_t j = 0; int fo = 0, in = 0; int64_t skip = 0;
        for (size_t i = 0; i < k; i++) { if (empty[i]) continue; while (fo < (int)folders.size() && in >= folders[(size_t)fo].files) { fo++; in = 0; skip = 0; } if (fo >= (int)folders.size() || j >= sizes.size() || sizes[j] < 0) throw Fail(DAMAGED); all.push_back({ fo, skip, sizes[j], crcs[j].first, crcs[j].second }); names.push_back(named[i]); skip += sizes[j]; in++; j++; }
    }
    bool plain(size_t item, notes::Unpack &u, uint32_t *crc, bool *checked) const override {
        const Entry &e = all[item]; const Folder &f = folders[(size_t)e.folder]; if (f.coders.size() != 1 || f.sizes.size() != 1 || f.packs != 1 || f.firstPack >= (int)packs.size()) return false; const Coder &c = f.coders[0]; const Bytes &q = c.props; const bool two = c.id == 0x21 && q.size() == 1 && (q[0] & 63) <= 40; if (!two && (c.id != 0x030101 || q.size() < 5)) return false;
        int64_t at = packAt; for (int i = 0; i < f.firstPack; i++) at += packs[(size_t)i]; need(at, packs[(size_t)f.firstPack]); const int d = q[0] & 63; u.kind = two ? notes::Unpack::LZMA2 : notes::Unpack::LZMA; u.at = at; u.to = at + packs[(size_t)f.firstPack]; u.props = q[0]; u.dict = !two ? (int64_t)le(&q[1], 4) : d == 40 ? 0xFFFFFFFFLL : (int64_t)(2 | (d & 1)) << (d / 2 + 11); u.size = f.sizes[0]; u.skip = e.skip; u.want = e.size; *crc = e.crc; *checked = e.checked; return true;
    }
    struct Enough {};
    void write(size_t item, const Out &o, uint32_t *crc, bool *checked) override {
        const Entry &e = all[item]; *crc = e.crc; *checked = e.checked; int64_t at = 0; const int64_t from = e.skip, to = e.skip + e.size; if (e.size == 0) return;
        try { open(folders[(size_t)e.folder], [&](const u8 *x, size_t k) { const int64_t a = std::max(from, at), z = std::min(to, at + (int64_t)k); if (z > a) o(x + (a - at), (size_t)(z - a)); at += (int64_t)k; if (at >= to) throw Enough(); }); } catch (const Enough &) { return; }
        throw Fail(DAMAGED);
    }
    void open(const Folder &f, const Out &o) const { coder(f, last(f), 0, o); }
    /// What goes into coder k: a part of the archive, or what another one makes, unpacked into b.
    std::pair<const u8 *, int64_t> input(const Folder &f, int k, int depth, Bytes &b) const {
        for (size_t i = 0; i < f.bindIn.size(); i++) if (f.bindIn[i] == k) { const int from = f.bindOut[i]; coder(f, from, depth + 1, [&](const u8 *x, size_t m) { if (b.size() + m > 1u << 29) throw Fail(ROOM); b.insert(b.end(), x, x + m); }); return { b.data(), (int64_t)b.size() }; }
        int64_t at = packAt; if (f.firstPack >= (int)packs.size()) throw Fail(DAMAGED); for (int i = 0; i < f.firstPack; i++) at += packs[(size_t)i]; return { need(at, packs[(size_t)f.firstPack]), packs[(size_t)f.firstPack] };
    }
    void coder(const Folder &f, int k, int depth, const Out &o) const {
        if (depth > 32 || k < 0 || k >= (int)f.coders.size()) throw Fail(DAMAGED); const Coder &c = f.coders[(size_t)k]; const uint64_t id = c.id; const Bytes &q = c.props; if (id == 0x06F10701) throw Fail(LOCKED);
        for (const Coder &x : f.coders) if (x.ins != 1 || x.outs != 1) throw Fail("This 7z archive uses a filter for programs (BCJ2) that can't be undone here."); const int64_t size = f.sizes[(size_t)k]; if (size < 0) throw Fail(DAMAGED);
        if (id == 3 || id == 4 || id == 0x03030103) {       // (the filters pass on what comes)
            const auto on = [&](const Out &to) { for (size_t i = 0; i < f.bindIn.size(); i++) if (f.bindIn[i] == k) { coder(f, f.bindOut[i], depth + 1, to); return; } Bytes b; const auto in = input(f, k, depth, b); to(in.first, (size_t)in.second); };
            if (id == 3) { const size_t far = q.empty() ? 1 : (size_t)q[0] + 1; u8 was[256] = {}; size_t at = 0; Bytes b; on([&](const u8 *x, size_t m) { b.assign(x, x + m); for (u8 &y : b) { y = (u8)(y + was[at]); was[at] = y; if (++at == far) at = 0; } o(b.data(), m); }); return; }
            X86 u; Bytes b; on([&](const u8 *x, size_t m) { b.insert(b.end(), x, x + m); const size_t done = u.run(b.data(), b.size()); if (done) { o(b.data(), done); b.erase(b.begin(), b.begin() + (int64_t)done); } }); if (!b.empty()) o(b.data(), b.size()); return;
        }
        Bytes b; const auto in = input(f, k, depth, b);
        if (id == 0) { for (int64_t i = 0; i < in.second; i += 1 << 20) o(in.first + i, (size_t)std::min<int64_t>(1 << 20, in.second - i)); }
        else if (id == 0x21 && q.size() == 1) { const int x = q[0] & 63; if (x > 40) throw Fail(DAMAGED); lzma2(in.first, in.second, dict(x == 40 ? 0xFFFFFFFFLL : (int64_t)(2 | (x & 1)) << (x / 2 + 11), size), o); }
        else if (id == 0x030101 && q.size() >= 5) lzma(in.first, in.second, q[0], dict((int64_t)le(&q[1], 4), size), size, o);
        else if (id == 0x030401 && q.size() >= 5) { const u8 *x = in.first, *z = x + in.second; int64_t past = 0; Ppmd m((int)std::min<uint64_t>(INT_MAX, le(&q[1], 4)), q[0], [&]() -> int { if (x < z) return *x++; if (++past > 64) throw Fail(DAMAGED); return 0; }, false); Bytes y(1 << 16); size_t at = 0; for (int64_t i = 0; i < size; i++) { const int v = m.next(); if (v < 0) throw Fail(DAMAGED); y[at++] = (u8)v; if (at == y.size()) { o(y.data(), at); at = 0; } } if (at) o(y.data(), at); }
        else if (id == 0x040202) bunzip(Bits(in.first, in.second), o); else if (id == 0x040108) inflateTo(in.first, in.second, -15, o); else throw Fail("This 7z archive is packed in a way that can't be read here. Pack it again with LZMA2.");
    }
    /// (no farther back than there is anything)
    static size_t dict(int64_t x, int64_t size) { const int64_t v = std::max<int64_t>(4096, std::min(x, size + 4096)); if (v > 1LL << 30) throw Fail(ROOM); return (size_t)v; }
    /// The filter for programs (after Igor Pavlov's x86.c, public domain).
    struct X86 {
        uint32_t ip = 0, mask = 0; static bool edge(u8 b) { return b == 0 || b == 0xFF; }
        /// Gives how many bytes are finished; the rest comes again with what follows.
        size_t run(u8 *b, size_t n) {
            static const bool OK[8] = { true, true, true, false, true, false, false, false }; static const int NUM[8] = { 0, 1, 2, 2, 3, 3, 3, 3 }; size_t at = 0; int64_t was = -1; if (n < 5) return 0; const size_t end = n - 4;
            for (; at < end; at++) {
                if ((b[at] & 0xFE) != 0xE8) continue;
                was = (int64_t)at - was; if (was & ~3LL) mask = 0; else { mask = mask << (was - 1) & 7; if (mask != 0 && (!OK[mask] || edge(b[at + 4 - (size_t)NUM[mask]]))) { was = (int64_t)at; mask = mask << 1 | 1; continue; } }
                was = (int64_t)at;
                if (edge(b[at + 4])) {
                    uint32_t src = (uint32_t)le(b + at + 1, 4), to; while (true) { to = src - (ip + (uint32_t)at + 5); if (mask == 0) break; const int i = NUM[mask] * 8; if (!edge((u8)(to >> (24 - i)))) break; src = to ^ ((1u << (32 - i)) - 1); }
                    to &= 0x1FFFFFF; to |= 0u - (to & 0x1000000); put32(b + at + 1, (int)to); at += 4;
                } else mask = mask << 1 | 1;
            }
            was = (int64_t)at - was; mask = was & ~3LL ? 0 : mask << (was - 1); ip += (uint32_t)at; return at;
        }
    };
};
}
std::unique_ptr<Packed> openPacked(const u8 *d, int64_t n) { if (n >= 32 && !memcmp(d, "7z\xBC\xAF\x27\x1C", 6)) return std::unique_ptr<Packed>(new Seven(d, n)); return std::unique_ptr<Packed>(new Rar(d, n)); }
void unbz2(const u8 *d, int64_t n, const std::function<void(const u8 *, size_t)> &out) { bunzip(Bits(d, n), out); }
