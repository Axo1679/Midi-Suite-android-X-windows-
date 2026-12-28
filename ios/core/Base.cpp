#include "Base.h"
#include <cerrno>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

File::File(const std::string &path) : size(0), fd(open(path.c_str(), O_RDONLY)) {
    struct stat s;
    if (fd < 0) throw Fail("The file could not be opened.");
    if (fstat(fd, &s) != 0 || !S_ISREG(s.st_mode)) { close(fd); throw Fail("The file could not be read."); }
    size = s.st_size;
}
File::~File() { close(fd); }
int64_t File::read(int64_t at, void *to, int64_t n) const {
    int64_t have = 0;
    while (have < n) { const ssize_t k = pread(fd, (char *)to + have, (size_t)std::min<int64_t>(n - have, 1 << 30), at + have); if (k < 0 && errno == EINTR) continue; if (k <= 0) break; have += k; }
    return have;
}
Mapped::Mapped(const File &f) : data(nullptr), size(f.size) {
    if (size > 0) { void *p = mmap(nullptr, (size_t)size, PROT_READ, MAP_PRIVATE, f.fd, 0); if (p == MAP_FAILED) throw Fail("The file is too big to be read here."); data = (const u8 *)p; }
}
Mapped::~Mapped() { if (data) munmap((void *)data, (size_t)size); }
int64_t Pieces::whole = 256LL << 20;
Pieces::~Pieces() { for (auto &x : maps) munmap(x.first, x.second); }
const u8 *Pieces::at(int64_t from, int64_t n) {
    if (from < 0 || n < 1 || from + n > size) return nullptr;
    static const int64_t PAGE = sysconf(_SC_PAGESIZE); const bool all = size <= whole; const int64_t a = all ? 0 : from / PAGE * PAGE, b = all ? size : from + n; std::lock_guard<std::mutex> l(m);
    if (all && !maps.empty()) return (const u8 *)maps[0].first + from;
    void *p = mmap(nullptr, (size_t)(b - a), PROT_READ, MAP_PRIVATE, f.fd, (off_t)a); if (p == MAP_FAILED) return nullptr;
    try { maps.push_back({ p, (size_t)(b - a) }); } catch (...) { munmap(p, (size_t)(b - a)); return nullptr; } return (const u8 *)p + (from - a);
}
std::string lower(std::string s) { for (char &c : s) if (c >= 'A' && c <= 'Z') c += 32; return s; }
std::string baseName(const std::string &p) { size_t i = p.find_last_of("/\\"); return i == std::string::npos ? p : p.substr(i + 1); }
std::string sizeText(int64_t n) { const char *u[] = { "B", "KB", "MB", "GB", "TB" }; double v = (double)n; int i = 0; while (v >= 1024 && i < 4) { v /= 1024; i++; } char b[32]; snprintf(b, sizeof b, v < 10 && i > 0 ? "%.1f %s" : "%.0f %s", v, u[i]); return b; }
std::string count(int64_t n) { std::string s = std::to_string(n); for (int i = (int)s.size() - 3; i > (n < 0 ? 1 : 0); i -= 3) s.insert((size_t)i, ","); return s; }
double seconds() {
    struct timespec t;
#ifdef __APPLE__
    clock_gettime(CLOCK_UPTIME_RAW, &t);        // (the clock of the sound output's time stamps)
#else
    clock_gettime(CLOCK_MONOTONIC, &t);
#endif
    return t.tv_sec + t.tv_nsec * 1e-9;
}

std::function<void(bool)> Crew::begin;
Crew::Crew(int n, bool calm) : size(std::max(1, n)) { for (int i = 1; i < size; i++) threads.emplace_back([this, calm] { if (begin) begin(calm); work(); }); }
Crew::~Crew() { { std::lock_guard<std::mutex> l(m); quit = true; } go.notify_all(); for (auto &t : threads) t.join(); }
void Crew::go_on(const std::function<void(int)> &j, int n) { try { for (int i; (i = next.fetch_add(1)) < n; ) j(i); } catch (...) { next = n; std::lock_guard<std::mutex> l(m); if (!bad) bad = std::current_exception(); } }
void Crew::work() {
    uint64_t seen = 0;
    std::unique_lock<std::mutex> l(m);
    while (true) {
        go.wait(l, [&] { return quit || round != seen; });
        if (quit) return;
        seen = round; const auto *j = job; const int n = parts;
        l.unlock();
        go_on(*j, n);
        l.lock();
        if (--busy == 0) done.notify_one();
    }
}
void Crew::run(int n, const std::function<void(int)> &j) {
    if (threads.empty() || n < 2 || alone()) { for (int i = 0; i < n; i++) j(i); return; }
    std::lock_guard<std::mutex> turn(one);      // (one job at a time, whoever calls)
    { std::lock_guard<std::mutex> l(m); job = &j; parts = n; next = 0; busy = (int)threads.size(); round++; }
    go.notify_all();
    go_on(j, n);
    std::unique_lock<std::mutex> l(m); done.wait(l, [&] { return busy == 0; }); if (bad) { std::exception_ptr b; std::swap(b, bad); l.unlock(); std::rethrow_exception(b); }
}
