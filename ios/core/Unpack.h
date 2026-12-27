// Songs in .xz, .gz and .zip, in one another as often as it takes.
#pragma once
#include "Base.h"

/// How far a song's loading is; written by the loader's threads, read by the window that shows it.
struct Loading {
    enum { READ, COUNT, MERGE, BUILD, PAIR, FINISH, STAGES }; static const char *const NAMES[STAGES];
    std::atomic<double> from[STAGES] = {}, to[STAGES] = {}; std::atomic<int64_t> done[STAGES] = {}, total[STAGES] = {};      // (times: seconds(); 0: not yet)
    std::atomic<int64_t> notes{0}, events{0}, tracksDone{0}, tracks{0}, unpacked{0}, unpackAll{0}, paged{0}; const double started = seconds();      // (unpacked: bytes so far, of a compressed file; unpackAll: how many it will be, 0: not known; paged: the page file's size)
    void begin(int i, int64_t all) { total[i] = all; double z = 0; from[i].compare_exchange_strong(z, seconds()); }
    void end(int i) { const double now = seconds(); double z = 0; from[i].compare_exchange_strong(z, now); done[i] = std::max<int64_t>(1, total[i]); z = 0; to[i].compare_exchange_strong(z, now); }
    bool begun(int i) const { return from[i] != 0; } bool ended(int i) const { return to[i] != 0; }
    double part(int i) const { const int64_t a = total[i]; if (i == READ && unpacked > 0 && unpackAll > 0) return std::min(1.0, unpacked / (double)unpackAll); return ended(i) ? 1 : !begun(i) || a <= 0 ? 0 : std::min(1.0, done[i] / (double)a); }
    double secs(int i) const { const double a = from[i], b = to[i]; return a == 0 ? 0 : (b == 0 ? seconds() : b) - a; }
    /// The first stage that is under way; STAGES when all are done.
    int stage() const { int i = 0; while (i < STAGES && ended(i)) i++; return i; }
    double overall() const { static const double W[STAGES] = { 0, 0.30, 0.10, 0.25, 0.30, 0.05 }; double d = 0; for (int i = 0; i < STAGES; i++) d += W[i] * part(i); return d; }
};
struct Told {
    std::function<bool(const std::string &stage, int percent)> at;      // false: stop
    std::function<int(const std::vector<std::string> &names)> choose;   // which song of an archive; -1: none
    std::shared_ptr<Loading> how;       // is told how far it is; may be none
};
struct Found { std::shared_ptr<File> file; std::string name; };
Found unpackSong(const std::string &path, const std::string &tmp, const Told &t);
/// An .xz file's contents, to out.
void unxz(const u8 *d, int64_t n, const std::function<void(const u8 *, size_t)> &out);
namespace notes { struct Unpack; }
/// A 7z or rar archive over its bytes.
struct Packed {
    std::vector<std::string> names; virtual ~Packed() {}
    /// crc: what it has to be, where checked.
    virtual void write(size_t item, const std::function<void(const u8 *, size_t)> &out, uint32_t *crc, bool *checked) = 0;
    /// Where it is one xz's kind of stream: says in u where that lies in the archive's file and what is wanted of it. False: it is packed in another way.
    virtual bool plain(size_t, notes::Unpack &, uint32_t *, bool *) const { return false; }
};
std::unique_ptr<Packed> openPacked(const u8 *d, int64_t n);
void unbz2(const u8 *d, int64_t n, const std::function<void(const u8 *, size_t)> &out);
