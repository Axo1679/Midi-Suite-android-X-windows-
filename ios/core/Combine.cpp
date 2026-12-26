#include "Combine.h"
#include "CombineIo.h"
#include <set>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include <fcntl.h>

namespace combine {
// ------------------------------------------------------------------ names, numbers, files

std::string number(double v, int least, int most, bool plus) {
    const bool less = std::signbit(v); char b[400]; snprintf(b, sizeof b, "%.40f", std::fabs(v)); std::string s = b; const size_t dot = s.find('.'); std::string d = s.substr(0, dot) + s.substr(dot + 1, (size_t)most);
    if (s[dot + 1 + (size_t)most] >= '5') { size_t i = d.size(); while (i > 0 && d[i - 1] == '9') d[--i] = '0'; if (i > 0) d[i - 1]++; else d = "1" + d; }      // (halves away from zero)
    std::string w = d.substr(0, d.size() - (size_t)most), f = d.substr(d.size() - (size_t)most); while ((int)f.size() > least && f.back() == '0') f.pop_back();
    s = (less ? "-" : plus ? "+" : "") + w + (f.empty() ? "" : "." + f); return s == "-0" ? "0" : s;
}
std::string size(int64_t bytes) { static const char *const U[] = { "B", "KB", "MB", "GB" }; double v = (double)bytes; int i = 0; while (v >= 1024 && i < 3) { v /= 1024; i++; } return number(v, 0, 1) + " " + U[i]; }
static size_t dotAt(const std::string &n) { return n.rfind('.'); }
std::string stem(const std::string &path) { const std::string n = baseName(path); const size_t d = dotAt(n); return d == std::string::npos ? n : n.substr(0, d); }
std::string ext(const std::string &path) { const std::string n = baseName(path); const size_t d = dotAt(n); return d == std::string::npos || d + 1 == n.size() ? "" : n.substr(d); }
bool isFile(const std::string &p) { struct stat s; return stat(p.c_str(), &s) == 0 && S_ISREG(s.st_mode); }
int64_t fileSize(const std::string &p) { struct stat s; return stat(p.c_str(), &s) == 0 ? (int64_t)s.st_size : 0; }
static std::string full(const std::string &p) {
    std::string a = p; if (a.empty() || a[0] != '/') { char b[4096]; a = std::string(getcwd(b, sizeof b) ? b : "") + "/" + a; }
    std::vector<std::string> o; for (size_t i = 0; i < a.size(); ) { size_t e = a.find('/', i); if (e == std::string::npos) e = a.size(); const std::string s = a.substr(i, e - i); if (s == "..") { if (!o.empty()) o.pop_back(); } else if (!s.empty() && s != ".") o.push_back(s); i = e + 1; }
    std::string r; for (auto &s : o) r += "/" + s; return r.empty() ? "/" : r;
}
std::string folder(const std::string &path) { const std::string f = full(path); const size_t i = f.rfind('/'); return i == 0 ? "/" : f.substr(0, i); }
static std::string slashes(std::string s) { std::replace(s.begin(), s.end(), '\\', '/'); return s; }
static bool rooted(const std::string &p) { return !p.empty() && p[0] == '/'; }
static std::string resolve(const std::string &base, std::string v) { v = slashes(v); return rooted(v) ? v : full(base + "/" + v); }
static std::vector<std::string> parts(const std::string &p) { std::vector<std::string> o; const std::string f = full(p); for (size_t i = 1; i < f.size(); ) { size_t e = f.find('/', i); if (e == std::string::npos) e = f.size(); o.push_back(f.substr(i, e - i)); i = e + 1; } return o; }
static std::string relative(const std::string &from, const std::string &to) {
    auto a = parts(from), b = parts(to); size_t i = 0; while (i < a.size() && i < b.size() && a[i] == b[i]) i++;
    std::string s; for (size_t k = i; k < a.size(); k++) s += s.empty() ? ".." : "/.."; for (size_t k = i; k < b.size(); k++) s += (s.empty() ? "" : "/") + b[k]; return s.empty() ? "." : s;
}
static std::string prefixOf(const std::string &out, const std::string &src) { const std::string r = relative(out, src); return r == "." ? "" : r + "/"; }
static std::vector<std::string> linesOf(const std::string &path) {
    File f(path); std::string s((size_t)f.size, 0); s.resize((size_t)std::max<int64_t>(0, f.read(0, &s[0], f.size))); if (s.compare(0, 3, "\xEF\xBB\xBF") == 0) s.erase(0, 3);
    std::vector<std::string> o; std::string cur; bool any = false; for (size_t i = 0; i < s.size(); i++) { any = true; if (s[i] == '\r' || s[i] == '\n') { if (s[i] == '\r' && i + 1 < s.size() && s[i + 1] == '\n') i++; o.push_back(cur); cur.clear(); any = false; } else cur += s[i]; }
    if (any) o.push_back(cur);
    return o;
}
static void writeText(const std::string &path, const std::string &t) { Out o(path); o.write(t.data(), (int64_t)t.size()); o.close(); }
static void makeFolder(const std::string &p) { std::string at; for (auto &s : parts(p)) { at += "/" + s; mkdir(at.c_str(), 0755); } }

// ------------------------------------------------------------------ a file being written

Out::Out(const std::string &p) : path(p) { fd = ::open(p.c_str(), O_RDWR | O_CREAT | O_TRUNC, 0644); if (fd < 0) throw Fail("Couldn't write " + p); buf.reserve(MOST); }
Out::~Out() { if (fd >= 0) ::close(fd); }
void Out::flush() { const char *p = buf.data(); int64_t n = (int64_t)buf.size(); while (n > 0) { const ssize_t k = pwrite(fd, p, (size_t)std::min<int64_t>(n, 1 << 30), (off_t)at); if (k <= 0) throw Fail("Couldn't write " + path + ": the storage is full or not there any more."); p += k; n -= k; at += k; } buf.clear(); }
void Out::write(const void *d, int64_t n) { if ((int64_t)buf.size() + n > MOST) flush(); if (n > MOST) { const char *p = (const char *)d; while (n > 0) { const int64_t k = std::min<int64_t>(n, MOST); buf.append(p, (size_t)k); flush(); p += k; n -= k; } } else buf.append((const char *)d, (size_t)n); }
void Out::zeros(int64_t n) { static const char Z[4096] = { 0 }; while (n > 0) { const int64_t k = std::min<int64_t>(n, 4096); write(Z, k); n -= k; } }
void Out::seek(int64_t p) { flush(); at = p; }
void Out::read(int64_t from, void *to, int64_t n) { flush(); char *p = (char *)to; while (n > 0) { const ssize_t k = pread(fd, p, (size_t)std::min<int64_t>(n, 1 << 30), (off_t)from); if (k <= 0) throw Fail("File ended early (truncated?)."); p += k; from += k; n -= k; } }
void Out::close() { flush(); const int f = fd; fd = -1; if (::close(f) != 0) throw Fail("Couldn't write " + path); }
int64_t Out::copy(const File &f, int64_t from, int64_t n) { std::vector<char> b(1 << 20); for (int64_t left = n; left > 0; ) { const int64_t k = std::min<int64_t>(left, (int64_t)b.size()); need(f, from, b.data(), k); write(b.data(), k); from += k; left -= k; } return n; }
Temp::Temp(const std::string &output) : to(output), out(output + ".tmp") {}
Temp::~Temp() { if (!ok) unlink(out.path.c_str()); }
void Temp::done() { out.close(); if (rename(out.path.c_str(), to.c_str()) != 0) throw Fail("Couldn't write " + to); ok = true; }
void need(const File &f, int64_t at, void *to, int64_t n) { if (f.read(at, to, n) < n) throw Fail("File ended early (truncated?)."); }
void checkSpace(const std::string &path, int64_t needed) {
    struct statvfs s; if (statvfs(folder(path).c_str(), &s) != 0) return;
    const int64_t room = (int64_t)s.f_bavail * (int64_t)s.f_frsize; if (room > 0 && room < needed + (64LL << 20)) throw Fail("Not enough free storage: this needs " + size(needed) + " but only " + size(room) + " is free.");
}
std::string wide(const char *p, size_t n) { std::string s; for (size_t i = 0; i < n && p[i]; i++) { const u8 c = (u8)p[i]; if (c < 128) s += (char)c; else { s += (char)(0xC0 | c >> 6); s += (char)(0x80 | (c & 63)); } } return s; }
std::vector<uint32_t> letters(const std::string &s) {
    std::vector<uint32_t> o; for (size_t i = 0; i < s.size(); ) { const u8 c = (u8)s[i]; const int n = c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1; uint32_t v = n == 1 ? c : c & (0xFF >> (n + 1)); for (int k = 1; k < n && i + (size_t)k < s.size(); k++) v = v << 6 | ((u8)s[i + (size_t)k] & 63); o.push_back(c >= 0x80 && n == 1 ? 0xFFFD : v); i += (size_t)n; }
    return o;
}
static std::string latin(const std::string &s) { std::string o; for (uint32_t c : letters(s)) o += c < 256 ? (char)c : '?'; return o; }

// ------------------------------------------------------------------ an SF2's parts

Sf2::Sf2(const std::string &p) : path(p), file(p) {
    const int64_t len = file.size; const std::string me = baseName(p); u8 h[12] = { 0 };
    if (len < 12 || (need(file, 0, h, 12), memcmp(h, "RIFF", 4))) throw Fail(me + ": not a RIFF file.");
    if (memcmp(h + 8, "sfbk", 4)) throw Fail(me + ": not a SoundFont 2 file.");
    static const char *const ID[9] = { "phdr", "pbag", "pmod", "pgen", "inst", "ibag", "imod", "igen", "shdr" }; bool got = false;
    for (int64_t at = 12; at + 8 <= len; ) {
        u8 c[12] = { 0 }; need(file, at, c, 8); const int64_t n = u32(c + 4), start = at + 8, end = std::min(start + n, len);
        if (!memcmp(c, "LIST", 4) && n >= 4) {
            file.read(start, c + 8, 4); const bool audio = !memcmp(c + 8, "sdta", 4), tables = !memcmp(c + 8, "pdta", 4); got = got || tables;
            if (audio || tables) for (int64_t a = start + 4; a + 8 <= end; ) {
                u8 k[8]; need(file, a, k, 8); const int64_t m = u32(k + 4), s = a + 8;
                if (audio && !memcmp(k, "smpl", 4)) { smpl = s; smplLength = m; } else if (audio && !memcmp(k, "sm24", 4)) { sm24 = s; sm24Length = m; }
                if (tables) for (int i = 0; i < 9; i++) if (!memcmp(k, ID[i], 4)) { const int64_t z = std::max<int64_t>(0, std::min(m, len - s)); t[i].assign((size_t)z, 0); need(file, s, &t[i][0], z); }
                a = s + m + (m & 1);
            }
        }
        at = std::min(start + n + (n & 1), len);
    }
    if (!got) throw Fail(me + ": no preset data found.");
    if (smplLength == 0) throw Fail(me + ": no sample data (SF3/ROM-only banks aren't supported).");
    for (int i = 0; i < 9; i++) if ((int)t[i].size() < REC[i] || (int)(t[i].size() % (size_t)REC[i]) != 0) throw Fail(me + ": '" + ID[i] + "' chunk is missing or damaged.");
}
const int Sf2::REC[9] = { 38, 4, 10, 4, 22, 4, 10, 4, 46 };

static void chunk(std::string &s, const char *id, const std::string &d) { s += id; w32(s, (int64_t)d.size()); s += d; if (d.size() & 1) s += '\0'; }
static std::string wrap(const char *type, const std::string &body) { std::string s = "LIST"; w32(s, (int64_t)body.size() + 4); return s + type + body; }
static std::string zstr(const std::string &s, size_t max) { std::string b = latin(s); if (b.size() > max) b.resize(max); b += '\0'; if (b.size() & 1) b += '\0'; return b; }
static std::string trim(const std::string &s) { size_t a = 0, b = s.size(); while (a < b && (u8)s[a] <= ' ') a++; while (b > a && (u8)s[b - 1] <= ' ') b--; return s.substr(a, b - a); }
std::string infoList(const std::string &name, const std::string &comment, bool v24) {
    std::string b; chunk(b, "ifil", std::string("\2\0", 2) + (char)(v24 ? 4 : 1) + '\0'); chunk(b, "isng", zstr("EMU8000", 255)); chunk(b, "INAM", zstr(trim(name).empty() ? "Combined Bank" : name, 255)); chunk(b, "ICMT", zstr(comment, 65000)); chunk(b, "ISFT", zstr("Soundfont Combiner", 255)); return wrap("INFO", b);
}
std::string pdtaList(const std::string *t) { static const char *const ID[9] = { "phdr", "pbag", "pmod", "pgen", "inst", "ibag", "imod", "igen", "shdr" }; std::string b; for (int i = 0; i < 9; i++) chunk(b, ID[i], t[i]); return wrap("pdta", b); }

// ------------------------------------------------------------------ Combine: SF2

enum { PHDR, PBAG, PMOD, PGEN, INST, IBAG, IMOD, IGEN, SHDR };
static int g16(const std::string &b, size_t o) { return u16((const u8 *)&b[o]); }
static void p16(std::string &b, size_t o, int v) { b[o] = (char)v; b[o + 1] = (char)(v >> 8); }
/// Adds initialAttenuation to every preset's global zone, creating one where there is none.
static void attenuate(Sf2 &f, int cB) {
    std::string *t = f.t; const int presets = (int)t[PHDR].size() / 38 - 1, old = (int)t[PBAG].size() / 4; std::string phdr = t[PHDR], bags, gens; const std::string &pbag = t[PBAG], &pgen = t[PGEN];
    auto at = [&](const std::string &b, int64_t o) { if (o < 0 || o + 2 > (int64_t)b.size()) throw Fail(baseName(f.path) + ": the preset tables are damaged."); return g16(b, (size_t)o); };
    for (int p = 0; p < presets; p++) {
        const int first = at(t[PHDR], p * 38 + 24), last = at(t[PHDR], (p + 1) * 38 + 24); p16(phdr, (size_t)p * 38 + 24, (int)bags.size() / 4); if (last <= first) continue;
        const int g0 = at(pbag, first * 4), g1 = at(pbag, (first + 1) * 4); bool global = true; for (int g = g0; g < g1; g++) if (at(pgen, g * 4) == 41) { global = false; break; }
        if (!global) { w16(bags, (int)gens.size() / 4); w16(bags, at(pbag, first * 4 + 2)); w16(gens, 48); w16(gens, cB); }
        for (int z = first; z < last; z++) {
            const int gs = at(pbag, z * 4), ge = at(pbag, (z + 1) * 4); w16(bags, (int)gens.size() / 4); w16(bags, at(pbag, z * 4 + 2)); bool found = false;
            for (int g = gs; g < ge; g++) { const int oper = at(pgen, g * 4); int amt = (int16_t)at(pgen, g * 4 + 2); if (z == first && global && oper == 48) { amt = std::max(0, std::min(1440, amt + cB)); found = true; } w16(gens, oper); w16(gens, amt); }
            if (z == first && global && !found) { w16(gens, 48); w16(gens, cB); }
        }
    }
    const int term = at(pbag, (old - 1) * 4 + 2); p16(phdr, (size_t)presets * 38 + 24, (int)bags.size() / 4); w16(bags, (int)gens.size() / 4); w16(bags, term); gens.append(4, '\0');
    if (bags.size() / 4 > 65535 || gens.size() / 4 - 1 > 65535) throw Fail(baseName(f.path) + ": too many preset zones to apply a level.");
    t[PHDR] = phdr; t[PBAG] = bags; t[PGEN] = gens;
}
static void add16(std::string &b, size_t o, int add) { const int v = g16(b, o) + add; if (v > 65535) throw Fail("Index overflow while merging (bank too large)."); p16(b, o, v); }
static void add32(std::string &b, size_t o, int64_t add) { const int64_t v = u32((const u8 *)&b[o]) + add; if (v > 0xFFFFFFFFLL) throw Fail("Sample offset overflow (bank too large)."); for (int i = 0; i < 4; i++) b[o + (size_t)i] = (char)(v >> 8 * i); }
static void relink(std::string &m, int off) { for (size_t i = 0; i < m.size(); i += 10) { const int dest = g16(m, i + 2); if (dest & 0x8000) { const int x = (dest & 0x7FFF) + off; if (x > 0x7FFF) throw Fail("Modulator index overflow."); p16(m, i + 2, 0x8000 | x); } } }
static std::string last(const char *name, int rec) { std::string s(name); s.resize((size_t)rec, '\0'); return s; }

static std::string volume(std::vector<Sf2 *> files, const std::string &output, const std::string &bankName, bool renumber, const Log &log) {
    std::string out[9]; int n[9] = { 0 }, renumbered = 0; int64_t points = 0; std::set<std::pair<int, int>> used;
    for (Sf2 *f : files) {
        log("Merging " + baseName(f->path) + " ..."); std::string t[9]; for (int i = 0; i < 9; i++) t[i] = f->t[i].substr(0, f->t[i].size() - (size_t)Sf2::REC[i]);
        std::string &phdr = t[PHDR];
        for (size_t i = 0; i < phdr.size(); i += 38) {
            add16(phdr, i + 24, n[PBAG]); int preset = g16(phdr, i + 20), bank = g16(phdr, i + 22);
            if (renumber && used.count({ bank, preset })) {
                int nb = -1, np = 0; for (int p = 0; p < 128 && nb < 0; p++) if (!used.count({ bank, p })) { nb = bank; np = p; }
                if (bank != 128) for (int b = 0; b < 128 && nb < 0; b++) for (int p = 0; p < 128 && nb < 0; p++) if (!used.count({ b, p })) { nb = b; np = p; }      // percussion (bank 128) stays in bank 128
                if (nb < 0) throw Fail("No free preset slot left to renumber into.");
                size_t e = 20; while (e > 0 && !phdr[i + e - 1]) e--;
                log("   '" + wide(&phdr[i], e) + "' " + std::to_string(bank) + ":" + std::to_string(preset) + " was taken -> now " + std::to_string(nb) + ":" + std::to_string(np));
                p16(phdr, i + 20, np); p16(phdr, i + 22, nb); bank = nb; preset = np; renumbered++;
            }
            used.insert({ bank, preset });
        }
        for (size_t i = 0; i < t[PBAG].size(); i += 4) { add16(t[PBAG], i, n[PGEN]); add16(t[PBAG], i + 2, n[PMOD]); }
        relink(t[PMOD], n[PMOD]); for (size_t i = 0; i < t[PGEN].size(); i += 4) if (g16(t[PGEN], i) == 41) add16(t[PGEN], i + 2, n[INST]);
        for (size_t i = 0; i < t[INST].size(); i += 22) add16(t[INST], i + 20, n[IBAG]);
        for (size_t i = 0; i < t[IBAG].size(); i += 4) { add16(t[IBAG], i, n[IGEN]); add16(t[IBAG], i + 2, n[IMOD]); }
        relink(t[IMOD], n[IMOD]); for (size_t i = 0; i < t[IGEN].size(); i += 4) if (g16(t[IGEN], i) == 53) add16(t[IGEN], i + 2, n[SHDR]);
        for (size_t i = 0; i < t[SHDR].size(); i += 46) { for (size_t k = 20; k <= 32; k += 4) add32(t[SHDR], i + k, points); if (g16(t[SHDR], i + 44) & 0x0E) add16(t[SHDR], i + 42, n[SHDR]); }
        for (int i = 0; i < 9; i++) { out[i] += t[i]; n[i] += (int)t[i].size() / Sf2::REC[i]; }
        points += f->points(); for (int i = 1; i < 9; i++) if (n[i] > 65535) throw Fail("Combined bank is too big for one SF2 (a table passed 65535 entries). Turn on auto-split.");
    }
    std::string x = last("EOP", 38); p16(x, 24, n[PBAG]); out[PHDR] += x; w16(out[PBAG], n[PGEN]); w16(out[PBAG], n[PMOD]); out[PMOD].append(10, '\0'); out[PGEN].append(4, '\0');
    x = last("EOI", 22); p16(x, 20, n[IBAG]); out[INST] += x; w16(out[IBAG], n[IGEN]); w16(out[IBAG], n[IMOD]); out[IMOD].append(10, '\0'); out[IGEN].append(4, '\0'); out[SHDR] += last("EOS", 46);
    bool any24 = false; std::string comment = "Combined from: "; for (size_t i = 0; i < files.size(); i++) { any24 = any24 || files[i]->sm24Length > 0; comment += (i ? ", " : "") + baseName(files[i]->path); }
    const std::string info = infoList(bankName, comment, any24), pdta = pdtaList(out); const int64_t smpl = points * 2, sm24 = any24 ? points + (points & 1) : 0, sdta = 4 + 8 + smpl + (any24 ? 8 + sm24 : 0), riff = 4 + (int64_t)info.size() + 8 + sdta + (int64_t)pdta.size();
    if (riff > 0xFFFFFFFFLL) throw Fail("Combined bank would be larger than 4 GB, which one SF2 can't hold. Turn on auto-split.");
    checkSpace(output, riff);
    Temp tmp(output); Out &o = tmp.out; o.id("RIFF"); o.w32(riff); o.id("sfbk"); o.put(info); o.id("LIST"); o.w32(sdta); o.id("sdta"); o.id("smpl"); o.w32(smpl);
    for (Sf2 *f : files) { log("Copying samples from " + baseName(f->path) + " ..."); o.copy(f->file, f->smpl, f->points() * 2); }
    if (any24) { o.id("sm24"); o.w32(sm24); for (Sf2 *f : files) { const int64_t have = std::min(f->sm24Length, f->points()); if (have > 0) o.copy(f->file, f->sm24, have); o.zeros(f->points() - have); } if (points & 1) o.w8(0); }
    o.put(pdta); tmp.done();
    const int64_t len = fileSize(output); const std::string s = len >= 1LL << 30 ? number((double)len / 1073741824.0, 0, 2) + " GB" : number((double)len / 1048576.0, 0, 1) + " MB";
    return "   " + baseName(output) + " (" + s + "): " + std::to_string(files.size()) + " files, " + std::to_string(n[PHDR]) + " presets, " + std::to_string(n[INST]) + " instruments, " + std::to_string(n[SHDR]) + " samples" + (renumbered ? ", " + std::to_string(renumbered) + " renumbered" : "") + (any24 ? ", 24-bit kept" : "");
}
static void few(size_t n) { if (n < 2) throw Fail("Need at least 2 files."); if (n > 10) throw Fail("Maximum is 10 files."); }
std::string mergeSf2(const std::vector<std::string> &in, const std::string &out, const std::string &name, bool renumber, int64_t limit, const std::vector<int> &levels, const Log &log) {
    few(in.size()); std::vector<std::unique_ptr<Sf2>> files; for (auto &p : in) { log("Reading " + baseName(p) + " ..."); files.emplace_back(new Sf2(p)); }
    // SF2 can only attenuate, so every file is turned down relative to the loudest one
    double top = levels.empty() ? 100 : 0; for (int l : levels) top = std::max(top, (double)l); if (top <= 0) top = 100;
    for (size_t i = 0; i < files.size(); i++) {
        const double pct = i < levels.size() ? levels[i] : 100; const int cB = pct <= 0 ? 1440 : (int)std::max(0.0, std::min(1440.0, std::rint(200.0 * std::log10(top / pct))));
        if (cB > 0) { attenuate(*files[i], cB); log("   " + baseName(files[i]->path) + ": level " + number(pct, 0, 0) + "% -> -" + number(cB / 10.0, 0, 1) + " dB"); }
    }
    std::vector<std::vector<Sf2 *>> vols; std::vector<Sf2 *> cur; int64_t smpl = 0, pts = 0, tbl = 0; bool any24 = false; int64_t c[9] = { 0 };
    for (auto &q : files) {
        Sf2 *f = q.get(); if (limit <= 0) { cur.push_back(f); continue; }
        const int64_t p = f->points(); int64_t table = 0; for (auto &x : f->t) table += (int64_t)x.size(); const bool a24 = any24 || f->sm24Length > 0; bool fits = smpl + p * 2 + (a24 ? pts + p : 0) + tbl + table + 65536 <= limit;
        for (int i = 1; i < 9; i++) fits = fits && c[i] + (int64_t)f->t[i].size() / Sf2::REC[i] - 1 <= 65535;
        if (!fits && !cur.empty()) { vols.push_back(cur); cur.clear(); smpl = pts = tbl = 0; any24 = false; memset(c, 0, sizeof c); }
        cur.push_back(f); smpl += p * 2; pts += p; tbl += table; any24 = any24 || f->sm24Length > 0; for (int i = 1; i < 9; i++) c[i] += (int64_t)f->t[i].size() / Sf2::REC[i] - 1;
    }
    vols.push_back(cur); const size_t n = vols.size(); if (n > 1) log("Too big for one SF2 - splitting into " + std::to_string(n) + " files.");
    std::string result = "Done!";
    for (size_t v = 0; v < n; v++) {
        const std::string k = std::to_string(v + 1), m = std::to_string(n); if (n > 1) log("--- Part " + k + " of " + m + " ---");
        result += "\n" + volume(vols[v], n == 1 ? out : folder(out) + "/" + stem(out) + "_part" + k + ext(out), n == 1 ? name : name + " (Part " + k + "/" + m + ")", renumber, log);
    }
    return result;
}

// ------------------------------------------------------------------ SFZ text: the original's patterns, by hand

static bool blank(char c) { return c == ' ' || (c >= 9 && c <= 13); }
static bool letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
static bool digit(char c) { return c >= '0' && c <= '9'; }
/// Whether a value may end at p: before " name=", " <", "//" or the line's end.
static bool over(const std::string &l, size_t p) {
    size_t q = p; while (q < l.size() && blank(l[q])) q++;
    if (q == l.size() || (l[q] == '/' && q + 1 < l.size() && l[q + 1] == '/')) return true;
    if (q == p) return false;
    if (l[q] == '<') return true;
    if (!letter(l[q])) return false;
    while (q < l.size() && (letter(l[q]) || digit(l[q]))) q++;
    return q < l.size() && l[q] == '=';
}
/// The next value after key at from or later: { where, end }; word: key is a whole word's start.
static bool value(const std::string &l, const char *key, bool word, size_t from, size_t &a, size_t &b) {
    const size_t n = strlen(key);
    for (size_t p = l.find(key, from >= n ? from - n : 0); p != std::string::npos; p = l.find(key, p + 1)) {
        a = p + n; if (a < from || a >= l.size() || (word && p > 0 && (letter(l[p - 1]) || digit(l[p - 1])))) continue;
        for (b = a + 1; !over(l, b); b++) {}
        return true;
    }
    return false;
}
static std::string noDefault(const std::string &l) { std::string o; size_t at = 0, a, b; while (value(l, "default_path=", false, at + (at ? 0 : 0), a, b) && a >= 13) { const size_t s = a - 13; if (s < at) break; o += l.substr(at, s - at); at = b; } return o + l.substr(at); }
static std::string defaultPath(const std::vector<std::string> &lines) { std::string d; size_t a, b; for (auto &l : lines) if (value(l, "default_path=", false, 0, a, b)) d = trim(l.substr(a, b - a)); return d; }
static std::string samples(const std::string &l, const std::function<std::string(const std::string &)> &f) { std::string o; size_t at = 0, a, b; while (value(l, "sample=", true, at, a, b)) { o += l.substr(at, a - at) + f(l.substr(a, b - a)); at = b; } return o + l.substr(at); }
static std::string includes(const std::string &l, const std::string &prefix, int &count) {
    const std::string low = lower(l); std::string o; size_t at = 0;
    for (size_t p = 0; (p = low.find("#include", p)) != std::string::npos; ) {
        size_t q = p + 8; const size_t w = q; while (q < l.size() && blank(l[q])) q++;
        const size_t e = q > w && q < l.size() && l[q] == '"' ? l.find('"', q + 1) : std::string::npos; if (e == std::string::npos || e == q + 1) { p++; continue; }
        const std::string inc = l.substr(q + 1, e - q - 1); o += l.substr(at, q + 1 - at); if (rooted(inc)) o += inc; else { count++; o += prefix + slashes(inc); } o += '"'; at = p = e + 1;
    }
    return o + l.substr(at);
}
static std::string volumes(const std::string &l, double db) {
    std::string o; size_t at = 0;
    for (size_t p = 0; (p = l.find("volume=", p)) != std::string::npos; ) {
        size_t a = p + 7, e = a; if (p > 0 && (letter(l[p - 1]) || digit(l[p - 1]))) { p++; continue; }
        if (e < l.size() && l[e] == '-') e++;
        const size_t d = e; while (e < l.size() && digit(l[e])) e++;
        if (e == d) { p++; continue; }
        if (e + 1 < l.size() && l[e] == '.' && digit(l[e + 1])) { e++; while (e < l.size() && digit(l[e])) e++; }
        o += l.substr(at, a - at) + number(std::max(-144.0, std::min(6.0, strtod(l.substr(a, e - a).c_str(), nullptr) + db)), 0, 2); at = p = e;
    }
    return o + l.substr(at);
}
static std::string replaceAll(const std::string &l, const char *what, const std::string &with) { const std::string low = lower(l); std::string o; size_t at = 0, p; const size_t n = strlen(what); while ((p = low.find(what, at)) != std::string::npos) { o += l.substr(at, p - at) + with; at = p + n; } return o + l.substr(at); }

std::string mergeSfz(const std::vector<std::string> &in, const std::string &out, const std::vector<int> &levels, const Log &log) {
    few(in.size()); const std::string outDir = folder(out); makeFolder(outDir); std::string sb = "// Combined by Soundfont Combiner\n// Sample paths point back to the original folders - keep them where they are.\n\n", names; int missing = 0;
    for (size_t fi = 0; fi < in.size(); fi++) {
        const std::string &path = in[fi]; log("Merging " + baseName(path) + " ..."); const double pct = fi < levels.size() ? levels[fi] : 100; double db = pct <= 0 ? -144 : std::max(-144.0, std::min(6.0, 20 * std::log10(pct / 100.0))); if (std::fabs(db) < 0.05) db = 0;
        const std::string dbText = number(db, 0, 2); if (db != 0) log("   level " + number(pct, 0, 0) + "% -> " + dbText + " dB");
        const std::string srcDir = folder(path), prefix = prefixOf(outDir, srcDir); const auto lines = linesOf(path); const std::string def = slashes(defaultPath(lines)); std::string cut = def; while (!cut.empty() && cut.back() == '/') cut.pop_back();
        const std::string sp = def.empty() ? prefix : rooted(def) ? cut + "/" : prefix + cut + "/"; sb += "// ===== " + baseName(path) + " =====\n" + (db != 0 ? "<global> volume=" + dbText : "<global>") + "\n<master>\n<group>\n";
        for (auto &raw : lines) {
            std::string line = noDefault(raw); if (db != 0) line = replaceAll(volumes(line, db), "<global>", "<global> volume=" + dbText);
            line = samples(line, [&](const std::string &g) {
                const std::string v = trim(g); if ((!v.empty() && v[0] == '*') || rooted(v)) return g;
                const std::string res = sp + slashes(v); if (v.find('$') == std::string::npos && !isFile(resolve(outDir, res)) && !isFile(srcDir + "/" + v)) if (missing++ < 5) names += (names.empty() ? "" : ", ") + v;
                return res;
            });
            int k = 0; sb += includes(line, prefix, k) + "\n";
        }
        sb += "\n";
    }
    writeText(out, sb); return "Done! " + std::to_string(in.size()) + " files -> " + baseName(out) + (missing ? "\n   Warning: " + std::to_string(missing) + " sample file(s) were not found, e.g. " + names : "");
}

// ------------------------------------------------------------------ Change bit depth

struct Quantizer {
    const int shift; const int64_t step, half, most; const bool dither; uint32_t rng = 2463534242u;
    Quantizer(int bits, bool d) : shift(32 - bits), step(1LL << shift), half(step >> 1), most((1LL << 31) - step), dither(d && bits < 32) {}
    double rand() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng / 4294967296.0; }
    int32_t go(int32_t v) { int64_t x = v; if (dither) { double r = rand(); r += rand(); x += (int64_t)((r - 1.0) * (double)step); } const int64_t q = ((x + half) >> shift) * step; return (int32_t)(q > most ? most : q < INT32_MIN ? INT32_MIN : q); }
};
bool supported(int tag, int bits) { return (tag == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) || (tag == 3 && (bits == 32 || bits == 64)); }
struct Layout { int64_t so = 0, sl = 0, mo = 0, ml = 0; };
static Layout layout(const File &f) {
    Layout r; const int64_t len = f.size; u8 h[12]; if (len < 12 || (need(f, 0, h, 12), memcmp(h, "RIFF", 4))) throw Fail("Not a RIFF file."); if (memcmp(h + 8, "sfbk", 4)) throw Fail("Not a SoundFont 2 file.");
    for (int64_t at = 12; at + 8 <= len; ) {
        u8 c[12] = { 0 }; need(f, at, c, 8); const int64_t n = u32(c + 4), start = at + 8; f.read(start, c + 8, 4);
        if (!memcmp(c, "LIST", 4) && n >= 4 && !memcmp(c + 8, "sdta", 4)) for (int64_t a = start + 4, end = std::min(start + n, len); a + 8 <= end; ) { u8 k[8]; need(f, a, k, 8); const int64_t m = u32(k + 4); if (!memcmp(k, "smpl", 4)) { r.so = a + 8; r.sl = m; } else if (!memcmp(k, "sm24", 4)) { r.mo = a + 8; r.ml = m; } a += 8 + m + (m & 1); }
        at = std::min(start + n + (n & 1), len);
    }
    if (r.sl == 0) throw Fail("No sample data found in this SF2."); return r;
}
std::string inspectSf2(const std::string &path, bool *has24) { File f(path); const Layout l = layout(f); if (has24) *has24 = l.ml > 0; return std::string("SoundFont 2  -  ") + (l.ml > 0 ? "24-bit (16-bit + 8-bit extension)" : "16-bit") + ",  " + count(l.sl / 2) + " sample points,  " + size(f.size); }
std::string depthSf2(const std::string &in, const std::string &out, int bits, bool dither, const Log &log) {
    File f(in); const Layout l = layout(f); if (bits >= 16 && l.ml == 0) throw Fail("This SF2 is already 16-bit (the most a plain SF2 holds). Pick a lower bit depth.");
    checkSpace(out, f.size); Temp tmp(out); Out &o = tmp.out; const int64_t len = f.size; o.id("RIFF"); o.w32(0); o.id("sfbk");
    for (int64_t at = 12; at + 8 <= len; ) {
        u8 c[12] = { 0 }; need(f, at, c, 8); const int64_t n = u32(c + 4), start = at + 8, avail = std::min(n, len - start); f.read(start, c + 8, 4);
        if (!memcmp(c, "LIST", 4) && n >= 4 && !memcmp(c + 8, "sdta", 4)) {
            const int64_t points = l.sl / 2; o.id("LIST"); o.w32(12 + points * 2); o.id("sdta"); o.id("smpl"); o.w32(points * 2); Quantizer q(bits, dither); const int64_t N = 1 << 18; std::vector<u8> lo((size_t)N * 2), hi((size_t)N), b((size_t)N * 2); int64_t was = -1;
            for (int64_t done = 0; done < points; ) {
                const int64_t k = std::min(N, points - done); need(f, l.so + done * 2, lo.data(), k * 2);
                if (l.ml > 0) { std::fill(hi.begin(), hi.end(), 0); const int64_t have = std::max<int64_t>(0, std::min(k, l.ml - done)); if (have > 0) need(f, l.mo + done, hi.data(), have); }
                for (int64_t i = 0; i < k; i++) { uint32_t v = (uint32_t)u16(&lo[(size_t)i * 2]) << 16; if (l.ml > 0) v |= (uint32_t)hi[(size_t)i] << 8; const int r = q.go((int32_t)v) >> 16; b[(size_t)i * 2] = (u8)r; b[(size_t)i * 2 + 1] = (u8)(r >> 8); }
                o.write(b.data(), k * 2); done += k; const int64_t pct = done * 100 / points / 25 * 25; if (pct != was && pct > 0 && pct < 100) { log("   " + std::to_string(pct) + "% ..."); was = pct; }
            }
        } else { o.write(c, 4); o.w32(avail); o.copy(f, start, avail); if (avail & 1) o.w8(0); }
        at = std::min(start + n + (n & 1), len);
    }
    const int64_t riff = o.pos() - 8; if (riff > 0xFFFFFFFFLL) throw Fail("Result is larger than 4 GB."); o.seek(4); o.w32(riff); tmp.done();
    return "Done! " + baseName(out) + "  ->  " + std::to_string(bits) + "-bit\n   " + size(f.size) + " -> " + size(fileSize(out));
}
/// Whether it is a WAV; what: its depth in words; fine: whether it can be converted.
static bool wavIs(const std::string &path, std::string &what, bool &fine) {
    try {
        File f(path); u8 h[12]; if (f.size < 12 || (need(f, 0, h, 12), memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4))) return false;
        for (int64_t at = 12; at + 8 <= f.size; ) {
            u8 c[8]; need(f, at, c, 8); const int64_t n = u32(c + 4);
            if (!memcmp(c, "fmt ", 4) && n >= 16) { u8 b[40] = { 0 }; const int64_t k = f.read(at + 8, b, std::min<int64_t>(n, 40)); if (k < 16) return false; int tag = u16(b); const int bits = u16(b + 14); if (tag == 0xFFFE && k >= 26) tag = u16(b + 24); what = tag == 1 ? std::to_string(bits) + "-bit" : tag == 3 ? std::to_string(bits) + "-bit float" : "unsupported format (" + std::to_string(tag) + ")"; fine = supported(tag, bits); return true; }
            at += 8 + n + (n & 1);
        }
    } catch (Fail &) { /* not readable: not described */ }
    return false;
}
/// Converts one WAV; what went wrong, or nothing.
static std::string wavTo(const std::string &src, const std::string &dst, int bits, bool dither) {
    try {
        Mapped m(src); const u8 *d = m.data; const int64_t len = m.size; if (len < 12 || memcmp(d, "RIFF", 4) || memcmp(d + 8, "WAVE", 4)) return "not a WAV file";
        struct Part { int64_t at, n; }; std::vector<Part> parts; int fi = -1, di = -1;
        for (int64_t p = 12; p + 8 <= len; ) { int64_t n = u32(d + p + 4); const int64_t s = p + 8; if (s + n > len) n = len - s; if (!memcmp(d + p, "fmt ", 4) && fi < 0) fi = (int)parts.size(); if (!memcmp(d + p, "data", 4) && di < 0) di = (int)parts.size(); parts.push_back({ s, n }); p = std::min(len, s + n + (n & 1)); }
        if (fi < 0 || di < 0 || parts[(size_t)fi].n < 16) return "missing fmt/data chunk";
        const u8 *f = d + parts[(size_t)fi].at; int tag = u16(f); const int ch = u16(f + 2), sb = u16(f + 14); const int64_t rate = u32(f + 4); if (tag == 0xFFFE && parts[(size_t)fi].n >= 26) tag = u16(f + 24);
        if (!supported(tag, sb) || ch < 1) return "unsupported WAV format (tag " + std::to_string(tag) + ", " + std::to_string(sb) + "-bit)";
        const int bytes = sb / 8, ob = bits <= 8 ? 1 : bits <= 16 ? 2 : 3; const int64_t many = parts[(size_t)di].n / (ch * bytes) * ch; if (many * ob > INT32_MAX - 4096) return "file too large";
        Quantizer q(bits, dither); Out o(dst); o.id("RIFF"); o.w32(0); o.id("WAVE");
        for (size_t c = 0; c < parts.size(); c++) {
            if ((int)c == fi) { o.id("fmt "); o.w32(16); o.w16(1); o.w16(ch); o.w32(rate); o.w32(rate * ch * ob); o.w16(ch * ob); o.w16(ob * 8); continue; }
            const int64_t n = (int)c == di ? many * ob : parts[c].n; o.write(d + parts[c].at - 8, 4); o.w32(n);
            if ((int)c != di) o.write(d + parts[c].at, n);
            else {
                const u8 *p = d + parts[c].at;
                for (int64_t i = 0; i < many; i++, p += bytes) {
                    int32_t v;
                    if (tag == 3) { double x; if (sb == 32) { float y; memcpy(&y, p, 4); x = y; } else memcpy(&x, p, 8); v = std::isnan(x) ? 0 : (int32_t)std::max(-2147483648.0, std::min(2147483647.0, x * 2147483648.0)); }
                    else v = sb == 8 ? (int32_t)((uint32_t)(p[0] - 128) << 24) : sb == 16 ? (int32_t)((uint32_t)u16(p) << 16) : sb == 24 ? (int32_t)((uint32_t)p[0] << 8 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 24) : i32(p);
                    const int32_t r = q.go(v); u8 b[3]; if (ob == 1) b[0] = (u8)((r >> 24) + 128); else if (ob == 2) { b[0] = (u8)(r >> 16); b[1] = (u8)(r >> 24); } else { b[0] = (u8)(r >> 8); b[1] = (u8)(r >> 16); b[2] = (u8)(r >> 24); } o.write(b, ob);
                }
            }
            if (n & 1) o.w8(0);
        }
        const int64_t end = o.pos(); o.seek(4); o.w32(end - 8); o.close(); return "";
    } catch (Fail &e) { return e.what(); } catch (std::bad_alloc &) { return "file too large"; }
}
static std::string upper(std::string s) { for (char &c : s) if (c >= 'a' && c <= 'z') c = (char)(c - 32); return s; }
static bool isWav(const std::string &p) { const std::string u = upper(p); return u.size() >= 4 && u.compare(u.size() - 4, 4, ".WAV") == 0; }
/// The file a sample= names; nothing for generators and variables.
static std::string sampleFile(const std::string &base, const std::string &g) { const std::string v = trim(g); return v.empty() || v[0] == '*' || v.find('$') != std::string::npos ? "" : resolve(base, v); }
std::string inspectSfz(const std::string &path) {
    const auto lines = linesOf(path); const std::string def = defaultPath(lines), base = def.empty() ? folder(path) : resolve(folder(path), def); std::set<std::string> seen; std::map<std::string, int> tally; int missing = 0, other = 0, odd = 0;
    for (auto &raw : lines) samples(noDefault(raw), [&](const std::string &g) {
        const std::string f = sampleFile(base, g); if (f.empty() || !seen.insert(upper(f)).second) return g;
        if (!isFile(f)) { missing++; return g; }
        std::string what; bool fine = false; if (!isWav(f) || !wavIs(f, what, fine)) { other++; return g; } if (!fine) odd++; tally[what]++; return g;
    });
    std::string s = "SFZ  -  " + std::to_string(seen.size()) + " sample file(s)", sep = ":  "; for (auto &e : tally) { s += sep + std::to_string(e.second) + " x " + e.first; sep = ",  "; }
    if (missing) s += ".  " + std::to_string(missing) + " not found"; if (other) s += ".  " + std::to_string(other) + " not WAV (will be left as they are)"; if (odd) s += ".  " + std::to_string(odd) + " in an unsupported WAV format"; return s;
}
std::string depthSfz(const std::string &in, const std::string &out, int bits, bool dither, const Log &log) {
    const std::string srcDir = folder(in), outDir = folder(out), dir = stem(out) + " samples", to = outDir + "/" + dir; makeFolder(to); const auto lines = linesOf(in); const std::string def = defaultPath(lines), base = def.empty() ? srcDir : resolve(srcDir, def), prefix = prefixOf(outDir, srcDir), b = std::to_string(bits);
    std::map<std::string, std::string> known; std::set<std::string> names; int converted = 0, failed = 0, skipped = 0, missing = 0, inc = 0; int64_t before = 0, after = 0;
    std::string sb = "// Bit depth changed to " + b + "-bit by Soundfont Combiner\n// Converted samples are in the \"" + dir + "\" folder next to this file.\n";
    for (auto &raw : lines) {
        const std::string line = samples(noDefault(raw), [&](const std::string &g) {
            const std::string f = sampleFile(base, g); if (f.empty()) return g;
            auto k = known.find(upper(f)); if (k != known.end()) return k->second;
            std::string res = relative(outDir, f);
            if (!isFile(f)) missing++; else if (!isWav(f)) skipped++;
            else {
                std::string name = baseName(f); const std::string me = name; for (int n = 2; !names.insert(upper(name)).second; n++) name = stem(f) + "_" + std::to_string(n) + ext(f);
                log("Converting " + me + " ..."); const std::string bad = wavTo(f, to + "/" + name, bits, dither);
                if (bad.empty()) { converted++; before += fileSize(f); after += fileSize(to + "/" + name); res = dir + "/" + name; } else { failed++; log("   skipped " + me + ": " + bad); }
            }
            known[upper(f)] = res; return res;
        });
        sb += includes(line, prefix, inc) + "\n";
    }
    writeText(out, sb); std::string r = "Done! " + std::to_string(converted) + " sample(s) converted to " + b + "-bit  ->  " + baseName(out);
    if (converted) r += "\n   " + size(before) + " -> " + size(after); if (skipped) r += "\n   " + std::to_string(skipped) + " non-WAV sample(s) left pointing at the originals"; if (failed) r += "\n   " + std::to_string(failed) + " sample(s) could not be converted (see log) and still point at the originals";
    if (missing) r += "\n   Warning: " + std::to_string(missing) + " sample file(s) were not found"; if (inc) r += "\n   Note: #include files are referenced as-is; their samples were NOT converted"; return r;
}
}
