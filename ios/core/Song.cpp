#include "Song.h"
#include <cstdlib>
#include <fcntl.h>
#include <sched.h>
#include <sys/statvfs.h>
#include <unistd.h>
#ifdef __APPLE__
#include <TargetConditionals.h>
#if TARGET_OS_IPHONE
#include <os/proc.h>
#endif
#endif

int64_t Song::memory = 1LL << 30, Song::lack = 0; std::atomic<int> Song::paging{AUTO};

// ------------------------------------------------------------------ what Notes.h asks the system for

namespace notes {
void *take(size_t n) { return malloc(n ? n : 1); }
void give(void *p) { free(p); }
i64 diskRead(i64 f, i64 at, void *to, i64 n) { i64 have = 0; while (have < n) { const ssize_t k = pread((int)f, (char *)to + have, (size_t)least<i64>(n - have, 1 << 30), at + have); if (k < 0 && errno == EINTR) continue; if (k <= 0) break; have += k; } return have; }
bool diskWrite(i64 f, i64 at, const void *p, i64 n) { for (i64 done = 0; done < n; ) { const ssize_t k = pwrite((int)f, (const char *)p + done, (size_t)(n - done), at + done); if (k < 0 && errno == EINTR) continue; if (k <= 0) return false; done += k; } return true; }
i64 diskTemp(const char *folder) {
    static std::atomic<int> number{0}; const std::string f = std::string(folder) + "/notes" + std::to_string(getpid()) + "-" + std::to_string(++number); const int fd = ::open(f.c_str(), O_RDWR | O_CREAT | O_EXCL, 0600); if (fd < 0) return -1; unlink(f.c_str());      // (gone once it is closed)
#ifdef F_NOCACHE
    fcntl(fd, F_NOCACHE, 1);        // (what is needed of it is kept by Pages: the system shall not hold it in memory as well)
#endif
    return fd;
}
void diskClose(i64 f) { ::close((int)f); }
i64 diskLeft(const char *folder) { struct statvfs v; return statvfs(folder, &v) == 0 ? (i64)v.f_bavail * (i64)v.f_frsize : INT64_MAX; }
i64 memoryLeft() {
#if defined(__APPLE__) && TARGET_OS_IPHONE && !TARGET_OS_SIMULATOR
    if (__builtin_available(iOS 13.0, *)) { const i64 n = (i64)os_proc_available_memory(); if (n > 0) return n; }
#endif
    return INT64_MAX;
}
void rest() { sched_yield(); }
}

// ------------------------------------------------------------------ opening

Song::~Song() { rest(); }
void Song::rest() { if (!fetcher.joinable()) return; notes::put(over, true); fetcher.join(); over = false; }
std::shared_ptr<Song> Song::load(const std::string &path, const std::string &tmp, const Told &t) {
    try {
        if (t.how) t.how->begin(Loading::READ, 0);
        Found f = unpackSong(path, tmp, t); auto s = std::make_shared<Song>(); s->name = f.name; s->file = f.file; s->tmp = tmp;
        Told u = t; if (!u.at) u.at = [](const std::string &, int) { return true; }; if (!u.how) u.how = std::make_shared<Loading>();
        s->read(u); return s;
    } catch (const std::bad_alloc &) { throw Fail("There is not enough free memory to open this song. Close other apps and try again."); }
    catch (const std::length_error &) { throw Fail("There is not enough free memory to open this song. Close other apps and try again."); }
}
void Song::read(const Told &t) {
    using notes::Reader; using notes::get; Loading &how = *t.how; const int64_t size = file->size; std::unique_ptr<Reader> own(new Reader); Reader &r = *own;
    r.s = &all; r.file = file->fd; r.size = size; r.folder = tmp.c_str(); r.cores = size < 1 << 20 ? 1 : std::max(1, std::min(16, (int)std::thread::hardware_concurrency())); r.memory = paging == ALWAYS ? 0 : paging == NEVER ? INT64_MAX : memory; r.lack = paging == NEVER ? 0 : lack; r.buffers = std::max<int64_t>(8 << 20, std::min<int64_t>(48 << 20, notes::memoryLeft() / 24));
    const auto check = [&] {
        if (!r.error) return; const int64_t left = notes::diskLeft(tmp.c_str());
        switch (r.error) {
            case Reader::NOT_MIDI: throw Fail("This is not a MIDI file."); case Reader::DAMAGED: throw Fail("This MIDI file is damaged."); case Reader::NO_TRACKS: throw Fail("This MIDI file has no tracks."); case Reader::MEMORY: throw std::bad_alloc(); case Reader::NO_FILE: throw Fail("The storage could not be written to."); case Reader::LARGE: throw Fail("This song is larger than can be opened."); case Reader::UNREADABLE: throw Fail("The file could not be read.");
            default: throw Fail(left < 200LL << 20 ? "This song has " + count(r.ons) + " notes, and its page file needs more free storage than there is (" + sizeText(left) + " is free)." : "The page file could not be written: the storage may be full.");
        }
    };
    const std::string stages[] = { "Reading the file", "Counting notes", "Loading notes" }; int stage = 0; int64_t *done = &r.pulled, full = size;
    const auto tell = [&] {
        how.events = get(r.events); how.notes = get(r.ons); how.tracksDone = get(r.tracksDone); how.paged = get(all.paged); if (stage == 0) how.done[Loading::READ] = get(r.pulled); else if (stage == 1) how.done[Loading::COUNT] = get(r.counted); else { how.done[Loading::BUILD] = get(r.built); how.done[Loading::PAIR] = get(r.placed); }
        if (!get(r.stop) && !t.at(stages[stage], (int)std::min<int64_t>(100, get(*done) * 100 / std::max<int64_t>(1, full)))) notes::put(r.stop, true);
    };
    // (each: a job for all threads at once, while this one tells how far they are)
    const auto each = [&](void (Reader::*job)(int), int threads) {
        notes::put(r.next, (notes::i64)0); if (threads < 2) (r.*job)(0);
        else { std::mutex m; std::condition_variable over; int busy = threads; std::vector<std::thread> l; for (int i = 0; i < threads; i++) l.emplace_back([&, i] { if (Crew::begin) Crew::begin(true); (r.*job)(i); std::lock_guard<std::mutex> k(m); if (--busy == 0) over.notify_one(); }); { std::unique_lock<std::mutex> k(m); while (!over.wait_for(k, std::chrono::milliseconds(16), [&] { return busy == 0; })) { k.unlock(); tell(); k.lock(); } } for (auto &x : l) x.join(); }
        tell(); check(); if (get(r.stop)) throw Cancelled();
    };
    const auto alone = [&](bool ok) { if (!ok) { check(); throw Cancelled(); } };
    alone(r.open()); alone(r.room()); how.tracks = all.tracks; how.unpacked = 0;
    if (r.mine) { how.begin(Loading::READ, size); each(&Reader::pull, std::min(4, r.cores)); r.whole = r.mine; } how.end(Loading::READ);
    stage = 1; done = &r.counted; how.begin(Loading::COUNT, size); each(&Reader::count, r.cores); how.end(Loading::COUNT);
    how.begin(Loading::MERGE, 3); alone(r.plan()); how.end(Loading::MERGE); stage = 2; done = &r.placed; full = all.events; how.begin(Loading::BUILD, std::max<int64_t>(1, all.events)); how.begin(Loading::PAIR, std::max<int64_t>(1, all.events)); each(&Reader::build, r.cores); how.end(Loading::BUILD); how.end(Loading::PAIR);
    how.begin(Loading::FINISH, 1); alone(r.join()); each(&Reader::patch, r.cores); alone(r.finish());
    // --- what the others want to know of it
    unit = (int)all.clock.unit; bin = all.bin; tracks = all.tracks; division = all.division; format = all.format; colors = all.colors; minNote = all.minNote; maxNote = all.maxNote; notes = all.notes; events = all.events; totalUs = all.totalUs; firstNoteUs = all.firstNoteUs; how.notes = notes; how.events = events;
    tempoTick.assign(1, 0); tempoUs.assign(1, 0); tempo.assign(1, 500000); int p = 0; for (int64_t i = 0; i < all.change.n; i++) { const auto &c = all.change.a[i]; p = all.clock.find(c.tick, p); const int64_t us = all.clock.us(c.tick, p); if (c.type == 0x51) { tempoTick.push_back(c.tick); tempoUs.push_back(us); tempo.push_back(c.value); } else { signTick.push_back(c.tick); signUs.push_back(us); sign.push_back(c.value); } } all.change.free();
    if (r.mine && size <= 4 << 20) { whole.assign(r.mine, r.mine + size); file.reset(); }       // (a small one is kept; of the others what is played is read from the file)
    fetch(); how.end(Loading::FINISH);
}
/// With a page file: its thread, which has ready what the pictures show next.
void Song::fetch() {
    if (!all.paged || fetcher.joinable()) return;
    all.pages.make(&all, std::max<int64_t>(8 << 20, std::min<int64_t>(96 << 20, memory / 8)));
    fetcher = std::thread([this] { if (Crew::begin) Crew::begin(true); while (!notes::get(over)) { const int64_t us = eye, span = reach; if (span > 0) { const auto at = [&](int64_t t) { return (int32_t)std::max<int64_t>(-1, std::min<int64_t>(INT32_MAX, t / unit)); }; all.pages.ahead(at(us), at(us + span + 3000000), over); } usleep(30000); } });
}
void Song::less() {
    all.pages.less(16 << 20); if (notes::get(all.held) < 64 << 20 || moving.exchange(true)) return;        // (another is at it already)
    notes::Score::Moved m = all.copy(all.held / 2, tmp.c_str(), over);      // (all others go on meanwhile; only then they wait, for a moment)
    if (m.at) { rest(); { std::unique_lock<std::shared_mutex> l(looking); all.swap(m); } all.drop(m); fetch(); } moving = false;
}
