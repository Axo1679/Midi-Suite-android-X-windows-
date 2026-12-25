#include "Song.h"
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/statvfs.h>
#include <unistd.h>

int64_t Song::memory = 1LL << 30;

// ------------------------------------------------------------------ the notes

Notes::Piece::~Piece() { if (mapped) munmap(p, PIECE * sizeof(Note)); else free(p); }
Notes::Notes(int64_t n, const std::string &tmp, int64_t memory) : count(n) {
    static_assert(sizeof(Note) == 12, "twelve bytes a note");
    if (n * (int64_t)sizeof(Note) <= memory) {
        std::shared_ptr<Piece> p(new Piece{ (Note *)malloc(std::max<size_t>(1, (size_t)n * sizeof(Note))), false }); if (!p->p) throw std::bad_alloc();
        pieces.push_back(p); return;
    }
    static std::atomic<int> number{0};
    const int64_t many = (n + PIECE - 1) / PIECE, bytes = many * PIECE * (int64_t)sizeof(Note); const std::string f = tmp + "/notes" + std::to_string(getpid()) + "-" + std::to_string(++number);
    struct statvfs s; const int64_t room = statvfs(tmp.c_str(), &s) == 0 ? (int64_t)s.f_bavail * (int64_t)s.f_frsize : INT64_MAX;
    const std::string why = "This song has " + ::count(n) + " notes. Opening it needs " + sizeText(bytes) + " of free storage for as long as it is open";
    if (room < bytes + (200LL << 20)) throw Fail(why + ", but only " + sizeText(room) + " is free.");
    fd = ::open(f.c_str(), O_RDWR | O_CREAT | O_EXCL, 0600); if (fd < 0) throw Fail("The storage could not be written to.");
    unlink(f.c_str());          // (gone once it is closed)
#ifdef __APPLE__
    fstore_t want = {}; want.fst_flags = F_ALLOCATEALL; want.fst_posmode = F_PEOFPOSMODE; want.fst_length = bytes;
    const bool ok = fcntl(fd, F_PREALLOCATE, &want) != -1 && ftruncate(fd, bytes) == 0;
#else
    const bool ok = posix_fallocate(fd, 0, bytes) == 0;
#endif
    if (!ok) { ::close(fd); throw Fail(why + "."); }
    pieces.resize((size_t)many); used.resize((size_t)many);
}
Notes::~Notes() { pieces.clear(); if (fd >= 0) ::close(fd); }
std::shared_ptr<Notes::Piece> Notes::get(int64_t n) {
    std::lock_guard<std::mutex> l(m); used[n] = ++tick;
    if (pieces[n]) return pieces[n];
    while (open >= 400) {       // (1.2 GB of addresses; who still looks at a piece keeps it)
        size_t old = pieces.size(); for (size_t i = 0; i < pieces.size(); i++) if (pieces[i] && (old == pieces.size() || used[i] < used[old])) old = i;
        pieces[old].reset(); open--;
    }
    void *p = mmap(nullptr, PIECE * sizeof(Note), PROT_READ | PROT_WRITE, MAP_SHARED, fd, n * PIECE * (int64_t)sizeof(Note)); if (p == MAP_FAILED) throw std::bad_alloc();
    pieces[n].reset(new Piece{ (Note *)p, true }); open++; return pieces[n];
}
void NoteView::move(int64_t i) {
    if (n->onDisk()) { const int64_t k = i / Notes::PIECE; keep = n->get(k); lo = k * Notes::PIECE; hi = lo + Notes::PIECE; } else { keep = n->pieces[0]; lo = 0; hi = n->count; }
    base = keep->p;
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
    Track(const File *f, int64_t from, int64_t to, int64_t buffer) : f(f), at(from), end(std::max(from, to)), b((size_t)std::max<int64_t>(64, std::min(buffer, end - from))) { p = e = b.data(); }
    int64_t pos() const { return at - (e - p); }
    void go(int64_t to) { at = to; p = e = b.data(); bad = false; }
    /// Has the next 32 bytes in the buffer, if there are as many.
    void fill() {
        if (e - p >= 32 || at >= end) return;
        const size_t left = (size_t)(e - p); memmove(b.data(), p, left); p = b.data(); e = p + left;
        const int64_t want = std::min<int64_t>((int64_t)(b.size() - left), end - at), got = f->read(at, b.data() + left, want); e += got; at += got; if (got < want) end = at;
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
/// The tracks merged by tick, then track.
struct Events::Merge {
    std::vector<Track> t; std::vector<int> q;
    explicit Merge(const Song &s) { const int64_t buffer = std::max<int64_t>(512, std::min<int64_t>(1 << 19, (48LL << 20) / std::max<size_t>(1, s.spans.size()))); t.reserve(s.spans.size()); for (auto &x : s.spans) t.emplace_back(s.file.get(), x.from, x.to, buffer); }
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
        Found f = unpackSong(path, tmp, t); auto s = std::make_shared<Song>(); s->name = f.name; s->file = f.file;
        Told u = t; if (!u.at) u.at = [](const std::string &, int) { return true; };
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

    // --- pass 1, the tracks side by side: counts, and the tempos
    struct Change { int64_t tick; int track, type, value; }; struct Counts { int64_t events = 0, key[128] = {}; };
    std::vector<Change> changes; std::vector<uint16_t> used(tracks); Counts all; int64_t lastTick = 0; std::mutex m; std::atomic<int64_t> done{0}; std::atomic<bool> stop{false}; std::exception_ptr bad;
    const std::string counting = "Counting notes", reading = "Reading notes";
    auto say = [&](const std::string &s, int64_t a, int64_t b) { return t.at(s, (int)(a * 100.0 / std::max<int64_t>(1, b))); };
    const std::thread::id me = std::this_thread::get_id();
    {
        Crew crew(std::max(1, std::min(8, (int)std::thread::hardware_concurrency())));
        crew.run(tracks, [&](int i) {
            if (stop) return;
            try {
                Events::Track k(file.get(), spans[i].from, spans[i].to, 1 << 20); std::unique_ptr<Counts> c(new Counts); std::vector<Change> mine; uint16_t u = 0; int spin = 0; int64_t was = spans[i].from;
                while (k.delta()) {
                    const int e = k.event(); if (e < 0) break;
                    if (e == 1) { c->events++; if ((k.status & 0xF0) == 0x90 && k.d2 > 0) { c->key[k.d1]++; u |= 1 << (k.status & 15); } }
                    else if (e == 2) mine.push_back({ k.tick, i, k.status, k.d1 });
                    if ((++spin & 0x3FFFF) == 0) { const int64_t p = k.pos(); done += p - was; was = p; if (stop || (std::this_thread::get_id() == me && !say(counting, done, size))) { stop = true; return; } }
                }
                done += spans[i].to - was;
                std::lock_guard<std::mutex> l(m);
                all.events += c->events; for (int x = 0; x < 128; x++) all.key[x] += c->key[x];
                used[i] = u; lastTick = std::max(lastTick, k.tick); changes.insert(changes.end(), mine.begin(), mine.end());
            } catch (...) { std::lock_guard<std::mutex> l(m); bad = std::current_exception(); stop = true; }
            if (std::this_thread::get_id() == me && !say(counting, done, size)) stop = true;
        });
    }
    if (bad) std::rethrow_exception(bad);
    if (stop) throw Cancelled();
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
    note.reset(new Notes(notes, tmp, memory));

    // --- pass 2: the notes, in order
    while (notes >> shift > 8000000) shift++;
    for (int k = 0; k < 128; k++) blockAt[k + 1] = blockAt[k] + ((keyAt[k + 1] - keyAt[k] + (1LL << shift) - 1) >> shift);
    blockFirst.assign(blockAt[128], 0); blockMax.assign(blockAt[128], -1); blockPeak.resize(blockAt[128]);
    const int n = (int)(totalUs / bin) + 2, per = bin / unit; begun.assign(n, 0); ended.assign(n, 0); ccs.assign(n, 0);
    std::vector<NoteView> add(128, NoteView(note.get())), end = add; int64_t at[128]; memcpy(at, keyAt, sizeof at);
    std::vector<std::unique_ptr<std::vector<int32_t>>> open((size_t)tracks * 16);        // (each channel's sounding notes by key: the latest, from its key's first; each knows the one before by its end)
    const int64_t apart = std::max<int64_t>(20000, events / std::max<int64_t>(4, std::min<int64_t>(1000, (64LL << 20) / (tracks * 24 + 8400))));
    Events::Merge q(*this); q.start(); std::vector<int32_t> set(16 * 131, -1); int64_t cur = -1, first = -1, us = 0, e = 0, marked = 0; int32_t now = 0; ti = 0;
    auto finish = [&](int key, int64_t i, int32_t v) { int32_t &x = blockMax[blockAt[key] + ((i - keyAt[key]) >> shift)]; x = std::max(x, v); };
    while (!q.q.empty()) {
        Events::Track &k = q.top();
        if (k.tick != cur) {
            cur = k.tick; us = usOf(cur, ti); now = (int32_t)(us / unit);
            if (e - marked >= apart) {
                marked = e; Mark x; x.tick = cur; x.time = now; x.set = set; x.at.resize(tracks, { -1, 0, 0 });
                for (int i : q.q) { const auto &y = q.t[i]; x.at[i] = { y.pos(), y.tick, y.running }; }
                marks.push_back(std::move(x));
            }
        }
        if (k.event() == 1) {
            const int st = k.status, key = k.d1, ch = st & 15, ty = st & 0xF0, tr = q.q[0]; e++;
            if (ty == 0x90 || ty == 0x80) {
                auto &o = open[(size_t)tr * 16 + ch];
                if (ty == 0x90 && k.d2 > 0) {
                    const int64_t i = at[key]++; const int32_t rel = (int32_t)(i - keyAt[key]); if (!o) o.reset(new std::vector<int32_t>(128, -1));
                    if ((rel & ((1 << shift) - 1)) == 0) blockFirst[blockAt[key] + (rel >> shift)] = now;
                    add[key][i] = { now, -2 - (*o)[key], (uint16_t)spans[tr].color[ch], (u8)k.d2, 0 }; (*o)[key] = rel;
                    if (first < 0) first = us;
                } else if (o && (*o)[key] >= 0) {
                    const int64_t i = keyAt[key] + (*o)[key]; Note &x = end[key][i]; (*o)[key] = -2 - x.end; x.end = now; finish(key, i, now);
                    begun[std::min(n - 1, x.start / per)]++; ended[std::min(n - 1, now / per)]++;
                }
            } else { ::note(set, st, key, st | key << 8 | k.d2 << 16); if (ty == 0xB0) ccs[std::min(n - 1, now / per)]++; }
            if ((e & 0x3FFFF) == 0 && !say(reading, e, events)) throw Cancelled();
        }
        q.on();
    }
    for (size_t o = 0; o < open.size(); o++) if (open[o]) for (int key = 0; key < 128; key++) for (int32_t r = (*open[o])[key]; r >= 0; ) { const int64_t i = keyAt[key] + r; Note &x = end[key][i]; r = -2 - x.end; x.end = x.start - 1; finish(key, i, x.end); }
    for (int k = 0; k < 128; k++) { int32_t peak = -1; for (int64_t b = blockAt[k]; b < blockAt[k + 1]; b++) blockPeak[b] = peak = std::max(peak, blockMax[b]); }
    firstNoteUs = std::max<int64_t>(0, first);
    for (int i = 1; i < n; i++) { begun[i] += begun[i - 1]; ended[i] += ended[i - 1]; ccs[i] += ccs[i - 1]; }
    maxNps_.resize(n); maxPoly_.resize(n); const int sec = std::max(1, 1000000 / bin);
    for (int i = 0; i < n; i++) { const int a = (int)(begun[i] - (i >= sec ? begun[i - sec] : 0)), p = (int)(begun[i] - ended[i]); maxNps_[i] = i ? std::max(maxNps_[i - 1], a) : a; maxPoly_[i] = i ? std::max(maxPoly_[i - 1], p) : p; }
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
        const bool good = k.event() == 1; if (good) msg = k.status | k.d1 << 8 | k.d2 << 16;
        m->on(); if (good) return;
    }
    has = false; msg = 0;
}
