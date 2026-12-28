// What every part uses: errors, files in memory, worker threads. No Apple code here: core/ also builds and is tested on Linux.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

typedef uint8_t u8;
typedef std::vector<u8> Bytes;

/// An error to be shown as it is.
struct Fail : std::runtime_error { using std::runtime_error::runtime_error; };
struct Cancelled : std::exception {};

/// An open file. It stays readable while this lives, even when it is deleted.
class File {
public:
    explicit File(const std::string &path);
    ~File();
    File(const File &) = delete;
    /// Up to n bytes from position at; fewer at the end, or where the storage is gone.
    int64_t read(int64_t at, void *to, int64_t n) const;
    int64_t size; int fd;
};
/// A file's bytes, mapped: the system reads what is used and drops it when memory is short.
class Mapped {
public:
    explicit Mapped(const std::string &path) : Mapped(File(path)) {}
    explicit Mapped(const File &f);
    ~Mapped();
    Mapped(const Mapped &) = delete;
    const u8 *data; int64_t size;
};
/// The same, but a large file only a part at a time, as it is asked for: an app has only so much address space, on newer iPadOS versions very little.
class Pieces {
public:
    explicit Pieces(const std::string &path) : f(path), size(f.size) {}
    ~Pieces();
    /// n bytes from at on, there for as long as this lives; null: they can't be had.
    const u8 *at(int64_t at, int64_t n);
    const File f; const int64_t size;
    /// Files up to this size are mapped at once.
    static int64_t whole;
private:
    std::mutex m; std::vector<std::pair<void *, size_t>> maps;
};
std::string lower(std::string s);
std::string baseName(const std::string &path);

/// Threads that share out work; the caller takes part. What goes wrong in one of them is thrown where run was called.
class Crew {
public:
    /// calm: for work that may wait, behind the picture.
    explicit Crew(int threads, bool calm = false);
    ~Crew();
    void run(int parts, const std::function<void(int)> &job);
    const int size;
    /// Run by each thread as it starts: gives it the right priority.
    static std::function<void(bool calm)> begin;
    /// True for a thread that does all of its frames' work itself: others are at other frames.
    static bool &alone() { static thread_local bool a = false; return a; }
private:
    void work();
    std::vector<std::thread> threads; std::mutex m, one; std::condition_variable go, done;
    const std::function<void(int)> *job = nullptr; int parts = 0, busy = 0; std::atomic<int> next{0}; uint64_t round = 0; bool quit = false; std::exception_ptr bad; void go_on(const std::function<void(int)> &j, int n);
};
/// 1.5 GB
std::string sizeText(int64_t bytes);
/// 1,234,567
std::string count(int64_t n);
/// Seconds on a clock that only goes forward.
double seconds();
