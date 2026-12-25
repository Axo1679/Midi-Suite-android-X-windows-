// Songs in .xz, .gz and .zip, in one another as often as it takes.
#pragma once
#include "Base.h"

struct Told {
    std::function<bool(const std::string &stage, int percent)> at;      // false: stop
    std::function<int(const std::vector<std::string> &names)> choose;   // which song of an archive; -1: none
};
struct Found { std::shared_ptr<File> file; std::string name; };
Found unpackSong(const std::string &path, const std::string &tmp, const Told &t);
/// An .xz file's contents, to out.
void unxz(const u8 *d, int64_t n, const std::function<void(const u8 *, size_t)> &out);
