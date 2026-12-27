#include "Unpack.h"
#include "Lzma.h"
#include <unistd.h>
#include <zlib.h>

static const char *DAMAGED = "This archive is damaged.";
static uint32_t le32(const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t le16(const u8 *p) { return p[0] | p[1] << 8; }
static uint64_t le64(const u8 *p) { return le32(p) | (uint64_t)le32(p + 4) << 32; }

typedef std::function<void(const u8 *, size_t)> Out;
static const char *const ROOM = "Not enough free storage to unpack this song.";

// ------------------------------------------------------------------ xz, LZMA and LZMA2 (Lzma.h)

static void check(const notes::Unpack &u) {
    typedef notes::Unpack U; switch (u.error) { case U::FINE: return; case U::DAMAGED: throw Fail(DAMAGED); case U::MEMORY: throw Fail("This archive needs more memory than there is."); case U::NO_ROOM: throw Fail(ROOM); case U::STOPPED: throw Cancelled(); default: throw Fail("This .xz file uses a filter that can't be undone here."); }
}
/// What is in memory, to a function.
static void through(notes::Unpack &u, const u8 *d, int64_t n, const Out &out) { u.whole = d; u.to = n; u.with = (void *)&out; u.sink = [](void *w, const u8 *p, int64_t k) { (*(const Out *)w)(p, (size_t)k); }; if (u.open()) { u.work(); u.finish(); } check(u); }
void unxz(const u8 *d, int64_t n, const Out &out) { notes::Unpack u; through(u, d, n, out); }
void lzma2(const u8 *d, int64_t n, size_t dict, const Out &out) { notes::Unpack u; u.kind = notes::Unpack::LZMA2; u.dict = (int64_t)dict; through(u, d, n, out); }
void lzma(const u8 *d, int64_t n, int q, size_t dict, int64_t size, const Out &out) { notes::Unpack u; u.kind = notes::Unpack::LZMA; u.props = q; u.dict = (int64_t)dict; u.size = size; through(u, d, n, out); }
/// From one file into another, by all cores at once where that can be.
static void together(notes::Unpack &u, const std::string &folder, const Told &t) {
    u.folder = folder.c_str(); u.cores = std::max(1, std::min(8, (int)std::thread::hardware_concurrency())); if (!u.open()) { check(u); return; } if (t.how) t.how->unpackAll = u.total;
    std::vector<std::thread> l; std::mutex m; std::condition_variable ready; int busy = u.threads(); for (int i = busy; i > 0; i--) l.emplace_back([&] { u.work(); std::lock_guard<std::mutex> k(m); if (--busy == 0) ready.notify_one(); });
    for (bool over = false; !over; ) { { std::unique_lock<std::mutex> k(m); over = ready.wait_for(k, std::chrono::milliseconds(30), [&] { return busy == 0; }); } const int64_t done = notes::get(u.done); if (t.how) t.how->unpacked = done; if (t.at && !t.at("Unpacking (" + std::to_string(done >> 20) + (u.total > 0 ? " of " + std::to_string(u.total >> 20) : std::string()) + " MB)", 0)) notes::put(u.stop, true); }
    for (auto &x : l) x.join(); u.finish(); check(u); if (t.how) t.how->unpacked = u.done;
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
static bool isPacked(const std::string &name) { auto p = split(lower(baseName(name))); return p.size() > 1 && (p.back() == "xz" || p.back() == "gz" || p.back() == "zip" || p.back() == "7z" || p.back() == "rar" || p.back() == "bz2" || p.back() == "lzma"); }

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
    struct E { std::string name; uint64_t at, packed, size; uint32_t crc; int method; bool locked; }; std::vector<E> all;
    int64_t e = n - 22; const int64_t low = std::max<int64_t>(0, n - 66000);
    while (e >= low && le32(d + e) != 0x06054B50) e--;
    if (e < low) throw Fail(DAMAGED);
    uint64_t count = le16(d + e + 10), size = le32(d + e + 12), at = le32(d + e + 16); int64_t move = e - (int64_t)at - (int64_t)size;
    if (e >= 20 && le32(d + e - 20) == 0x07064B50) { uint64_t q = le64(d + e - 12); if (q > (uint64_t)n - 56 || le32(d + q) != 0x06064B50) throw Fail(DAMAGED); count = le64(d + q + 32); at = le64(d + q + 48); move = 0; }
    if (move < 0) throw Fail(DAMAGED);
    for (int64_t p = (int64_t)at + move; count > 0; count--) {
        if (p < 0 || p + 46 > n || le32(d + p) != 0x02014B50) throw Fail(DAMAGED);
        const int fl = le16(d + p + 8), l = le16(d + p + 28), x = le16(d + p + 30); if (p + 46 + l + x > n) throw Fail(DAMAGED);
        E i; i.locked = fl & 1; i.method = le16(d + p + 10); i.crc = le32(d + p + 16); i.packed = le32(d + p + 20); i.at = le32(d + p + 42); i.name.assign((const char *)d + p + 46, l); i.size = le32(d + p + 24);
        for (int64_t q = p + 46 + l, z = q + x; q + 4 <= z; ) { int id = le16(d + q), m = le16(d + q + 2); q += 4; if (id == 1) { int64_t r = q; if (i.size == 0xFFFFFFFF && r + 8 <= z) { i.size = le64(d + r); r += 8; } if (i.packed == 0xFFFFFFFF && r + 8 <= z) { i.packed = le64(d + r); r += 8; } if (i.at == 0xFFFFFFFF && r + 8 <= z) i.at = le64(d + r); } q += m; }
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
    if (i.method == 0) out(d + from, i.packed); else if (i.method == 8) inflateTo(d + from, i.packed, -15, out); else if (i.method == 95) unxz(d + from, (int64_t)i.packed, out); else if (i.method == 14 && i.packed > 9) lzma(d + from + 9, (int64_t)i.packed - 9, d[from + 4], le32(d + from + 5), (int64_t)i.size, out); else if (i.method == 12) unbz2(d + from, (int64_t)i.packed, out);
    else throw Fail("This zip is packed in a way that can't be read here. Pack it again as an ordinary zip.");
    *want = i.crc; return baseName(i.name);
}

const char *const Loading::NAMES[STAGES] = { "Reading file", "Counting events", "Merging ticks", "Building event stream", "Pairing notes", "Finalising" };
Found unpackSong(const std::string &path, const std::string &tmp, const Told &t) {
    Found f; f.file = std::make_shared<File>(path); f.name = baseName(path); static std::atomic<int> number{0};
    for (int depth = 0; ; depth++) {
        u8 head[32] = {}; const u8 *d = head; const int64_t n = f.file->size; f.file->read(0, head, sizeof head);
        int k = n >= 12 && !memcmp(d, "\xFD" "7zXZ", 6) ? 1 : n >= 18 && d[0] == 0x1F && d[1] == 0x8B ? 2 : n >= 22 && d[0] == 'P' && d[1] == 'K' && (d[2] == 3 || d[2] == 5) ? 3 : n >= 20 && (!memcmp(d, "Rar!\x1A\x07", 6) || !memcmp(d, "7z\xBC\xAF\x27\x1C", 6)) ? 4 : n >= 14 && !memcmp(d, "BZh", 3) && d[4] == 0x31 && d[5] == 0x41 ? 5 : n > 18 && d[0] < 225 && lower(f.name).size() > 5 && lower(f.name).rfind(".lzma") == f.name.size() - 5 ? 6 : 0;
        if (!k) return f;
        if (depth == 100) throw Fail("This file is packed more than 100 times.");
        if (t.at && !t.at("Unpacking", 0)) throw Cancelled();
        std::unique_ptr<Mapped> whole; if (k != 1 && k != 6) { whole.reset(new Mapped(*f.file)); d = whole->data; }       // (those two are read as they are unpacked)
        if (t.how) { t.how->unpacked = 0; t.how->unpackAll = 0; }
        std::string to = tmp + "/song" + std::to_string(getpid()) + "-" + std::to_string(++number); FILE *o = fopen(to.c_str(), "wb"); if (!o) throw Fail("There is no room to unpack this song.");
        int64_t done = 0, look = 1 << 24; uint32_t crc = 0, want = 0; bool zip = k == 3 || k == 4;
        Out out = [&](const u8 *x, size_t c) {
            if (fwrite(x, 1, c, o) != c) throw Fail(ROOM);
            if (zip) for (size_t i = 0; i < c; i += 1 << 30) crc = (uint32_t)crc32(crc, x + i, (uInt)std::min<size_t>(c - i, 1 << 30));
            if ((done += c) >= look) { look = done + (1 << 24); if (t.how) t.how->unpacked = done; if (t.at && !t.at("Unpacking (" + std::to_string(done >> 20) + " MB)", 0)) throw Cancelled(); }
        };
        try {
            if (k == 1) { notes::Unpack u; u.file = f.file->fd; u.to = n; u.out = fileno(o); together(u, tmp, t); } else if (k == 6) { notes::Unpack u; u.kind = notes::Unpack::LZMA; u.file = f.file->fd; u.at = 13; u.to = n; u.out = fileno(o); u.props = d[0]; u.dict = le32(d + 1); u.size = (int64_t)le64(d + 5); together(u, tmp, t); } else if (k == 2) inflateTo(d, n, 31, out); else if (k == 5) unbz2(d, n, out);
            else if (k == 4) { const auto a = openPacked(d, n); const size_t i = pickSong(a->names, t); bool checked = false; notes::Unpack u; if (a->plain(i, u, &want, &checked)) { u.file = f.file->fd; u.out = fileno(o); together(u, tmp, t); crc = u.crc; } else a->write(i, out, &want, &checked); if (checked && crc != want) throw Fail(DAMAGED); f.name = baseName(a->names[i]); }
            else { f.name = unzip(d, n, t, out, &want); if (crc != want) throw Fail(DAMAGED); }
            if (fclose(o) != 0) { o = nullptr; throw Fail(ROOM); }
            o = nullptr;
            if (k != 3 && k != 4 && isPacked(f.name)) f.name = f.name.substr(0, f.name.find_last_of('.'));
            f.file = std::make_shared<File>(to); unlink(to.c_str());      // (gone once it is let go)
        } catch (...) { if (o) fclose(o); unlink(to.c_str()); throw; }
    }
}
