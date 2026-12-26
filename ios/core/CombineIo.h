// What Combine.cpp and Format2.cpp share: little-endian numbers, a file being written, an SF2's parts.
#pragma once
#include "Combine.h"

namespace combine {
inline int u16(const u8 *b) { return b[0] | b[1] << 8; }
inline int32_t i32(const u8 *b) { return (int32_t)((uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24); }
inline int64_t u32(const u8 *b) { return (uint32_t)i32(b); }
inline int64_t i64(const u8 *b) { return (int64_t)((uint64_t)u32(b) | (uint64_t)u32(b + 4) << 32); }
inline void w16(std::string &s, int v) { s += (char)v; s += (char)(v >> 8); }
inline void w32(std::string &s, int64_t v) { for (int i = 0; i < 4; i++) s += (char)(v >> 8 * i); }
inline int64_t inside(int64_t v, int64_t lo, int64_t hi) { return v < lo ? lo : v > hi ? hi : v; }

class Out {
public:
    explicit Out(const std::string &path); ~Out(); Out(const Out &) = delete;
    int64_t pos() const { return at + (int64_t)buf.size(); } void seek(int64_t p);
    void write(const void *d, int64_t n); void zeros(int64_t n); void put(const std::string &s) { write(s.data(), (int64_t)s.size()); } void id(const char *s) { write(s, (int64_t)strlen(s)); }
    void w8(int v) { const char c = (char)v; write(&c, 1); } void w16(int v) { w(v, 2); } void w32(int64_t v) { w(v, 4); } void w64(int64_t v) { w(v, 8); }
    int64_t copy(const File &f, int64_t from, int64_t n); void read(int64_t from, void *to, int64_t n); void close(); const std::string path;
private:
    void flush(); void w(int64_t v, int n) { char c[8]; for (int i = 0; i < n; i++) c[i] = (char)(v >> 8 * i); write(c, n); }
    enum : int64_t { MOST = 1 << 20 }; std::string buf; int64_t at = 0; int fd;
};
/// The output under another name until it is done; gone if it never is.
struct Temp { const std::string to; Out out; bool ok = false; explicit Temp(const std::string &output); ~Temp(); void done(); };
void need(const File &f, int64_t at, void *to, int64_t n); void checkSpace(const std::string &path, int64_t needed); bool supported(int tag, int bits);
/// Latin-1 up to a zero, as UTF-8; UTF-8 as numbers.
std::string wide(const char *p, size_t n); std::vector<uint32_t> letters(const std::string &s);
struct Sf2 { static const int REC[9]; const std::string path; File file; std::string t[9]; int64_t smpl = 0, smplLength = 0, sm24 = 0, sm24Length = 0; explicit Sf2(const std::string &p); int64_t points() const { return smplLength / 2; } };
std::string infoList(const std::string &name, const std::string &comment, bool v24); std::string pdtaList(const std::string *tables);
}
