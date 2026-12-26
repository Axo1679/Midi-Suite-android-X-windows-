#include "Unpack.h"
#include <unistd.h>
#include <zlib.h>

static const char *DAMAGED = "This archive is damaged.";
static uint32_t le32(const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t le16(const u8 *p) { return p[0] | p[1] << 8; }
static uint64_t le64(const u8 *p) { return le32(p) | (uint64_t)le32(p + 4) << 32; }

// ------------------------------------------------------------------ LZMA (after Igor Pavlov's specification, public domain)

namespace {
typedef std::function<void(const u8 *, size_t)> Out;
struct Lzma {
    // the dictionary: a ring, written out as it fills
    std::vector<u8> dic; size_t pos = 0, sent = 0; uint64_t have = 0; const Out &out;
    // the range decoder
    const u8 *in = nullptr, *end = nullptr; uint32_t range = 0, code = 0;
    int lc = 0, lp = 0, pb = 0, state = 0; uint32_t rep[4];
    typedef uint16_t P;
    std::vector<P> lit; P isMatch[12][16], isRep[12], isRep0[12], isRep1[12], isRep2[12], isRep0Long[12][16], slot[4][64], special[115], align[16];
    struct Len { P choice, choice2, low[16][8], mid[16][8], high[256]; } len, repLen;
    Lzma(size_t dict, const Out &o) : dic(std::max<size_t>(dict, 4096) + 32), out(o) {}
    static void half(P *p, size_t n) { for (size_t i = 0; i < n; i++) p[i] = 1024; }
    void reset() {
        lit.assign((size_t)0x300 << (lc + lp), 1024); state = 0; memset(rep, 0, sizeof rep);
        half(&isMatch[0][0], 192); half(isRep, 12); half(isRep0, 12); half(isRep1, 12); half(isRep2, 12); half(&isRep0Long[0][0], 192); half(&slot[0][0], 256); half(special, 115); half(align, 16);
        half(&len.choice, sizeof(Len) / 2); half(&repLen.choice, sizeof(Len) / 2);
    }
    void flush() { if (pos > sent) out(dic.data() + sent, pos - sent); if (pos == dic.size()) pos = 0; sent = pos; }
    void put(u8 b) { dic[pos++] = b; have++; if (pos == dic.size()) flush(); }
    u8 back(uint32_t d) const { return dic[pos > d ? pos - d - 1 : pos + dic.size() - d - 1]; }
    void start(const u8 *a, const u8 *z) { in = a; end = z; if (z - a < 5 || *in++ != 0) throw Fail(DAMAGED); range = 0xFFFFFFFF; code = 0; for (int i = 0; i < 4; i++) code = code << 8 | *in++; }
    inline void norm() { if (range < 1u << 24) { if (in >= end) throw Fail(DAMAGED); range <<= 8; code = code << 8 | *in++; } }
    inline int bit(P &p) { norm(); uint32_t b = (range >> 11) * p; if (code < b) { range = b; p += (2048 - p) >> 5; return 0; } range -= b; code -= b; p -= p >> 5; return 1; }
    int tree(P *p, int bits) { int m = 1; for (int i = 0; i < bits; i++) m = m << 1 | bit(p[m]); return m - (1 << bits); }
    int reverse(P *p, int bits) { int m = 1, s = 0; for (int i = 0; i < bits; i++) { int b = bit(p[m]); m = m << 1 | b; s |= b << i; } return s; }
    uint32_t direct(int n) { uint32_t r = 0; while (n--) { norm(); range >>= 1; code -= range; uint32_t t = 0 - (code >> 31); code += range & t; r = (r << 1) + (t + 1); } return r; }
    int length(Len &l, int ps) { if (!bit(l.choice)) return tree(l.low[ps], 3); if (!bit(l.choice2)) return 8 + tree(l.mid[ps], 3); return 16 + tree(l.high, 8); }
    /// Until left bytes are out.
    void run(uint64_t left, bool last = false) {
        while (left > 0) {
            const int ps = (int)have & ((1 << pb) - 1);
            if (!bit(isMatch[state][ps])) {
                P *p = &lit[(size_t)0x300 * ((((uint32_t)have & ((1u << lp) - 1)) << lc) + (have ? back(0) >> (8 - lc) : 0))]; int m = 1;
                if (state >= 7) { int o = back(rep[0]); while (m < 256) { int b = o >> 7 & 1; o <<= 1; int k = bit(p[((1 + b) << 8) + m]); m = m << 1 | k; if (k != b) break; } }
                while (m < 256) m = m << 1 | bit(p[m]);
                put((u8)m); left--; state = state < 4 ? 0 : state < 10 ? state - 3 : state - 6;
                continue;
            }
            int n;
            if (bit(isRep[state])) {
                if (have == 0) throw Fail(DAMAGED);
                if (!bit(isRep0[state])) { if (!bit(isRep0Long[state][ps])) { state = state < 7 ? 9 : 11; if (rep[0] >= have) throw Fail(DAMAGED); put(back(rep[0])); left--; continue; } }
                else { uint32_t d; if (!bit(isRep1[state])) d = rep[1]; else { if (!bit(isRep2[state])) d = rep[2]; else { d = rep[3]; rep[3] = rep[2]; } rep[2] = rep[1]; } rep[1] = rep[0]; rep[0] = d; }
                n = length(repLen, ps); state = state < 7 ? 8 : 11;
            } else {
                rep[3] = rep[2]; rep[2] = rep[1]; rep[1] = rep[0];
                n = length(len, ps); state = state < 7 ? 7 : 10;
                int s = tree(slot[std::min(n, 3)], 6);
                if (s < 4) rep[0] = s;
                else { int k = (s >> 1) - 1; uint32_t d = (2 | (s & 1)) << k; if (s < 14) d += reverse(special + d - s, k); else { d += direct(k - 4) << 4; d += reverse(align, 4); } rep[0] = d; }
                if (rep[0] == 0xFFFFFFFF) throw Fail(DAMAGED);
            }
            n += 2;
            if (rep[0] >= have || rep[0] >= dic.size() || (uint64_t)n > left) throw Fail(DAMAGED);
            left -= n; const size_t d = (size_t)rep[0] + 1;
            if (pos >= d && pos + n < dic.size()) { u8 *o = dic.data() + pos; const u8 *a = o - d; pos += n; have += n; if (d >= 16 && dic.size() - pos >= 16) { for (int i = 0; i < n; i += 16) memcpy(o + i, a + i, 16); } else for (int i = 0; i < n; i++) o[i] = a[i]; }
            else for (; n > 0; n--) put(back(rep[0]));
        }
        if (!last) norm();
    }
};
}
static uint64_t vli(const u8 *&p, const u8 *end) { uint64_t v = 0; for (int i = 0; i < 9; i++) { if (p >= end) throw Fail(DAMAGED); u8 c = *p++; v |= (uint64_t)(c & 127) << 7 * i; if (c < 128) return v; } throw Fail(DAMAGED); }

/// LZMA2's pieces from p to their end mark; gives where that ends.
static const u8 *chunks(const u8 *p, const u8 *end, size_t dict, const Out &o) {
    Lzma z(dict, o); bool props = false;
    while (true) {
        if (p >= end) throw Fail(DAMAGED);
        const int c = *p++;
        if (c == 0) break;
        if (c < 0x80) {         // stored
            if (c > 2 || end - p < 2) throw Fail(DAMAGED);
            int k = (p[0] << 8 | p[1]) + 1; p += 2; if (end - p < k) throw Fail(DAMAGED);
            if (c == 1) z.have = 0;
            while (k--) z.put(*p++);
            continue;
        }
        if (end - p < 5) throw Fail(DAMAGED);
        const uint32_t un = ((c & 31) << 16 | p[0] << 8 | p[1]) + 1, pk = (p[2] << 8 | p[3]) + 1; p += 4; const int r = c >> 5 & 3;
        if (r == 3) z.have = 0;
        if (r >= 2) { int q = *p++; if (q >= 225) throw Fail(DAMAGED); z.lc = q % 9; q /= 9; z.lp = q % 5; z.pb = q / 5; props = true; }
        if (!props || end - p < (int64_t)pk) throw Fail(DAMAGED);
        if (r >= 1) z.reset();
        z.start(p, p + pk); z.run(un); p += pk;
    }
    z.flush(); return p;
}
void lzma2(const u8 *d, int64_t n, size_t dict, const Out &out) { chunks(d, d + n, dict, out); }
void lzma(const u8 *d, int64_t n, int q, size_t dict, int64_t size, const Out &out) {
    if (q >= 225 || size < 0) throw Fail(DAMAGED);
    Lzma z(dict, out); z.lc = q % 9; q /= 9; z.lp = q % 5; z.pb = q / 5; z.reset(); z.start(d, d + n); if (size > 0) z.run((uint64_t)size, true); z.flush();
}

/// One block, from p on; its unpacked bytes go to out. kind: the stream's kind of checksum. Returns where the next begins.
static const u8 *block(const u8 *p, const u8 *end, int kind, const Out &out) {
    static const int SUM[16] = { 0, 4, 4, 4, 8, 8, 8, 16, 16, 16, 32, 32, 32, 64, 64, 64 }; const int sum = SUM[kind];
    const u8 *start = p; const int hs = (*p + 1) * 4; if (end - p < hs) throw Fail(DAMAGED);
    const u8 *h = p + 1, *he = p + hs - 4; const int flags = *h++;
    if (crc32(0, p, (uInt)(hs - 4)) != le32(he)) throw Fail(DAMAGED);
    if (flags & 0x40) vli(h, he);
    if (flags & 0x80) vli(h, he);
    if ((flags & 3) != 0) throw Fail("This .xz file uses a filter that can't be undone here.");
    uint64_t id = vli(h, he), size = vli(h, he); if (id != 0x21 || size != 1 || h >= he) throw Fail(DAMAGED);
    const int b = *h & 63; if (b > 40) throw Fail(DAMAGED);
    uint64_t dict = b == 40 ? 0xFFFFFFFFull : (uint64_t)(2 | (b & 1)) << (b / 2 + 11);
    if (dict > 1ull << 30) throw Fail("This archive needs more memory than there is.");
    p += hs;
    uint32_t crc = 0; Out o = [&](const u8 *x, size_t k) { if (kind == 1) crc = (uint32_t)crc32(crc, x, (uInt)k); out(x, k); };
    p = chunks(p, end, (size_t)dict, o);
    while ((p - start) & 3) { if (p >= end || *p++) throw Fail(DAMAGED); }
    if (end - p < sum) throw Fail(DAMAGED);
    if (kind == 1 && le32(p) != crc) throw Fail(DAMAGED);
    return p + sum;
}
void unxz(const u8 *d, int64_t n, const Out &out) {
    const u8 *p = d, *end = d + n;
    while (p < end) {           // (streams one after another)
        if (end - p < 12 || memcmp(p, "\xFD" "7zXZ", 6) != 0) throw Fail(DAMAGED);
        const int kind = p[7] & 15; p += 12; uint64_t records = 0;
        while (true) { if (p >= end) throw Fail(DAMAGED); if (*p == 0) break; p = block(p, end, kind, out); records++; }
        const u8 *index = p++; if (vli(p, end) != records) throw Fail(DAMAGED);
        for (uint64_t i = 0; i < records; i++) { vli(p, end); vli(p, end); }
        while ((p - index) & 3) p++;
        p += 4 + 12; if (p > end) throw Fail(DAMAGED);
        while (end - p >= 4 && le32(p) == 0) p += 4;
    }
}
struct Piece { const u8 *at; uint64_t size, to; int kind; };
/// The blocks of an .xz file whose streams all say where theirs are; none where that can't be relied on.
static std::vector<Piece> pieces(const u8 *d, int64_t n) {
    std::vector<Piece> all; const u8 *end = d + n;
    try {
        while (end > d) {        // (from the last stream back)
            while (end - d >= 4 && le32(end - 4) == 0) end -= 4;
            if (end - d < 32 || end[-2] != 'Y' || end[-1] != 'Z') return {};
            const int64_t is = ((int64_t)le32(end - 8) + 1) * 4; const u8 *ix = end - 12 - is; if (ix < d + 12 || *ix != 0) return {};
            const u8 *p = ix + 1; const uint64_t many = vli(p, end - 12); if (many > (uint64_t)is) return {}; std::vector<Piece> mine; int64_t back = 0;
            for (uint64_t i = 0; i < many; i++) { const uint64_t a = vli(p, end - 12), b = vli(p, end - 12); if (a > (uint64_t)n) return {}; mine.push_back({ nullptr, b, 0, 0 }); mine.back().to = back; back += (int64_t)((a + 3) & ~3ull); }
            const u8 *s = ix - back; if (back > n || s - 12 < d || memcmp(s - 12, "\xFD" "7zXZ", 6) != 0) return {};
            for (Piece &x : mine) { x.at = s + x.to; x.kind = s[-5] & 15; }
            all.insert(all.begin(), mine.begin(), mine.end()); end = s - 12;
        }
    } catch (const Fail &) { return {}; }
    uint64_t to = 0; for (Piece &x : all) { x.to = to; to += x.size; if (to > 1ull << 46) return {}; } return all;
}
/// The same into a file, the blocks side by side. False: it is one block, or can't be done so.
static bool unxz(const u8 *d, int64_t n, int fd, const std::function<bool(int64_t)> &at) {
    const std::vector<Piece> all = pieces(d, n); if (all.size() < 2) return false;
    Crew crew(std::max(1, std::min(8, (int)std::thread::hardware_concurrency()))); std::atomic<int64_t> done{0}; std::atomic<bool> stop{false}; std::exception_ptr bad; std::mutex m; const auto me = std::this_thread::get_id();
    crew.run((int)all.size(), [&](int i) {
        if (stop) return;
        try {
            const Piece &x = all[(size_t)i]; uint64_t have = 0;
            block(x.at, d + n, x.kind, [&](const u8 *b, size_t k) {
                if (stop) throw Cancelled();
                if (have + k > x.size) throw Fail(DAMAGED);
                for (size_t w = 0; w < k; ) { const ssize_t r = pwrite(fd, b + w, k - w, (off_t)(x.to + have + w)); if (r <= 0) throw Fail("Not enough free storage to unpack this song."); w += (size_t)r; }
                have += k; done += (int64_t)k; if (std::this_thread::get_id() == me && !at(done)) throw Cancelled();
            });
            if (have != x.size) throw Fail(DAMAGED);
        } catch (...) { std::lock_guard<std::mutex> l(m); if (!bad) bad = std::current_exception(); stop = true; }
    });
    if (bad) std::rethrow_exception(bad);
    return true;
}

// ------------------------------------------------------------------ gz and zip (with the system's zlib)

void inflateTo(const u8 *d, int64_t n, int bits, const Out &out) {
    z_stream z; memset(&z, 0, sizeof z); if (inflateInit2(&z, bits) != Z_OK) throw Fail(DAMAGED);
    std::vector<u8> b(1 << 18); int r = Z_OK; int64_t at = 0; bool any = false;
    try {
        while (true) {
            if (z.avail_in == 0 && at < n) { uInt k = (uInt)std::min<int64_t>(n - at, 1 << 28); z.next_in = (Bytef *)(d + at); z.avail_in = k; at += k; }
            z.next_out = b.data(); z.avail_out = (uInt)b.size();
            r = inflate(&z, Z_NO_FLUSH);
            if (r != Z_OK && r != Z_STREAM_END && r != Z_BUF_ERROR) throw Fail(DAMAGED);
            size_t k = b.size() - z.avail_out; if (k) { out(b.data(), k); any = true; }
            if (r == Z_STREAM_END) {     // (.gz: more may follow)
                const u8 *q = z.next_in; int64_t left = d + n - q;
                if (bits < 16 || left < 18 || q[0] != 0x1F || q[1] != 0x8B) break;
                inflateReset(&z); continue;
            }
            if (k == 0 && z.avail_in == 0 && at >= n) throw Fail(DAMAGED);
        }
    } catch (...) { inflateEnd(&z); throw; }
    inflateEnd(&z); (void)any;
}
static std::vector<std::string> split(const std::string &n) { std::vector<std::string> r; size_t a = 0; for (size_t i; (i = n.find('.', a)) != std::string::npos; a = i + 1) r.push_back(n.substr(a, i - a)); r.push_back(n.substr(a)); return r; }
static bool isSong(const std::string &name) { auto p = split(lower(baseName(name))); for (size_t i = 1; i < p.size(); i++) if (p[i] == "mid" || p[i] == "midi" || p[i] == "kar") return true; return false; }
static bool isPacked(const std::string &name) { auto p = split(lower(baseName(name))); return p.size() > 1 && (p.back() == "xz" || p.back() == "gz" || p.back() == "zip" || p.back() == "7z" || p.back() == "rar" || p.back() == "bz2"); }

/// The songs in it; without any, the archives in it; without those, its only file. Which one is wanted.
static size_t pickSong(const std::vector<std::string> &names, const Told &t) {
    std::vector<size_t> l; const auto shown = [&](size_t i) { return baseName(names[i]).compare(0, 2, "._") != 0; };
    for (size_t i = 0; i < names.size(); i++) if (shown(i) && isSong(names[i])) l.push_back(i);
    if (l.empty()) for (size_t i = 0; i < names.size(); i++) if (shown(i) && isPacked(names[i])) l.push_back(i);
    if (l.empty() && names.size() == 1) l.push_back(0);
    if (l.empty()) throw Fail("There is no MIDI file in this archive.");
    std::sort(l.begin(), l.end(), [&](size_t a, size_t b) { return lower(names[a]) < lower(names[b]); }); if (l.size() == 1) return l[0];
    std::vector<std::string> n; for (size_t i : l) n.push_back(names[i]); const int k = t.choose ? t.choose(n) : 0; if (k < 0 || k >= (int)l.size()) throw Cancelled(); return l[(size_t)k];
}
static std::string unzip(const u8 *d, int64_t n, const Told &t, const Out &out, uint32_t *want) {
    struct E { std::string name; uint64_t at, packed; uint32_t crc; int method; bool locked; }; std::vector<E> all;
    int64_t e = n - 22; const int64_t low = std::max<int64_t>(0, n - 66000);
    while (e >= low && le32(d + e) != 0x06054B50) e--;
    if (e < low) throw Fail(DAMAGED);
    uint64_t count = le16(d + e + 10), size = le32(d + e + 12), at = le32(d + e + 16); int64_t move = e - (int64_t)at - (int64_t)size;
    if (e >= 20 && le32(d + e - 20) == 0x07064B50) { uint64_t q = le64(d + e - 12); if (q > (uint64_t)n - 56 || le32(d + q) != 0x06064B50) throw Fail(DAMAGED); count = le64(d + q + 32); at = le64(d + q + 48); move = 0; }
    if (move < 0) throw Fail(DAMAGED);
    for (int64_t p = (int64_t)at + move; count > 0; count--) {
        if (p < 0 || p + 46 > n || le32(d + p) != 0x02014B50) throw Fail(DAMAGED);
        const int fl = le16(d + p + 8), l = le16(d + p + 28), x = le16(d + p + 30); if (p + 46 + l + x > n) throw Fail(DAMAGED);
        E i; i.locked = fl & 1; i.method = le16(d + p + 10); i.crc = le32(d + p + 16); i.packed = le32(d + p + 20); i.at = le32(d + p + 42); i.name.assign((const char *)d + p + 46, l); uint32_t un = le32(d + p + 24);
        for (int64_t q = p + 46 + l, z = q + x; q + 4 <= z; ) { int id = le16(d + q), m = le16(d + q + 2); q += 4; if (id == 1) { int64_t r = q; if (un == 0xFFFFFFFF) r += 8; if (i.packed == 0xFFFFFFFF && r + 8 <= z) { i.packed = le64(d + r); r += 8; } if (i.at == 0xFFFFFFFF && r + 8 <= z) i.at = le64(d + r); } q += m; }
        i.at += move; p += 46 + l + x + le16(d + p + 32);
        if (!i.name.empty() && i.name.back() != '/' && baseName(i.name).compare(0, 2, "._") != 0) all.push_back(i);
    }
    std::vector<E> l; for (auto &i : all) if (isSong(i.name)) l.push_back(i);
    if (l.empty()) for (auto &i : all) if (isPacked(i.name)) l.push_back(i);
    if (l.empty() && all.size() == 1) l = all;
    if (l.empty()) throw Fail("There is no MIDI file in this archive.");
    std::sort(l.begin(), l.end(), [](const E &a, const E &b) { return lower(a.name) < lower(b.name); });
    int k = 0; if (l.size() > 1) { std::vector<std::string> names; for (auto &i : l) names.push_back(i.name); k = t.choose ? t.choose(names) : 0; if (k < 0 || k >= (int)l.size()) throw Cancelled(); }
    const E &i = l[k]; if (i.locked) throw Fail("This archive is locked with a password. Unpack it first.");
    if (i.at + 30 > (uint64_t)n || le32(d + i.at) != 0x04034B50) throw Fail(DAMAGED);
    uint64_t from = i.at + 30 + le16(d + i.at + 26) + le16(d + i.at + 28); if (from > (uint64_t)n || i.packed > n - from) throw Fail(DAMAGED);
    if (i.method == 0) out(d + from, i.packed); else if (i.method == 8) inflateTo(d + from, i.packed, -15, out); else if (i.method == 95) unxz(d + from, i.packed, out); else if (i.method == 12) unbz2(d + from, (int64_t)i.packed, out);
    else throw Fail("This zip is packed in a way that can't be read here. Pack it again as an ordinary zip.");
    *want = i.crc; return baseName(i.name);
}

const char *const Loading::NAMES[STAGES] = { "Reading file", "Counting events", "Merging ticks", "Building event stream", "Pairing notes", "Finalising" };
Found unpackSong(const std::string &path, const std::string &tmp, const Told &t) {
    Found f; f.file = std::make_shared<File>(path); f.name = baseName(path); static std::atomic<int> number{0};
    for (int depth = 0; ; depth++) {
        u8 head[32] = {}; const u8 *d = head; const int64_t n = f.file->size; f.file->read(0, head, sizeof head);
        int k = n >= 12 && !memcmp(d, "\xFD" "7zXZ", 6) ? 1 : n >= 18 && d[0] == 0x1F && d[1] == 0x8B ? 2 : n >= 22 && d[0] == 'P' && d[1] == 'K' && (d[2] == 3 || d[2] == 5) ? 3 : n >= 20 && (!memcmp(d, "Rar!\x1A\x07", 6) || !memcmp(d, "7z\xBC\xAF\x27\x1C", 6)) ? 4 : n >= 14 && !memcmp(d, "BZh", 3) && d[4] == 0x31 && d[5] == 0x41 ? 5 : 0;
        if (!k) return f;
        if (depth == 100) throw Fail("This file is packed more than 100 times.");
        if (t.at && !t.at("Unpacking", 0)) throw Cancelled();
        Mapped whole(*f.file); d = whole.data;
        std::string to = tmp + "/song" + std::to_string(getpid()) + "-" + std::to_string(++number); FILE *o = fopen(to.c_str(), "wb"); if (!o) throw Fail("There is no room to unpack this song.");
        int64_t done = 0, look = 1 << 24; uint32_t crc = 0, want = 0; bool zip = k == 3 || k == 4;
        Out out = [&](const u8 *x, size_t c) {
            if (fwrite(x, 1, c, o) != c) throw Fail("Not enough free storage to unpack this song.");
            if (zip) for (size_t i = 0; i < c; i += 1 << 30) crc = (uint32_t)crc32(crc, x + i, (uInt)std::min<size_t>(c - i, 1 << 30));
            if ((done += c) >= look) { look = done + (1 << 24); if (t.how) t.how->unpacked = done; if (t.at && !t.at("Unpacking (" + std::to_string(done >> 20) + " MB)", 0)) throw Cancelled(); }
        };
        try {
            if (k == 1) { if (!unxz(d, n, fileno(o), [&](int64_t a) { if (a < look) return true; look = a + (1 << 24); if (t.how) t.how->unpacked = a; return !t.at || t.at("Unpacking (" + std::to_string(a >> 20) + " MB)", 0); })) unxz(d, n, out); } else if (k == 2) inflateTo(d, n, 31, out); else if (k == 5) unbz2(d, n, out);
            else if (k == 4) { const auto a = openPacked(d, n); const size_t i = pickSong(a->names, t); bool checked = false; a->write(i, out, &want, &checked); if (checked && crc != want) throw Fail(DAMAGED); f.name = baseName(a->names[i]); }
            else { f.name = unzip(d, n, t, out, &want); if (crc != want) throw Fail(DAMAGED); }
            if (fclose(o) != 0) { o = nullptr; throw Fail("Not enough free storage to unpack this song."); }
            o = nullptr;
            if (k != 3 && k != 4 && isPacked(f.name)) f.name = f.name.substr(0, f.name.find_last_of('.'));
            f.file = std::make_shared<File>(to); unlink(to.c_str());      // (gone once it is let go)
        } catch (...) { if (o) fclose(o); unlink(to.c_str()); throw; }
    }
}
