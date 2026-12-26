#include "Song.h"
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/statvfs.h>
#include <unistd.h>

int64_t Song::memory = 1LL << 30; std::atomic<int> Song::paging{AUTO};

// ------------------------------------------------------------------ the notes

Notes::Notes(const Song &s, const std::string &tmp, int64_t memory) : s(s), tmp(tmp), memory(memory), at((size_t)s.blockAt[128]), now(128, nullptr), have(128, 0) { static_assert(sizeof(Note) == 12, "twelve bytes a note"); }
Notes::~Notes() { chunk.clear(); if (fd >= 0) ::close(fd); }
/// Space for so many words, all in one chunk; one that is full goes into the file, once there is one.
uint32_t *Notes::room(int words, uint32_t &where) {
    if (used + words > CHUNK) {
        if (file) close();
        if (!file && held + CHUNK * 4 > memory) {
            static std::atomic<int> number{0}; const std::string f = tmp + "/notes" + std::to_string(getpid()) + "-" + std::to_string(++number);
            fd = ::open(f.c_str(), O_RDWR | O_CREAT | O_EXCL, 0600); if (fd < 0) throw Fail("The storage could not be written to."); unlink(f.c_str()); file = true;      // (gone once it is closed)
        }
        if (chunk.size() >= (1ULL << 32) / CHUNK - 1) throw Fail("This song is larger than can be opened.");
        void *p = malloc(CHUNK * 4); if (!p) throw std::bad_alloc(); chunk.push_back(std::shared_ptr<void>(p, free)); used = 0; if (!file) held += CHUNK * 4;
    }
    where = (uint32_t)((chunk.size() - 1) * CHUNK + used); uint32_t *p = (uint32_t *)chunk.back().get() + used; used += words; return p;
}
/// The last chunk's way into the file.
void Notes::close() {
    if (!file || chunk.empty() || !chunk.back() || (int64_t)chunk.size() * CHUNK * 4 <= held) return;
    struct statvfs v; const int64_t left = statvfs(tmp.c_str(), &v) == 0 ? (int64_t)v.f_bavail * (int64_t)v.f_frsize : INT64_MAX;
    if (left < (200LL << 20)) throw Fail("This song has " + ::count(s.notes) + " notes, and its page file needs more free storage than there is (" + sizeText(left) + " is free).");
    const char *p = (const char *)chunk.back().get(); for (int64_t n = 0; n < CHUNK * 4; ) { const ssize_t k = pwrite(fd, p + n, (size_t)(CHUNK * 4 - n), paged + n); if (k <= 0) throw Fail("The page file could not be written: the storage may be full."); n += k; }
    chunk.back().reset(); paged += CHUNK * 4;
}
static inline int wide(uint32_t v) { return v ? 32 - __builtin_clz(v) : 0; }
/// A block: a word with the widths (start 6 bits, whether as steps 1, length 6, colour 5, velocity 3), one with the least colour and velocity, one with the least length (+ 1; 0: never let go), and
/// then all starts, all lengths, all colours, all velocities. The first start is blockFirst.
void Notes::pack(int64_t block, const Note *x, int n) {
    uint32_t step = 0, least = UINT32_MAX, most = 0; int c0 = 65535, c1 = 0, v0 = 127, v1 = 0; const int32_t first = x[0].start;
    for (int i = 0; i < n; i++) { const uint32_t len = (uint32_t)(x[i].end - x[i].start + 1); if (i) step |= (uint32_t)(x[i].start - x[i - 1].start); least = std::min(least, len); most = std::max(most, len); c0 = std::min<int>(c0, x[i].color); c1 = std::max<int>(c1, x[i].color); v0 = std::min<int>(v0, x[i].velocity); v1 = std::max<int>(v1, x[i].velocity); }
    const int far = wide((uint32_t)(x[n - 1].start - first)), near = wide(step); const bool steps = near < far; const int ws = steps ? near : far, wl = wide(most - least), wc = wide((uint32_t)(c1 - c0)), wv = wide((uint32_t)(v1 - v0));
    uint32_t where; uint32_t *o = room(3 + (int)(((int64_t)n * (ws + wl + wc + wv) + 31) / 32), where); at[(size_t)block] = where;
    *o++ = (uint32_t)(ws | steps << 6 | wl << 7 | wc << 13 | wv << 18); *o++ = (uint32_t)(c0 | v0 << 16); *o++ = least; uint64_t a = 0; int have = 0;
    const auto put = [&](uint32_t v, int w) { a |= (uint64_t)v << have; have += w; if (have >= 32) { *o++ = (uint32_t)a; a >>= 32; have -= 32; } };
    if (ws) for (int i = 0; i < n; i++) put((uint32_t)(x[i].start - (steps && i ? x[i - 1].start : first)), ws);
    if (wl) for (int i = 0; i < n; i++) put((uint32_t)(x[i].end - x[i].start + 1) - least, wl);
    if (wc) for (int i = 0; i < n; i++) put((uint32_t)(x[i].color - c0), wc);
    if (wv) for (int i = 0; i < n; i++) put((uint32_t)(x[i].velocity - v0), wv);
    if (have) *o = (uint32_t)a;
}
void Notes::add(int key, const Note *x, int n) {
    const int size = 1 << s.shift; const int64_t all = s.keyAt[key + 1] - s.keyAt[key];
    while (n > 0) {
        const int64_t rel = have[key], block = s.blockAt[key] + (rel >> s.shift), begin = rel >> s.shift << s.shift; const int in = (int)(rel - begin), whole = (int)std::min<int64_t>(size, all - begin), k = std::min(whole - in, n);
        bool ready = in == 0 && k == whole; if (ready) for (int i = 0; i < k; i++) if (x[i].end < 0) { ready = false; break; }
        have[key] += k;
        if (ready) pack(block, x, k);
        else {
            if (!in) { std::unique_ptr<Raw> r; if (!spare.empty()) { r = std::move(spare.back()); spare.pop_back(); } else r.reset(new Raw); r->n.clear(); r->missing = 0; now[key] = r.get(); wait[block] = std::move(r); }
            Raw &r = *now[key]; for (int i = 0; i < k; i++) r.missing += x[i].end < 0; r.n.insert(r.n.end(), x, x + k);
            if (!r.missing && in + k == whole) { pack(block, r.n.data(), whole); auto f = wait.find(block); if (spare.size() < 256) spare.push_back(std::move(f->second)); wait.erase(f); }
        }
        x += k; n -= k;
    }
}
Note &Notes::open(int key, int64_t rel) { return wait.find(s.blockAt[key] + (rel >> s.shift))->second->n[(size_t)(rel & ((1 << s.shift) - 1))]; }
void Notes::ends(int key, int64_t rel, int32_t end) {
    const int64_t block = s.blockAt[key] + (rel >> s.shift), begin = rel >> s.shift << s.shift; auto f = wait.find(block); Raw &r = *f->second; r.n[(size_t)(rel - begin)].end = end;
    if (--r.missing || (int64_t)r.n.size() < std::min<int64_t>((int64_t)1 << s.shift, s.keyAt[key + 1] - s.keyAt[key] - begin)) return;
    pack(block, r.n.data(), (int)r.n.size()); if (spare.size() < 256) spare.push_back(std::move(f->second)); wait.erase(f);
}
void Notes::done() { close(); seen.resize(chunk.size()); std::unordered_map<int64_t, std::unique_ptr<Raw>>().swap(wait); std::vector<std::unique_ptr<Raw>>().swap(spare); }
/// Block's n notes; keep holds on to where they were, kept is its number.
void Notes::unpack(int64_t block, int n, Note *to, std::shared_ptr<void> &keep, int64_t &kept) {
    const uint32_t where = at[(size_t)block]; const int64_t c = where / CHUNK;
    if (c != kept) {
        if (c * CHUNK * 4 < held) keep = chunk[(size_t)c];
        else {
            std::lock_guard<std::mutex> l(m); seen[(size_t)c] = ++tick;
            if (!chunk[(size_t)c]) {
                while (maps >= 800) { size_t old = chunk.size(); for (size_t i = (size_t)(held / (CHUNK * 4)); i < chunk.size(); i++) if (chunk[i] && (old == chunk.size() || seen[i] < seen[old])) old = i; chunk[old].reset(); maps--; }      // (800 MB of addresses; who still looks at one keeps it)
                void *p = mmap(nullptr, CHUNK * 4, PROT_READ, MAP_SHARED, fd, c * CHUNK * 4 - held); if (p == MAP_FAILED) throw std::bad_alloc(); chunk[(size_t)c] = std::shared_ptr<void>(p, [](void *q) { munmap(q, CHUNK * 4); }); maps++;
            }
            keep = chunk[(size_t)c];
        }
        kept = c;
    }
    const uint32_t *o = (const uint32_t *)keep.get() + where % CHUNK, h = *o++, cv = *o++, least = *o++; const int ws = h & 63, wl = h >> 7 & 63, wc = h >> 13 & 31, wv = h >> 18 & 7; const bool steps = h >> 6 & 1; uint64_t a = 0; int have = 0;
    const auto get = [&](int w) { if (have < w) { a |= (uint64_t)*o++ << have; have += 32; } const uint32_t v = (uint32_t)(a & ((1ULL << w) - 1)); a >>= w; have -= w; return v; };
    int32_t t = s.blockFirst[(size_t)block]; const uint16_t c0 = (uint16_t)cv; const u8 v0 = (u8)(cv >> 16);
    if (!ws) for (int i = 0; i < n; i++) to[i].start = t; else if (steps) for (int i = 0; i < n; i++) to[i].start = t += (int32_t)get(ws); else for (int i = 0; i < n; i++) to[i].start = t + (int32_t)get(ws);
    if (!wl) for (int i = 0; i < n; i++) to[i].end = to[i].start + (int32_t)least - 1; else for (int i = 0; i < n; i++) to[i].end = to[i].start + (int32_t)(least + get(wl)) - 1;
    if (!wc) for (int i = 0; i < n; i++) to[i].color = c0; else for (int i = 0; i < n; i++) to[i].color = (uint16_t)(c0 + get(wc));
    if (!wv) for (int i = 0; i < n; i++) to[i].velocity = v0; else for (int i = 0; i < n; i++) to[i].velocity = (u8)(v0 + get(wv));
}
void NoteView::move(int64_t i) {
    if (key < 0 || i < s->keyAt[key] || i >= s->keyAt[key + 1]) key = (int)(std::upper_bound(s->keyAt, s->keyAt + 129, i) - s->keyAt) - 1;
    const int64_t a = s->keyAt[key], b = (i - a) >> s->shift; lo = a + (b << s->shift); hi = std::min<int64_t>(lo + (1LL << s->shift), s->keyAt[key + 1]); if (own.empty()) own.resize((size_t)1 << s->shift);
    s->note->unpack(s->blockAt[key] + b, (int)(hi - lo), own.data(), keep, kept); base = own.data();
}
int64_t Song::noteAfter(NoteView &v, int k, int t) const {
    const auto a = blockFirst.begin() + blockAt[k], z = blockFirst.begin() + blockAt[k + 1]; const int64_t b = std::upper_bound(a, z, t) - a;
    if (b == 0) return keyAt[k];
    int64_t lo = keyAt[k] + ((b - 1) << shift), hi = std::min(keyAt[k + 1], keyAt[k] + (b << shift));
    while (lo < hi) { const int64_t mid = (lo + hi) / 2; if (v[mid].start <= t) lo = mid + 1; else hi = mid; }
    return lo;
}

// ------------------------------------------------------------------ reading the file

/// A track, read a buffer at a time.
struct Events::Track {
    const File *f; int64_t at, end; std::vector<u8> b; const u8 *p, *e; int running = 0, status = 0, d1 = 0, d2 = 0; int64_t tick = 0; bool bad = false;
    const u8 *whole; int64_t soon = INT64_MAX;       // (the file in memory, or null; soon: where reading will likely stop, not worth buffering past)
    Track(const Song &s, int64_t from, int64_t to, int64_t buffer) : f(s.file.get()), at(from), end(std::max(from, to)), b(s.whole.empty() ? (size_t)std::max<int64_t>(64, std::min(buffer, end - from)) : 1), whole(s.whole.empty() ? nullptr : s.whole.data()) { go(from); }
    int64_t pos() const { return at - (e - p); }
    void go(int64_t to) { bad = false; if (whole) { p = whole + to; e = whole + end; at = end; } else { at = to; p = e = b.data(); } }
    /// To another place in another track.
    void go(int64_t from, int64_t to, int64_t stop, int64_t t, int r) { end = to; soon = stop; go(from); tick = t; running = r; }
    /// Has the next 32 bytes in the buffer, if there are as many.
    void fill() {
        if (e - p >= 32 || at >= end) return;
        const size_t left = (size_t)(e - p); memmove(b.data(), p, left); p = b.data(); e = p + left;
        const int64_t want = std::min<int64_t>({ (int64_t)(b.size() - left), end - at, std::max<int64_t>(64, soon - at) }), got = f->read(at, b.data() + left, want); e += got; at += got; if (got < want) end = at;
    }
    int64_t var() { int64_t v = 0; for (int i = 0; i < 5; i++) { if (p >= e) { bad = true; return 0; } const int c = *p++; v = v << 7 | (c & 0x7F); if (c < 0x80) return v; } return v; }
    bool delta() { fill(); if (p >= e) return false; const int64_t d = var(); if (bad || p >= e) { stop(); return false; } tick += d; return true; }
    int stop() { p = e; at = end; return -1; }
    /// 1: a channel event; 2: tempo or time signature (status its type, d1 its value); 0: another; -1: the end.
    int event() {
        int c = *p++;
        if (c < 0x80) { if (!running) return stop(); p--; c = running; }
        if (c < 0xF0) {
            running = status = c; const bool one = (c & 0xE0) == 0xC0;
            if (e - p < (one ? 1 : 2)) return stop();
            d1 = *p++; d2 = one ? 0 : std::min<int>(127, *p++);
            return d1 >= 0x80 ? 0 : 1;          // (keys past 127: dropped)
        }
        running = 0; const bool meta = c == 0xFF; int type = 0;
        if (meta) { if (p >= e) return stop(); type = *p++; } else if (c != 0xF0 && c != 0xF7) return stop();
        const int64_t n = var(); if (bad || n > e - p + (end - at)) return stop();
        const u8 *a = p; if (n <= e - p) p += n; else { at += n - (e - p); p = e; }
        if (!meta) return 0;
        if (type == 0x2F) return stop();
        if (type == 0x51 && n == 3) { d1 = a[0] << 16 | a[1] << 8 | a[2]; status = type; return d1 > 0 ? 2 : 0; }
        if (type == 0x58 && n == 4) { d1 = a[0] << 8 | a[1]; status = type; return 2; }
        return 0;
    }
};
/// The channel events of k from its next one on (its delta has been read), to f(status, d1, d2, tick), and tempo and time signature
/// changes to g(type, value, tick), up to the first one at limit or after. False: the track has ended.
template <class F, class G> static inline bool run(Events::Track &k, int64_t limit, F &&f, G &&g) {
    const u8 *q = k.p, *e = k.e; int64_t t = k.tick; int r = k.running;
    while (true) {
        if (t >= limit) { k.p = q; k.tick = t; k.running = r; return true; }
        if (e - q < 32) { k.p = q; k.fill(); q = k.p; e = k.e; }
        int c = *q;
        if (e - q >= 32 && c < 0xF0 && (c >= 0x80 || r)) {      // (the usual: a whole event and the next delta are there)
            if (c >= 0x80) { r = c; q++; }
            const int d1 = *q++; int d2 = 0; if ((r & 0xE0) != 0xC0) { d2 = *q++; if (d2 > 127) d2 = 127; }
            if (d1 < 0x80) f(r, d1, d2, t);
            c = *q; if (c < 0x80) { t += c; q++; } else { int64_t v = 0; for (int i = 0; i < 5; i++) { c = *q++; v = v << 7 | (c & 0x7F); if (c < 0x80) break; } t += v; }
            continue;
        }
        k.p = q; k.tick = t; k.running = r; const int kind = k.event(); if (kind < 0) return false;
        if (kind == 1) f(k.status, k.d1, k.d2, t); else if (kind == 2) g(k.status, k.d1, t);
        if (!k.delta()) return false;
        q = k.p; e = k.e; t = k.tick; r = k.running;
    }
}
/// The tracks merged by tick, then track.
struct Events::Merge {
    std::vector<Track> t; std::vector<int> q;
    explicit Merge(const Song &s) { const int64_t buffer = std::max<int64_t>(512, std::min<int64_t>(1 << 19, (48LL << 20) / std::max<size_t>(1, s.spans.size()))); t.reserve(s.spans.size()); for (auto &x : s.spans) t.emplace_back(s, x.from, x.to, buffer); }
    bool later(int a, int b) const { return t[a].tick != t[b].tick ? t[a].tick > t[b].tick : a > b; }
    void start() { q.clear(); for (int i = 0; i < (int)t.size(); i++) if (t[i].delta()) q.push_back(i); heap(); }
    void heap() { std::make_heap(q.begin(), q.end(), [this](int a, int b) { return later(a, b); }); }
    Track &top() { return t[q[0]]; }
    /// The first track's next event has been read: on to the one after.
    void on() {
        Track &x = top(); const int64_t was = x.tick; const bool more = x.delta(); if (more && x.tick == was) return;
        if (!more) { q[0] = q.back(); q.pop_back(); }
        // (down to its place)
        const size_t n = q.size(); if (n < 2) return; size_t i = 0; const int v = q[0];
        while (true) { size_t c = 2 * i + 1; if (c >= n) break; if (c + 1 < n && later(q[c], q[c + 1])) c++; if (!later(v, q[c])) break; q[i] = q[c]; i = c; }
        q[i] = v;
    }
};
static void note(std::vector<int32_t> &set, int st, int d1, int msg) { const int ty = st & 0xF0; if (ty < 0xB0) return; set[(st & 15) * 131 + (ty == 0xB0 ? d1 : ty == 0xC0 ? 128 : ty == 0xD0 ? 129 : 130)] = msg; }

int64_t Song::usOf(int64_t tick, size_t &i) const {
    if (division & 0x8000) return tick * 100000000 / per100;
    while (i + 1 < tempoTick.size() && tempoTick[i + 1] <= tick) i++;
    return (tempoSum[i] + (tick - tempoTick[i]) * tempo[i]) / division;
}
std::shared_ptr<Song> Song::load(const std::string &path, const std::string &tmp, const Told &t) {
    try {
        if (t.how) t.how->begin(Loading::READ, 0);
        Found f = unpackSong(path, tmp, t); auto s = std::make_shared<Song>(); s->name = f.name; s->file = f.file;
        Told u = t; if (!u.at) u.at = [](const std::string &, int) { return true; }; if (!u.how) u.how = std::make_shared<Loading>();
        s->read(u, tmp); return s;
    } catch (const std::bad_alloc &) { throw Fail("There is not enough free memory to open this song. Close other apps and try again."); }
    catch (const std::length_error &) { throw Fail("There is not enough free memory to open this song. Close other apps and try again."); }
}
void Song::read(const Told &t, const std::string &tmp) {
    const int64_t size = file->size; u8 d[14];
    auto be32 = [](const u8 *b) { return (int64_t)((uint32_t)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]); };
    if (file->read(0, d, 14) < 14 || memcmp(d, "MThd", 4) != 0) throw Fail("This is not a MIDI file.");
    format = d[8] << 8 | d[9]; division = d[12] << 8 | d[13];
    if (format > 2 || division == 0) throw Fail("This MIDI file is damaged.");
    if (division & 0x8000) { int fps = -(int8_t)(division >> 8) * 100; if (fps == 2900) fps = 2997; per100 = (int64_t)(division & 0xFF) * fps; if (per100 <= 0) throw Fail("This MIDI file is damaged."); }
    for (int64_t pos = 8 + std::max<int64_t>(6, be32(d + 4)); pos + 8 <= size; ) { u8 h[8]; if (file->read(pos, h, 8) < 8) break; const int64_t end = std::min(pos + 8 + be32(h + 4), size); if (!memcmp(h, "MTrk", 4)) spans.push_back({ pos + 8, end, {} }); pos = end; }
    tracks = (int)spans.size();
    if (!tracks) throw Fail("This MIDI file has no tracks.");
    Loading &how = *t.how; how.tracks = tracks; how.unpacked = 0;

    // --- a file that is small beside the memory is read into it at once
    std::mutex m; std::atomic<bool> stop{false}; std::exception_ptr bad; const std::thread::id me = std::this_thread::get_id();
    const int cores = std::max(1, std::min(16, (int)std::thread::hardware_concurrency())); Crew crew(cores);
    auto say = [&](const std::string &s, int64_t a, int64_t b) { if (std::this_thread::get_id() == me && !t.at(s, (int)(a * 100.0 / std::max<int64_t>(1, b)))) stop = true; return !stop; };
    auto each = [&](int n, const std::function<void(int)> &job) {
        crew.run(n, [&](int i) { if (stop) return; try { job(i); } catch (...) { std::lock_guard<std::mutex> l(m); if (!bad) bad = std::current_exception(); stop = true; } });
        if (bad) std::rethrow_exception(bad);
        if (stop) throw Cancelled();
    };
    const std::string reading = "Loading notes", counting = "Counting notes", loading = "Reading the file"; std::atomic<int64_t> done{0};
    if (paging != ALWAYS && size <= std::min<int64_t>(memory / 8, 64LL << 20)) {
        whole.resize((size_t)size); const int64_t piece = 8 << 20; how.begin(Loading::READ, size);
        each((int)((size + piece - 1) / piece), [&](int i) { const int64_t at = i * piece, n = std::min(piece, size - at); if (file->read(at, whole.data() + at, n) < n) throw Fail("The file could not be read."); how.done[Loading::READ] += n; say(loading, done += n, size); });
    }

    // --- pass 1, the tracks side by side: counts, the tempos, and places where the reading can be taken up: a track's first
    // event in each cell of some ticks (more ticks when they become too many)
    struct Change { int64_t tick; int track, type, value; }; struct Place { int64_t cell, pos, tick, events; int running; }; struct Counts { int64_t events = 0, key[128] = {}; };
    std::vector<Change> changes; std::vector<uint16_t> used(tracks); std::vector<std::vector<Place>> places(tracks); std::vector<int> grain(tracks); Counts all; int64_t lastTick = 0; done = 0; how.end(Loading::READ); how.begin(Loading::COUNT, size); std::atomic<int64_t> &read = how.done[Loading::COUNT];
    const size_t most = (size_t)std::max(32, std::min(4096, 600000 / tracks)); std::vector<int> order(tracks); for (int i = 0; i < tracks; i++) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return spans[a].to - spans[a].from > spans[b].to - spans[b].from; });        // (the longest first, so none is left to the end)
    each(tracks, [&](int o) {
        const int i = order[o]; Events::Track k(*this, spans[i].from, spans[i].to, 1 << 20); Counts c; std::vector<Change> mine; std::vector<Place> &pl = places[i]; uint16_t u = 0; int g = 0; int64_t was = spans[i].from, told = 0, sang = 0; const auto sing = [&] { int64_t n = 0; for (int64_t x : c.key) n += x; how.notes += n - sang; sang = n; };
        bool more = k.delta();
        while (more) {
            if (pl.size() >= most) { size_t n = 0; g++; for (const Place &p : pl) if (n == 0 || pl[n - 1].cell != p.cell >> 1) { pl[n] = p; pl[n++].cell >>= 1; } pl.resize(n); }
            const int64_t cell = k.tick >> g; if (pl.empty() || pl.back().cell != cell) pl.push_back({ cell, k.pos(), k.tick, c.events, k.running });
            more = run(k, (cell + 1) << g, [&](int st, int d1, int d2, int64_t) { c.events++; if ((st & 0xF0) == 0x90 && d2 > 0) { c.key[d1]++; u |= (uint16_t)(1 << (st & 15)); } }, [&](int type, int value, int64_t tick) { mine.push_back({ tick, i, type, value }); });
            if (c.events - told > 200000) { how.events += c.events - told; told = c.events; sing(); const int64_t p = k.pos(); say(counting, read += p - was, size); was = p; if (stop) return; }
        }
        say(counting, read += spans[i].to - was, size); how.events += c.events - told; sing(); how.tracksDone++;
        std::lock_guard<std::mutex> l(m); grain[i] = g; pl.push_back({ INT64_MAX, -1, 0, c.events, 0 });
        all.events += c.events; for (int x = 0; x < 128; x++) all.key[x] += c.key[x];
        used[i] = u; lastTick = std::max(lastTick, k.tick); changes.insert(changes.end(), mine.begin(), mine.end());
    });
    how.end(Loading::COUNT); how.begin(Loading::MERGE, 3);
    for (int i = 0; i < tracks; i++) for (int c = 0; c < 16; c++) if (used[i] >> c & 1) spans[i].color[c] = colors++;
    std::stable_sort(changes.begin(), changes.end(), [](const Change &a, const Change &b) { return a.tick != b.tick ? a.tick < b.tick : a.track < b.track; });
    tempoTick.assign(1, 0); tempoUs.assign(1, 0); tempo.assign(1, 500000); tempoSum.assign(1, 0); size_t ti = 0;
    for (const Change &c : changes) {
        const int64_t us = usOf(c.tick, ti);
        if (c.type == 0x51) { tempoSum.push_back(tempoSum.back() + (c.tick - tempoTick.back()) * tempo.back()); tempoTick.push_back(c.tick); tempoUs.push_back(us); tempo.push_back(c.value); }
        else { signTick.push_back(c.tick); signUs.push_back(us); sign.push_back(c.value); }
    }
    ti = 0; totalUs = usOf(lastTick, ti);
    while (totalUs / unit > INT_MAX - 1000000) unit *= 10;
    bin = std::max(bin, unit); while (totalUs / bin > 4000000) bin *= 10;
    for (int k = 0; k < 128; k++) {
        keyAt[k + 1] = keyAt[k] + all.key[k]; if (all.key[k]) { minNote = std::min(minNote, k); maxNote = std::max(maxNote, k); }
        if (all.key[k] > INT_MAX - 16) throw Fail("This song has over two billion notes on one key, more than can be opened.");
    }
    notes = keyAt[128]; events = all.events; if (!notes) { minNote = 21; maxNote = 108; }
    if (events >> 32) throw Fail("This song has over four billion events, more than can be opened.");
    how.done[Loading::MERGE] = 2;
    // --- the song cut into slices of time with about as many events each, at the start of cells
    int coarse = 0; for (int g : grain) coarse = std::max(coarse, g);
    std::vector<std::pair<int64_t, int64_t>> cells;
    for (int i = 0; i < tracks; i++) { auto &p = places[i]; const int g = coarse - grain[i]; size_t n = 0; for (size_t j = 0; j < p.size(); j++) { Place x = p[j]; if (x.pos >= 0) x.cell >>= g; if (n == 0 || p[n - 1].cell != x.cell) p[n++] = x; } p.resize(n); for (size_t j = 0; j + 1 < n; j++) cells.push_back({ p[j].cell, p[j + 1].events - p[j].events }); }
    std::sort(cells.begin(), cells.end()); const int64_t load = std::max<int64_t>(40000, std::min<int64_t>(300000, events / (cores * 8))); std::vector<int64_t> cut; int64_t in = 0;
    for (size_t i = 0; i < cells.size(); ) { const int64_t c = cells[i].first; int64_t n = 0; for (; i < cells.size() && cells[i].first == c; i++) n += cells[i].second; if (cut.empty() || (in >= load) || (in > load / 2 && n > load)) { cut.push_back(c); in = 0; } in += n; }
    std::vector<std::pair<int64_t, int64_t>>().swap(cells); const int slices = (int)cut.size(); cut.push_back(INT64_MAX);
    how.end(Loading::MERGE); how.begin(Loading::BUILD, std::max<int64_t>(1, events)); how.begin(Loading::PAIR, std::max<int64_t>(1, events)); std::atomic<int> built{0};

    // --- pass 2, the slices side by side: each pairs and sorts its own notes, then in turn they are put in place
    while (notes >> shift > 8000000) shift++;
    for (int k = 0; k < 128; k++) blockAt[k + 1] = blockAt[k] + ((keyAt[k + 1] - keyAt[k] + (1LL << shift) - 1) >> shift);
    blockFirst.assign(blockAt[128], 0); blockMax.assign(blockAt[128], -1); blockPeak.resize(blockAt[128]);
    const int n = (int)(totalUs / bin) + 2, per = bin / unit; begun.assign(n, 0); ended.assign(n, 0); ccs.assign(n, 0);
    note.reset(new Notes(*this, tmp, paging == ALWAYS ? 0 : paging == NEVER ? INT64_MAX : memory)); int64_t at[128]; memcpy(at, keyAt, sizeof at); std::vector<Note> ready;
    std::vector<std::unique_ptr<int32_t[]>> open((size_t)tracks * 16);        // (each channel's sounding notes by key: the latest, from its key's first; each knows the one before by its end)
    const int64_t apart = std::max<int64_t>(20000, events / std::max<int64_t>(4, std::min<int64_t>(1000, (64LL << 20) / (tracks * 24 + 8400))));
    std::vector<int32_t> set(16 * 131, -1); int64_t e = 0, marked = 0; std::atomic<int64_t> first{INT64_MAX}; int turn = 0; std::condition_variable next; std::mutex order2;
    auto finish = [&](int key, int64_t i, int32_t v) { int32_t &x = blockMax[blockAt[key] + ((i - keyAt[key]) >> shift)]; if (v > x) x = v; };
    struct Own { uint32_t off; int32_t start, end; uint16_t color; u8 velocity, key; }; struct Off { int slot, key; int32_t time; }; struct Left { int slot; uint32_t i; int key; };
    struct Work { std::vector<Own> n, b; std::vector<int64_t> tick; std::vector<Off> offs; std::vector<Left> left; std::vector<int64_t> setTick; std::vector<int32_t> set, head, times; std::vector<int> touched; std::vector<int32_t> begun, ended, cc; std::unique_ptr<Events::Track> k; };
    std::vector<std::unique_ptr<Work>> idle; const int32_t OPEN = INT32_MIN;
    each(slices, [&](int s) {
        std::unique_ptr<Work> own; { std::lock_guard<std::mutex> l(m); if (!idle.empty()) { own = std::move(idle.back()); idle.pop_back(); } } if (!own) { own.reset(new Work); own->head.assign(2048, -1); own->k.reset(new Events::Track(*this, 0, size, 1 << 18)); }
        Work &w = *own; const int64_t from = cut[s] << coarse, to = s + 1 < slices ? cut[s + 1] << coarse : INT64_MAX, last = s + 1 < slices ? to : lastTick + 1;
        size_t t0 = 0; const int32_t bin0 = (int32_t)std::min<int64_t>(n - 1, usOf(from, t0) / unit / per); size_t tz = t0; const int bins = (int)std::min<int64_t>(n - 1, usOf(last, tz) / unit / per) - bin0 + 1;
        w.n.clear(); w.tick.clear(); w.offs.clear(); w.left.clear(); w.setTick.assign(16 * 131, -1); w.set.assign(16 * 131, -1); w.begun.assign(bins, 0); w.ended.assign(bins, 0); w.cc.assign(bins, 0);
        const bool wide = last - from >= UINT32_MAX, table = last - from <= 1 << 18; if (table) w.times.assign((size_t)(last - from), -1);
        bool sorted = true; int64_t top = 0, evs = 0; const uint64_t magic = (1ULL << 62) / (uint64_t)per + 1;
        auto binAt = [magic, bins, bin0, n](int32_t v) { return std::min(bins - 1, std::max(0, std::min(n - 1, (int)((unsigned __int128)magic * (uint32_t)v >> 62)) - bin0)); };       // (v / per, by a multiplication)
        size_t used = 0; w.n.resize((size_t)std::max<int64_t>(1024, load));
        for (int tr = 0; tr < tracks; tr++) {
            const auto &pl = places[tr]; auto p = std::lower_bound(pl.begin(), pl.end(), cut[s], [](const Place &a, int64_t c) { return a.cell < c; }); if (p->cell >= cut[s + 1]) continue;
            auto q = std::lower_bound(p, pl.end(), cut[s + 1], [](const Place &a, int64_t c) { return a.cell < c; }); evs += (q == pl.end() ? pl.back() : *q).events - p->events; if (stop) return;
            Events::Track &k = *w.k; k.go(p->pos, spans[tr].to, q == pl.end() || q->pos < 0 ? spans[tr].to : q->pos, p->tick, p->running); int64_t was = -1; int32_t now = 0; int bin = 0; size_t ti = t0; int32_t *cb = w.begun.data(), *ce = w.ended.data(); Own *list = w.n.data(); size_t room = w.n.size(); int32_t *head = w.head.data(); const int *color = spans[tr].color;
            if (k.p >= k.e) k.fill();
            if (k.p >= k.e) continue;
            run(k, to, [&](int st, int key, int d2, int64_t tick) {
                if (tick != was) { was = tick; if (table) { int32_t &x = w.times[(size_t)(tick - from)]; if (x < 0) x = (int32_t)(usOf(tick, ti) / unit); now = x; } else now = (int32_t)(usOf(tick, ti) / unit); bin = binAt(now); }
                const int ty = st & 0xF0, c = (st & 15) << 7 | key;
                if (ty == 0x90 && d2 > 0) {
                    if (tick < top) sorted = false; else top = tick;
                    const int32_t h = head[c]; head[c] = (int32_t)used; if (h == -1) w.touched.push_back(c);
                    if (used == room) { w.n.resize(room * 2); room = w.n.size(); list = w.n.data(); }
                    list[used++] = { (uint32_t)(tick - from), now, -2 - std::max(h, -1), (uint16_t)color[st & 15], (u8)d2, (u8)key }; if (wide) w.tick.push_back(tick);
                } else if (ty <= 0x90) {
                    const int32_t h = head[c]; if (h < 0) { w.offs.push_back({ tr * 16 + (st & 15), key, now }); return; }
                    Own &x = list[h]; head[c] = x.end == -1 ? -3 : -2 - x.end; x.end = now; cb[binAt(x.start)]++; ce[bin]++;
                } else { const int x = (st & 15) * 131 + (ty == 0xB0 ? key : ty == 0xC0 ? 128 : ty == 0xD0 ? 129 : 130); if (ty >= 0xB0 && tick >= w.setTick[x]) { w.setTick[x] = tick; w.set[x] = st | key << 8 | d2 << 16; } if (ty == 0xB0) w.cc[bin]++; }
            }, [](int, int, int64_t) {});
            for (int c : w.touched) { const size_t z = w.left.size(); for (int32_t h = head[c]; h >= 0; ) { Own &x = w.n[(size_t)h]; w.left.push_back({ tr * 16 + (c >> 7), (uint32_t)h, 0 }); h = -2 - x.end; } std::reverse(w.left.begin() + z, w.left.end()); for (size_t y = z; y < w.left.size(); y++) w.n[w.left[y].i].end = OPEN + (int32_t)y; head[c] = -1; } w.touched.clear();
        }
        how.done[Loading::BUILD] += evs; if (++built == slices) how.end(Loading::BUILD);
        // --- by key, then tick, then track: sorted from the lowest digit up
        const size_t nn = used; w.n.resize(nn); w.b.resize(nn);
        if (nn && first > from) { uint32_t low = UINT32_MAX; for (const Own &x : w.n) low = std::min(low, x.off); int64_t v = from + low, was = first; if (wide) v = *std::min_element(w.tick.begin(), w.tick.end()); while (v < was && !first.compare_exchange_weak(was, v)) { } }
        if (!sorted && wide) { std::vector<uint32_t> o(nn); for (size_t i = 0; i < nn; i++) o[i] = (uint32_t)i; std::stable_sort(o.begin(), o.end(), [&](uint32_t x, uint32_t y) { return w.tick[x] < w.tick[y]; }); for (size_t i = 0; i < nn; i++) w.b[i] = w.n[o[i]]; w.n.swap(w.b); }
        else if (!sorted) for (int sh = 0; sh < 32 && (last - from) >> sh; sh += 11) { uint32_t c[2049] = {}; for (const Own &x : w.n) c[(x.off >> sh & 2047) + 1]++; for (int i = 0; i < 2048; i++) c[i + 1] += c[i]; for (const Own &x : w.n) w.b[c[x.off >> sh & 2047]++] = x; w.n.swap(w.b); }
        uint32_t keys[129] = {}; { uint32_t c[129]; for (const Own &x : w.n) keys[x.key + 1]++; for (int i = 0; i < 128; i++) keys[i + 1] += keys[i]; memcpy(c, keys, sizeof c); for (const Own &x : w.n) w.b[c[x.key]++] = x; w.n.swap(w.b); }

        std::unique_lock<std::mutex> l(order2); while (turn != s) { if (stop) return; next.wait_for(l, std::chrono::milliseconds(50)); }
        if (e - marked >= apart) {
            marked = e; Mark x; x.tick = from; size_t z = 0; x.time = (int32_t)(usOf(from, z) / unit); x.set = set; x.at.resize(tracks, { -1, 0, 0 });
            for (int i = 0; i < tracks; i++) { auto p = std::lower_bound(places[i].begin(), places[i].end(), cut[s], [](const Place &a, int64_t c) { return a.cell < c; }); if (p->pos >= 0) x.at[i] = { p->pos, p->tick, p->running }; }
            marks.push_back(std::move(x));
        }
        for (const Off &o : w.offs) {       // (of notes from slices before)
            int32_t *k = open[o.slot].get(); if (!k || k[o.key] < 0) continue;
            const int64_t rel = k[o.key]; Note &x = note->open(o.key, rel); begun[std::min(n - 1, x.start / per)]++; k[o.key] = -2 - x.end; note->ends(o.key, rel, o.time); finish(o.key, keyAt[o.key] + rel, o.time); ended[std::min(n - 1, o.time / per)]++;
        }
        const int32_t mask = (1 << shift) - 1; if (ready.empty()) ready.resize((size_t)mask + 1);
        for (int key = 0; key < 128; key++) for (const Own *x = w.n.data() + keys[key], *z = w.n.data() + keys[key + 1]; x < z; ) {       // (block by block)
            const int64_t i = at[key]; int32_t rel = (int32_t)(i - keyAt[key]); const int64_t b = blockAt[key] + (rel >> shift); if ((rel & mask) == 0) blockFirst[b] = x->start;
            int32_t top = blockMax[b]; const int64_t many = std::min<int64_t>(z - x, mask + 1 - (rel & mask)); at[key] += many; Note *o = ready.data();
            for (int64_t k = 0; k < many; k++, x++, o++, rel++) { o->start = x->start; o->end = x->end; o->color = x->color; o->velocity = x->velocity; if (x->end > top) top = x->end; if (x->end < 0) { Left &y = w.left[(size_t)((int64_t)x->end - OPEN)]; y.i = (uint32_t)rel; y.key = key; } }
            blockMax[b] = top; note->add(key, ready.data(), (int)many);
        }
        for (const Left &x : w.left) { auto &k = open[x.slot]; if (!k) { k.reset(new int32_t[128]); std::fill(k.get(), k.get() + 128, -1); } note->open(x.key, (int32_t)x.i).end = -2 - k[x.key]; k[x.key] = (int32_t)x.i; }
        for (int i = 0; i < bins; i++) { begun[bin0 + i] += w.begun[i]; ended[bin0 + i] += w.ended[i]; ccs[bin0 + i] += w.cc[i]; }
        for (int i = 0; i < 16 * 131; i++) if (w.set[i] >= 0) set[i] = w.set[i];
        e += evs; turn++; how.paged = note->paged; l.unlock(); next.notify_all(); how.done[Loading::PAIR] += evs; say(reading, e, events);
        std::lock_guard<std::mutex> l2(m); idle.push_back(std::move(own));
    });
    how.end(Loading::BUILD); how.end(Loading::PAIR); how.begin(Loading::FINISH, 1);
    for (size_t o = 0; o < open.size(); o++) if (open[o]) for (int key = 0; key < 128; key++) for (int32_t r = open[o][key]; r >= 0; ) { const int32_t rel = r; const Note &x = note->open(key, rel); const int32_t v = x.start - 1; r = -2 - x.end; note->ends(key, rel, v); finish(key, keyAt[key] + rel, v); }
    note->done(); if (whole.size() > (16u << 20)) std::vector<u8>().swap(whole);        // (what is played is read from the file)
    for (int k = 0; k < 128; k++) { int32_t peak = -1; for (int64_t b = blockAt[k]; b < blockAt[k + 1]; b++) blockPeak[b] = peak = std::max(peak, blockMax[b]); }
    ti = 0; firstNoteUs = first == INT64_MAX ? 0 : std::max<int64_t>(0, usOf(first, ti));
    for (int i = 1; i < n; i++) { begun[i] += begun[i - 1]; ended[i] += ended[i - 1]; ccs[i] += ccs[i - 1]; }
    maxNps_.resize(n); maxPoly_.resize(n); const int sec = std::max(1, 1000000 / bin);
    for (int i = 0; i < n; i++) { const int a = (int)(begun[i] - (i >= sec ? begun[i - sec] : 0)), p = (int)((int64_t)begun[i] - ended[i]); maxNps_[i] = i ? std::max(maxNps_[i - 1], a) : a; maxPoly_[i] = i ? std::max(maxPoly_[i - 1], p) : p; }
    how.end(Loading::FINISH);
}

// ------------------------------------------------------------------ the events, while playing

Events::Events(std::shared_ptr<const Song> s) : set(16 * 131, -1), song(s), m(new Merge(*s)) { seek(0); }
Events::~Events() {}
void Events::seek(int64_t us) {
    const int64_t want = us <= 0 ? 0 : (us + song->unit - 1) / song->unit; const auto &marks = song->marks;
    // (the last bookmark that is before: events of a bookmark's own time may come just before it)
    size_t k = std::lower_bound(marks.begin(), marks.end(), want, [](const Song::Mark &a, int64_t b) { return a.time < b; }) - marks.begin();
    if (k == 0) { for (size_t i = 0; i < m->t.size(); i++) { Track &x = m->t[i]; x.end = song->spans[i].to; x.go(song->spans[i].from); x.running = 0; x.tick = 0; } m->start(); std::fill(set.begin(), set.end(), -1); }
    else {
        const Song::Mark &a = marks[k - 1]; m->q.clear(); set = a.set;
        for (size_t i = 0; i < m->t.size(); i++) if (a.at[i].pos >= 0) { Track &x = m->t[i]; x.end = song->spans[i].to; x.go(a.at[i].pos); x.fill(); x.running = a.at[i].running; x.tick = a.at[i].tick; if (x.p < x.e) m->q.push_back((int)i); }
        m->heap();
    }
    tick = -1; tempo = 0; has = true; msg = 0; next();
    while (has && time < want) next();
}
void Events::next() {
    if (msg) note(set, msg & 0xFF, msg >> 8 & 0xFF, (int)msg);
    while (!m->q.empty()) {
        Track &k = m->top(); if (k.tick != tick) { tick = k.tick; time = (int32_t)(song->usOf(tick, tempo) / song->unit); }
        const int from = m->q[0]; const bool good = k.event() == 1; if (good) { msg = k.status | k.d1 << 8 | k.d2 << 16; track = from; }
        m->on(); if (good) return;
    }
    has = false; msg = 0;
}
