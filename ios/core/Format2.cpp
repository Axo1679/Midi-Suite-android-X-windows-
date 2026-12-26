// SF2v2: reading, writing, converting from and to SF2, making one of WAVs, upscaling and the equalizer.
#include "CombineIo.h"

namespace combine {
const char *const DEPTHS[6] = { "16-bit", "24-bit", "32-bit integer", "32-bit float", "64-bit float", "8-bit" }; const int DEPTH_FORMAT[6] = { INT, INT, INT, FLOAT, FLOAT, INT }, DEPTH_BITS[6] = { 16, 24, 32, 32, 64, 8 };
enum { META, PHDR, PZONE, PMOD, PGEN, INST, IZONE, IMOD, IGEN, SHDR, DATA, SECTIONS };
static const int HEADER = 256, NAME = 32, FLAT16 = 1, PLAY_COPY = 2, GUARD = 46, REC[DATA] = { 1, 52, 16, 10, 8, 40, 16, 10, 8, 80 };
static std::string depthName(int f, int bits) { return std::to_string(bits) + (f == FLOAT ? "-bit float" : "-bit"); }
static int64_t add(int64_t a, int64_t b) { int64_t r; if (__builtin_add_overflow(a, b, &r)) throw Fail("The bank is larger than the SF2v2 format can describe."); return r; }
static int64_t align8(int64_t v) { return (v + 7) & ~7LL; }
static int64_t nextPlay(int64_t start, int64_t frames) { return (add(start, frames) + GUARD + 3) & ~3LL; }

static void decode(const u8 *b, int64_t n, int f, int bits, double *d, bool unsigned8) {
    if (f == FLOAT) { if (bits == 32) for (int64_t i = 0; i < n; i++) { float x; memcpy(&x, b + i * 4, 4); d[i] = x; } else memcpy(d, b, (size_t)n * 8); return; }
    switch (bits) {
        case 8: for (int64_t i = 0; i < n; i++) d[i] = unsigned8 ? (b[i] - 128) / 128.0 : (int8_t)b[i] / 128.0; break;
        case 16: for (int64_t i = 0; i < n; i++) d[i] = (int16_t)u16(b + i * 2) / 32768.0; break;
        case 24: for (int64_t i = 0; i < n; i++, b += 3) d[i] = ((int32_t)((uint32_t)b[0] << 8 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 24) >> 8) / 8388608.0; break;
        default: for (int64_t i = 0; i < n; i++) d[i] = i32(b + i * 4) / 2147483648.0;
    }
}
static void encode(const double *s, int64_t n, int f, int bits, u8 *b) {
    if (f == FLOAT) { if (bits == 32) for (int64_t i = 0; i < n; i++) { const float x = (float)s[i]; memcpy(b + i * 4, &x, 4); } else memcpy(b, s, (size_t)n * 8); return; }
    const double scale = (double)(1LL << (bits - 1)), lo = -scale, hi = scale - 1; const int w = bits / 8;
    for (int64_t i = 0; i < n; i++) { const double x = std::rint(s[i] * scale); const int64_t v = std::isnan(x) ? 0 : (int64_t)(x < lo ? lo : x > hi ? hi : x); for (int k = 0; k < w; k++) *b++ = (u8)(v >> 8 * k); }
}
typedef std::function<void(const double *, int64_t)> Sink; typedef std::function<void(int64_t, void *, int64_t)> Source;
static void readFrames(const Source &from, int64_t at, const Sample &s, const Sink &to) {
    const int w = s.bits / 8; const int64_t N = std::max<int64_t>(1, std::min<int64_t>(1 << 16, s.frames)); std::vector<u8> raw((size_t)(N * w)); std::vector<double> d((size_t)N);
    for (int64_t done = 0; done < s.frames; ) { const int64_t n = std::min(N, s.frames - done); from(at + done * w, raw.data(), n * w); decode(raw.data(), n, s.format, s.bits, d.data(), false); to(d.data(), n); done += n; }
}
static Source source(const File &f) { return [&f](int64_t at, void *to, int64_t n) { need(f, at, to, n); }; }

// ------------------------------------------------------------------ reading

Bank readV2(const std::string &path) {
    File f(path); Bank b; const int64_t len = f.size; if (len < HEADER) throw Fail("File is too small to be an SF2v2.");
    u8 h[HEADER]; need(f, 0, h, HEADER); if (memcmp(h, "SF2v2BNK", 8)) throw Fail("Not an SF2v2 file.");
    if (u32(h + 8) != 2) throw Fail("Unsupported SF2v2 version " + std::to_string(u32(h + 8)) + "."); b.flags = i32(h + 12); if (i64(h + 16) != len) throw Fail("File is damaged or incomplete (size doesn't match).");
    int64_t off[SECTIONS], n[SECTIONS]; for (int i = 0; i < SECTIONS; i++) { off[i] = i64(h + 24 + i * 16); n[i] = i64(h + 32 + i * 16); if (n[i] < 0 || off[i] < HEADER || off[i] > len - n[i]) throw Fail("Section table is damaged."); }
    b.playStart = i64(h + 200); b.playLength = i64(h + 208); if (!(b.flags & PLAY_COPY) || b.playStart < HEADER || b.playLength < 0 || b.playStart > len - b.playLength) b.playStart = b.playLength = 0;
    b.dataStart = off[DATA]; b.dataLength = n[DATA]; if (n[META] > 64 << 20) throw Fail("Metadata section is too large.");
    std::string m((size_t)n[META], 0); if (n[META]) need(f, off[META], &m[0], n[META]);
    for (size_t a = 0; a < m.size(); ) { size_t e = m.find('\n', a); if (e == std::string::npos) e = m.size(); const size_t q = m.find('=', a); if (q != std::string::npos && q < e && q > a) { const std::string k = m.substr(a, q - a), v = m.substr(q + 1, e - q - 1); if (k == "name") b.name = v; else if (k == "comment") b.comment = v; else if (k == "author") b.author = v; } a = e + 1; }
    auto table = [&](int i, const std::function<void(const u8 *)> &rec) {
        const int r = REC[i]; if (n[i] % r != 0) throw Fail("A table has a bad size."); std::vector<u8> buf((size_t)(std::min<int64_t>(n[i], 4096 * r)));
        for (int64_t at = 0; at < n[i]; ) { const int64_t k = std::min<int64_t>((int64_t)buf.size(), n[i] - at); need(f, off[i] + at, buf.data(), k); for (int64_t o = 0; o < k; o += r) rec(&buf[(size_t)o]); at += k; }
    };
    auto str = [](const u8 *d) { return std::string((const char *)d, strnlen((const char *)d, NAME)); };
    auto zones = [&](int i, std::vector<Zone> &l) { l.reserve((size_t)(n[i] / REC[i])); table(i, [&l](const u8 *d) { l.push_back({ u32(d), u32(d + 4), u32(d + 8), u32(d + 12) }); }); };
    auto gens = [&](int i, std::vector<Gen> &l) { l.reserve((size_t)(n[i] / REC[i])); table(i, [&l](const u8 *d) { l.push_back({ u16(d), i32(d + 4) }); }); };
    auto mods = [&](int i, std::vector<Mod> &l) { l.reserve((size_t)(n[i] / REC[i])); table(i, [&l](const u8 *d) { l.push_back({ u16(d), u16(d + 2), (int16_t)u16(d + 4), u16(d + 6), u16(d + 8) }); }); };
    table(PHDR, [&](const u8 *d) { Preset p; p.name = str(d); p.program = u32(d + 32); p.bank = u32(d + 36); p.zoneStart = u32(d + 40); p.zoneCount = u32(d + 44); p.flags = u32(d + 48); b.presets.push_back(std::move(p)); });
    zones(PZONE, b.pzones); mods(PMOD, b.pmods); gens(PGEN, b.pgens); table(INST, [&](const u8 *d) { Inst p; p.name = str(d); p.zoneStart = u32(d + 32); p.zoneCount = u32(d + 36); b.insts.push_back(std::move(p)); }); zones(IZONE, b.izones); mods(IMOD, b.imods); gens(IGEN, b.igens);
    table(SHDR, [&](const u8 *d) {
        Sample s; s.name = str(d); s.dataOffset = i64(d + 32); s.frames = i64(d + 40); s.loopStart = i64(d + 48); s.loopEnd = i64(d + 56); s.rate = u32(d + 64); s.pitch = d[68]; s.correction = (int8_t)d[69]; s.type = u16(d + 70); s.link = u32(d + 72); s.format = d[76]; s.bits = d[77];
        if (!supported(s.format, s.bits)) throw Fail("Sample '" + s.name + "' has an unknown depth."); const int w = s.bits / 8;
        if (s.dataOffset < 0 || s.frames < 0 || s.frames > (INT64_MAX - s.dataOffset) / w || s.dataOffset + s.frames * w > b.dataLength) throw Fail("Sample '" + s.name + "' points outside the sample data."); b.samples.push_back(std::move(s));
    });
    return b;
}
std::string describeV2(const std::string &path, bool *deep) {
    const Bank b = readV2(path); std::vector<std::pair<std::string, int>> tally; bool d = false;
    for (auto &s : b.samples) { d = d || s.bits > 16 || s.format == FLOAT; const std::string k = depthName(s.format, s.bits); size_t i = 0; while (i < tally.size() && tally[i].first != k) i++; if (i == tally.size()) tally.push_back({ k, 0 }); tally[i].second++; }
    if (deep) *deep = d; std::string t; for (auto &e : tally) t += (t.empty() ? "" : ", ") + count(e.second) + " x " + e.first;
    return "SF2v2  -  \"" + b.name + "\",  " + count((int64_t)b.presets.size()) + " presets,  " + count((int64_t)b.insts.size()) + " instruments,  " + count((int64_t)b.samples.size()) + " samples (" + t + "),  " + size(fileSize(path)) + ",  " + (b.flags & (FLAT16 | PLAY_COPY) ? "fast loading: yes" : "fast loading: no");
}

// ------------------------------------------------------------------ writing

static bool all16(const Bank &b) { if (b.samples.empty()) return false; for (auto &s : b.samples) if (s.format != INT || s.bits != 16) return false; return true; }
static int64_t slot(const Sample &s, bool flat) { return align8(add(s.frames * (s.bits / 8), flat ? GUARD * 2 : 0)); }
static int64_t playBytes(const Bank &b) { if (b.samples.empty() || all16(b)) return 0; int64_t at = 0; for (auto &s : b.samples) { at = nextPlay(at, s.frames); if (at * 2 > 4200000000LL) return 0; } return at * 2; }
static void name(Out &o, const std::string &n) { size_t k = std::min<size_t>(n.size(), NAME - 1); while (k > 0 && k < n.size() && ((u8)n[k] & 0xC0) == 0x80) k--; o.write(n.data(), (int64_t)k); o.zeros((int64_t)(NAME - k)); }      // (no letter cut in half)
static void checkFits(const Bank &b, const std::string &output) {
    const bool flat = all16(b); int64_t data = playBytes(b); for (auto &s : b.samples) data = add(data, slot(s, flat));
    const int64_t tables = (int64_t)b.presets.size() * 52 + (int64_t)(b.pzones.size() + b.izones.size()) * 16 + (int64_t)(b.pgens.size() + b.igens.size()) * 8 + (int64_t)(b.pmods.size() + b.imods.size()) * 10 + (int64_t)b.insts.size() * 40 + (int64_t)b.samples.size() * 80; checkSpace(output, add(data, HEADER + tables + 4096));
}
static std::string line(std::string s) { for (char &c : s) if (c == '\r' || c == '\n') c = ' '; return s; }
static std::string writeV2(const std::string &path, Bank &b, const Log &log) {
    for (auto &s : b.samples) if (!supported(s.format, s.bits)) throw Fail("Sample '" + s.name + "' has an invalid depth.");
    const std::string meta = "format=SF2v2\nname=" + line(b.name) + "\ncomment=" + line(b.comment) + "\nauthor=" + line(b.author) + "\nsoftware=Soundfont Combiner\n"; const bool flat = all16(b); const int64_t play = playBytes(b); int64_t dpos = 0; for (auto &s : b.samples) { s.dataOffset = dpos; dpos = add(dpos, slot(s, flat)); }
    const size_t many[DATA] = { meta.size(), b.presets.size(), b.pzones.size(), b.pmods.size(), b.pgens.size(), b.insts.size(), b.izones.size(), b.imods.size(), b.igens.size(), b.samples.size() }; int64_t n[SECTIONS], off[SECTIONS], pos = HEADER;
    for (int i = 0; i < DATA; i++) { n[i] = (int64_t)many[i] * REC[i]; pos = align8(pos); off[i] = pos; pos += n[i]; } pos = align8(pos); off[DATA] = pos; n[DATA] = dpos; const int64_t playAt = play > 0 ? align8(add(pos, dpos)) : 0, total = play > 0 ? add(playAt, play) : add(pos, dpos); checkSpace(path, total);
    Temp tmp(path); Out &o = tmp.out; o.id("SF2v2BNK"); o.w32(2); o.w32((flat ? FLAT16 : 0) | (play > 0 ? PLAY_COPY : 0)); o.w64(total); for (int i = 0; i < SECTIONS; i++) { o.w64(off[i]); o.w64(n[i]); } o.w64(playAt); o.w64(play); o.zeros(HEADER - o.pos());
    auto zones = [&](const std::vector<Zone> &l) { for (auto &x : l) { o.w32(x.genStart); o.w32(x.genCount); o.w32(x.modStart); o.w32(x.modCount); } };
    auto gens = [&](const std::vector<Gen> &l) { for (auto &x : l) { o.w16(x.oper); o.w16(0); o.w32(x.amount); } };
    auto mods = [&](const std::vector<Mod> &l) { for (auto &x : l) { o.w16(x.src); o.w16(x.dest); o.w16(x.amount); o.w16(x.amtSrc); o.w16(x.trans); } };
    for (int i = 0; i < DATA; i++) {
        o.zeros(off[i] - o.pos());
        switch (i) {
            case META: o.put(meta); break; case PZONE: zones(b.pzones); break; case PMOD: mods(b.pmods); break; case PGEN: gens(b.pgens); break; case IZONE: zones(b.izones); break; case IMOD: mods(b.imods); break; case IGEN: gens(b.igens); break;
            case PHDR: for (auto &p : b.presets) { name(o, p.name); o.w32(p.program); o.w32(p.bank); o.w32(p.zoneStart); o.w32(p.zoneCount); o.w32(p.flags); } break;
            case INST: for (auto &p : b.insts) { name(o, p.name); o.w32(p.zoneStart); o.w32(p.zoneCount); } break;
            default: for (auto &s : b.samples) { name(o, s.name); o.w64(s.dataOffset); o.w64(s.frames); o.w64(s.loopStart); o.w64(s.loopEnd); o.w32(s.rate); o.w8(s.pitch); o.w8(s.correction); o.w16(s.type); o.w32(s.link); o.w8(s.format); o.w8(s.bits); o.w16(0); }
        }
        if (o.pos() - off[i] != n[i]) throw Fail("Internal error: a table was written with the wrong size.");
    }
    o.zeros(off[DATA] - o.pos()); int64_t at = 0, was = -1;
    for (auto &s : b.samples) {
        const int64_t start = o.pos(), bytes = s.frames * (s.bits / 8); if (s.writer) s.writer(o); else if (bytes > 0) throw Fail("Sample '" + s.name + "' has no data.");
        if (o.pos() - start != bytes) throw Fail("Sample '" + s.name + "' wrote " + std::to_string(o.pos() - start) + " bytes, expected " + std::to_string(bytes) + "."); o.zeros(slot(s, flat) - bytes);
        const int64_t pct = ++at * 100 / (int64_t)b.samples.size() / 20 * 20; if (pct != was && pct > 0 && pct < 100) { log("   " + std::to_string(pct) + "% ..."); was = pct; }
    }
    if (play > 0) {
        log("Adding the fast-loading copy for synthesizers ..."); o.zeros(playAt - o.pos()); at = 0; std::vector<u8> pcm(2 << 16); const Source from = [&o](int64_t p, void *to, int64_t k) { o.read(p, to, k); };
        for (auto &s : b.samples) { const int64_t next = nextPlay(at, s.frames); readFrames(from, pos + s.dataOffset, s, [&](const double *d, int64_t k) { encode(d, k, INT, 16, pcm.data()); o.write(pcm.data(), k * 2); }); o.zeros(playAt + next * 2 - o.pos()); at = next; }
        if (o.pos() != total) throw Fail("Internal error: the fast-loading copy has the wrong size.");
    }
    tmp.done(); return size(total);
}
static std::string finished(const std::string &out, const std::string &sz, const Bank &b, int f, int bits, bool up, const Upscale &o) { return "Done! " + baseName(out) + "  (" + sz + ")\n   " + count((int64_t)b.presets.size()) + " presets, " + count((int64_t)b.insts.size()) + " instruments, " + count((int64_t)b.samples.size()) + " samples at " + depthName(f, bits) + (up ? "\n   Upscaled: " + o.describe() : ""); }

// ------------------------------------------------------------------ the equalizer

const double Eq::HZ[10] = { 31, 62, 125, 250, 500, 1000, 2000, 4000, 8000, 16000 };
const char *const Eq::NAMES[10] = { "Flat", "Bass boost", "Treble boost", "Warm (softer highs)", "Bright / airy", "Presence", "Scooped (V shape)", "Reduce muddiness", "Rumble cut (low cut 40 Hz)", "Telephone / lo-fi radio" };
const int Eq::GAINS[10][10] = { {}, { 6, 5, 4, 2 }, { 0, 0, 0, 0, 0, 0, 2, 4, 5, 6 }, { 3, 3, 2, 1, 0, 0, -1, -2, -3, -4 }, { -1, -1, 0, 0, 0, 1, 2, 3, 4, 5 }, { -2, -2, -1, 0, 1, 2, 4, 3, 0, -1 }, { 5, 4, 2, 0, -3, -3, -1, 2, 4, 5 }, { 0, 0, 0, -4, -3 }, {}, { 0, 0, 0, 0, 0, 2, 3 } };
const int Eq::LOW[10] = { 0, 0, 0, 0, 0, 0, 0, 0, 40, 300 }, Eq::HIGH[10] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 3400 };
struct Biquad { double b0, b1, b2, a1, a2; };
static Biquad norm(double b0, double b1, double b2, double a0, double a1, double a2) { return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 }; }
static Biquad peaking(double f, double fs, double db) { const double A = std::pow(10, db / 40), w = 2 * M_PI * f / fs, c = std::cos(w), al = std::sin(w) / (2 * 1.41); return norm(1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A); }
static Biquad shelf(double f, double fs, double db, bool high) {
    const double A = std::pow(10, db / 40), w = 2 * M_PI * f / fs, c = std::cos(w), al = std::sin(w) / 2 * std::sqrt(2.0), s = 2 * std::sqrt(A) * al;
    return high ? norm(A * ((A + 1) + (A - 1) * c + s), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - s), (A + 1) - (A - 1) * c + s, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - s)
        : norm(A * ((A + 1) - (A - 1) * c + s), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - s), (A + 1) + (A - 1) * c + s, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - s);
}
static Biquad pass(double f, double fs, bool high) { const double w = 2 * M_PI * f / fs, c = std::cos(w), al = std::sin(w) / (2 * 0.70710678); return high ? norm((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al) : norm((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al); }
/// The filters for a sample rate; anything too close to half of it is left out.
static std::vector<Biquad> chain(const Eq &e, double fs) {
    const double most = fs * 0.45; std::vector<Biquad> l; if (e.lowCut > 0 && e.lowCut < most) l.insert(l.end(), 2, pass(e.lowCut, fs, true)); if (e.highCut > 0 && e.highCut < most) l.insert(l.end(), 2, pass(e.highCut, fs, false));
    for (int i = 0; i < 10; i++) { const double g = e.gainDb[i], f = Eq::HZ[i]; if (std::fabs(g) < 0.01 || f >= most) continue; l.push_back(i == 0 || i == 9 ? shelf(f, fs, g, i == 9) : peaking(f, fs, g)); }
    return l;
}
static void filter(std::vector<double> &a, const std::vector<Biquad> &l) { for (const Biquad &q : l) { double z1 = 0, z2 = 0; for (double &v : a) { const double x = v, y = q.b0 * x + z1; z1 = q.b1 * x - q.a1 * y + z2; z2 = q.b2 * x - q.a2 * y; v = y; } } }
bool Eq::flat() const { for (double g : gainDb) if (std::fabs(g) >= 0.01) return false; return lowCut <= 0 && highCut <= 0 && std::fabs(outputDb) < 0.01; }
double Eq::total() const {
    if (!autoPreamp) return outputDb;
    if (std::isnan(pre)) {
        const auto l = chain(*this, 96000); double most = -INFINITY;
        for (int k = 0; k < 600; k++) {
            const double f = 20 * std::pow(20000.0 / 20, k / 599.0), w = 2 * M_PI * f / 96000, r1 = std::cos(-w), i1 = std::sin(-w), r2 = r1 * r1 - i1 * i1, i2 = i1 * r1 + r1 * i1; double db = 0;
            for (const Biquad &q : l) { const double n = std::hypot(q.b0 + q.b1 * r1 + q.b2 * r2, q.b1 * i1 + q.b2 * i2), d = std::hypot(1 + q.a1 * r1 + q.a2 * r2, q.a1 * i1 + q.a2 * i2); db += 20 * std::log10(n / d); }
            most = std::max(most, db);
        }
        pre = most > 0 ? -most : 0;
    }
    return outputDb + pre;
}
static std::string join(const std::vector<std::string> &l) { std::string s; for (auto &x : l) s += (s.empty() ? "" : ", ") + x; return s; }
std::string Eq::describe() const {
    std::vector<std::string> p; for (int i = 0; i < 10; i++) if (std::fabs(gainDb[i]) >= 0.01) p.push_back((HZ[i] >= 1000 ? number(HZ[i] / 1000, 0, 1) + "k" : number(HZ[i], 0, 0)) + " " + number(gainDb[i], 0, 1, true));
    if (lowCut > 0) p.push_back("low cut " + number(lowCut, 0, 0) + " Hz"); if (highCut > 0) p.push_back("high cut " + number(highCut, 0, 0) + " Hz"); if (std::fabs(total()) >= 0.05) p.push_back("level " + number(total(), 0, 1, true) + " dB"); return "EQ (" + (p.empty() ? "flat" : join(p)) + ")";
}
static bool isLoop(int64_t ls, int64_t le, int64_t n) { return ls >= 0 && le - ls >= 32 && le <= n; }
/// One sample. A looped one is filtered as it settles in its loop, so the loop point stays seamless.
void Eq::apply(std::vector<double> &x, int64_t rate, int64_t ls, int64_t le) const {
    const int64_t N = (int64_t)x.size(); if (N == 0) return; const double gain = std::pow(10, total() / 20); const auto l = chain(*this, (double)rate);
    if (!l.empty()) {
        if (!isLoop(ls, le, N)) filter(x, l);
        else {
            const int64_t len = le - ls; std::vector<double> first = x; filter(first, l); int64_t reps = inside((int64_t)std::ceil((double)rate * 0.4 / (double)len), 2, 4000); while (reps > 2 && reps * len > 64000000) reps--;
            std::vector<double> e((size_t)(le + reps * len)); std::copy(x.begin(), x.begin() + le, e.begin()); for (int64_t r = 0; r < reps; r++) std::copy(x.begin() + ls, x.begin() + le, e.begin() + le + r * len); filter(e, l); const int64_t last = le + (reps - 1) * len;
            for (int64_t j = 0; j < N; j++) x[(size_t)j] = j >= ls && j < le ? e[(size_t)(last + j - ls)] : first[(size_t)j];
        }
    }
    if (gain != 1.0) for (double &v : x) v *= gain;
}

// ------------------------------------------------------------------ upscaling

std::string Upscale::describe() const {
    static const char *const HOW[] = { "", "light", "medium", "strong" }; std::vector<std::string> p; if (factor > 1) p.push_back(std::to_string(factor) + "x oversampling"); if (removeDc) p.push_back("DC removal"); if (normalize) p.push_back("normalize"); if (hasEq()) p.push_back(eq.describe());
    if (exciter > 0 && factor > 1) p.push_back("synthetic highs (" + std::string(HOW[std::min(3, exciter)]) + ")"); return p.empty() ? "none" : join(p);
}
static const int T = 32;
static double i0(double x) { double sum = 1, term = 1; for (int k = 1; k < 60; k++) { term *= (x / (2 * k)) * (x / (2 * k)); sum += term; } return sum; }
static std::shared_ptr<std::vector<double>> kernel(int L) {
    static std::mutex m; static int had = 0; static std::shared_ptr<std::vector<double>> h; std::lock_guard<std::mutex> l(m); if (had == L) return h;
    auto r = std::make_shared<std::vector<double>>((size_t)L * 2 * T); const double i0b = i0(9.0);
    for (int p = 0; p < L; p++) {
        double *a = &(*r)[(size_t)p * 2 * T], sum = 0;
        for (int k = 0; k < 2 * T; k++) { const int n = k - T + 1; const double d = (double)p / L - n; double v; if (p == 0) v = n == 0; else { const double q = d / T, w = std::fabs(q) >= 1 ? 0 : i0(9.0 * std::sqrt(1 - q * q)) / i0b; v = (std::fabs(d) < 1e-12 ? 1 : std::sin(M_PI * d) / (M_PI * d)) * w; } a[k] = v; sum += v; }
        if (p) for (int k = 0; k < 2 * T; k++) a[k] /= sum;
    }
    had = L; return h = r;
}
template <class F> static void resample(const std::vector<double> &x, int L, int64_t ls, int64_t le, F &&put) {
    const int64_t N = (int64_t)x.size(), len = le - ls; if (N == 0) return; const auto h = kernel(L); const bool loop = isLoop(ls, le, N); double edge[2 * T];
    for (int64_t i = 0; i < N; i++) {
        put(x[(size_t)i]); const double *src = &x[0] + (i - T + 1);
        if (i - T + 1 < 0 || i + T >= N) { for (int k = 0; k < 2 * T; k++) { const int64_t j = i - T + 1 + k; edge[k] = j < 0 ? 0 : j < N ? x[(size_t)j] : loop ? x[(size_t)(ls + (j - ls) % len)] : 0; } src = edge; }      // (past its end a loop goes on from its start, as a sampler plays it)
        for (int p = 1; p < L; p++) { const double *a = &(*h)[(size_t)p * 2 * T]; double s = 0; for (int k = 0; k < 2 * T; k++) s += a[k] * src[k]; put(s); }
    }
}
static void highPass(std::vector<double> &a, double fc, double fs) {
    const double w = 2 * M_PI * fc / fs, c = std::cos(w), al = std::sin(w) / (2 * 0.70710678); double b0 = (1 + c) / 2, b1 = -(1 + c), b2 = (1 + c) / 2, a0 = 1 + al, a1 = -2 * c, a2 = 1 - al; b0 /= a0; b1 /= a0; b2 /= a0; a1 /= a0; a2 /= a0;
    for (int pass = 0; pass < 2; pass++) { double x1 = 0, x2 = 0, y1 = 0, y2 = 0; for (double &v : a) { const double x = v, y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; v = y; } }
}
static double rms(const std::vector<double> &a) { if (a.empty()) return 0; double s = 0; for (double v : a) s += v * v; return std::sqrt(s / (double)a.size()); }
/// Synthetic highs: makes up plausible high frequencies; it does not bring real ones back.
static void excite(std::vector<double> &y, int64_t rate, int L, int level) {
    const double fs = (double)rate * L, nyq = (double)rate / 2; std::vector<double> band = y; highPass(band, nyq * 0.5, fs); const double r = rms(band); if (r < 1e-7) return;
    for (double &v : band) v = std::tanh(v / (r * 1.5)); highPass(band, nyq, fs); const double hf = rms(band); if (hf < 1e-9) return; const double g = (level == 1 ? 0.12 : level == 2 ? 0.25 : 0.5) * r / hf; for (size_t i = 0; i < y.size(); i++) y[i] += band[i] * g;
}
static void centre(std::vector<double> &x) { if (x.empty()) return; double m = 0; for (double v : x) m += v; m /= (double)x.size(); if (std::fabs(m) < 1e-9) return; for (double &v : x) v -= m; }
struct Emit {
    Out &o; const int f, bits; const double gain; std::vector<double> b; std::vector<u8> raw; int64_t written = 0;
    Emit(Out &o, int f, int bits, double g) : o(o), f(f), bits(bits), gain(g), raw((size_t)(1 << 14) * (size_t)(bits / 8)) { b.reserve(1 << 14); }
    void operator()(double v) { b.push_back(v * gain); if (b.size() == 1 << 14) flush(); }
    void flush() { if (b.empty()) return; encode(b.data(), (int64_t)b.size(), f, bits, raw.data()); o.write(raw.data(), (int64_t)b.size() * (bits / 8)); written += (int64_t)b.size(); b.clear(); }
};
struct From { Reader read; int64_t rate, ls, le; };
/// The sample's new length, loop and rate, and a writer that does all that u asks for. (u is looked at when it writes)
static void configure(Sample &s, const Reader &read, const Upscale &u) {
    const int64_t frames = s.frames, ls = s.loopStart, le = s.loopEnd, rate = s.rate; const int L = std::max(1, std::min(1000, u.factor)); if (frames > INT32_MAX) throw Fail("Sample '" + s.name + "' is too long to process."); if (rate * L > 0xFFFFFFFFLL) throw Fail("Sample rate would overflow.");
    const bool whole = u.exciter > 0 && L > 1 && !isLoop(ls, le, frames); if (whole && frames * L > 150000000) throw Fail("Sample '" + s.name + "' is too long for synthetic highs at " + std::to_string(L) + "x (" + count(frames * L) + " frames). Turn synthetic highs off or use a smaller factor.");
    const int64_t want = frames * L; s.frames = want; s.loopStart = ls * L; s.loopEnd = le * L; s.rate = rate * L; const std::string name = s.name; const int f = s.format, bits = s.bits;
    s.writer = [=, &u](Out &o) {
        try {
            std::vector<double> x = read(); if (u.removeDc) centre(x); if (u.hasEq()) u.eq.apply(x, rate, ls, le); Emit e(o, f, bits, u.gain);
            if (whole) { std::vector<double> y; y.reserve((size_t)want); resample(x, L, ls, le, [&y](double v) { y.push_back(v); }); excite(y, rate, L, u.exciter); for (double v : y) e(v); }
            else if (L == 1) for (double v : x) e(v); else resample(x, L, ls, le, e);
            e.flush(); if (e.written != want) throw Fail("Sample '" + name + "' changed length unexpectedly.");
        } catch (std::bad_alloc &) { throw Fail("Not enough memory for sample '" + name + "'. Use a smaller factor or turn synthetic highs off."); }
    };
}
static void prepareGain(Upscale &u, const std::vector<From> &l, const Log &log) {
    u.gain = 1; if (!u.normalize) return; log("Measuring the loudest peak in the bank ..."); double peak = 0;
    for (const From &r : l) { std::vector<double> x = r.read(); if (u.removeDc) centre(x); if (u.hasEq()) u.eq.apply(x, r.rate, r.ls, r.le); for (double v : x) peak = std::max(peak, std::fabs(v)); }
    if (peak < 1e-9) return; u.gain = std::min(std::pow(10.0, -1.0 / 20.0) / peak, 16.0); log("   normalize gain " + number(20 * std::log10(u.gain), 1, 1, true) + " dB (whole bank, balance between sounds is kept)");
}
static std::string writing(int f, int bits, bool up, const Upscale &u) { return "Writing SF2v2 (" + depthName(f, bits) + ")" + (up ? ", upscaling: " + u.describe() : "") + " ..."; }
std::string upscale(const std::string &in, const std::string &out, int depth, Upscale u, const Log &log) {
    log("Reading " + baseName(in) + " ..."); const Bank src = readV2(in); Bank b = src; b.samples.clear(); b.flags = 0;
    if (u.active()) { const std::string c = src.comment + " | processed: " + u.describe(); size_t s = 0, e = c.size(); while (s < e && (c[s] == ' ' || c[s] == '|')) s++; while (e > s && (c[e - 1] == ' ' || c[e - 1] == '|')) e--; b.comment = c.substr(s, e - s); }
    File f(in); std::vector<From> l;
    for (const Sample &sc : src.samples) {
        if (sc.frames > INT32_MAX) throw Fail("Sample '" + sc.name + "' is too long to process.");
        const Reader read = [&f, &src, &sc] { std::vector<double> a; a.reserve((size_t)sc.frames); readFrames(source(f), src.dataStart + sc.dataOffset, sc, [&a](const double *d, int64_t n) { a.insert(a.end(), d, d + n); }); return a; };
        Sample n = sc; n.dataOffset = 0; if (depth >= 0) { n.format = DEPTH_FORMAT[depth]; n.bits = DEPTH_BITS[depth]; } configure(n, read, u); b.samples.push_back(std::move(n)); l.push_back({ read, sc.rate, sc.loopStart, sc.loopEnd });
    }
    checkFits(b, out); prepareGain(u, l, log); log("Writing SF2v2 (" + (u.active() ? u.describe() : std::string("audio unchanged")) + ") ..."); const std::string sz = writeV2(out, b, log);
    return "Done! " + baseName(out) + "  (" + sz + ")\n   " + count((int64_t)b.samples.size()) + " samples processed: " + (u.active() ? u.describe() : "depth conversion only");
}

// ------------------------------------------------------------------ SF2 to SF2v2 and back

static void frames(const Sf2 &f, int64_t at, int64_t n, u8 *raw, u8 *hi, double *d) {
    need(f.file, f.smpl + at * 2, raw, n * 2); const bool deep = f.sm24Length > 0; if (deep) { memset(hi, 0, (size_t)n); const int64_t have = std::min(n, f.sm24Length - at); if (have > 0) need(f.file, f.sm24 + at, hi, have); }
    for (int64_t i = 0; i < n; i++) { const int s = (int16_t)u16(raw + i * 2); d[i] = deep ? (s * 256 | hi[i]) / 8388608.0 : s / 32768.0; }
}
std::string sf2ToV2(const std::string &in, const std::string &out, int depth, Upscale u, const Log &log) {
    log("Reading " + baseName(in) + " ..."); const Sf2 f(in); const int fmt = depth < 0 ? (int)INT : DEPTH_FORMAT[depth], bits = depth < 0 ? (f.sm24Length > 0 ? 24 : 16) : DEPTH_BITS[depth]; const bool up = u.active(); Bank b; b.name = stem(in); b.comment = "Converted from " + baseName(in);
    auto rec = [&](int t, size_t i) { return (const u8 *)f.t[t].data() + i * (size_t)Sf2::REC[t]; }; auto many = [&](int t) { return f.t[t].size() / (size_t)Sf2::REC[t] - 1; };
    for (size_t i = 0; i < many(0); i++) { const u8 *o = rec(0, i); Preset p; p.name = wide((const char *)o, 20); p.program = u16(o + 20); p.bank = u16(o + 22); p.zoneStart = u16(o + 24); p.zoneCount = std::max<int64_t>(0, u16(o + 62) - p.zoneStart); b.presets.push_back(p); }
    auto zones = [&](int t, std::vector<Zone> &l) { for (size_t i = 0; i < many(t); i++) { const u8 *o = rec(t, i); const int g = u16(o), m = u16(o + 2); l.push_back({ g, std::max(0, u16(o + 4) - g), m, std::max(0, u16(o + 6) - m) }); } };
    auto mods = [&](int t, std::vector<Mod> &l) { for (size_t i = 0; i < many(t); i++) { const u8 *o = rec(t, i); l.push_back({ u16(o), u16(o + 2), (int16_t)u16(o + 4), u16(o + 6), u16(o + 8) }); } };
    auto gens = [&](int t, std::vector<Gen> &l) { for (size_t i = 0; i < many(t); i++) { const u8 *o = rec(t, i); l.push_back({ u16(o), u16(o + 2) }); } };
    zones(1, b.pzones); mods(2, b.pmods); gens(3, b.pgens); for (size_t i = 0; i < many(4); i++) { const u8 *o = rec(4, i); Inst p; p.name = wide((const char *)o, 20); p.zoneStart = u16(o + 20); p.zoneCount = std::max<int64_t>(0, u16(o + 42) - p.zoneStart); b.insts.push_back(p); } zones(5, b.izones); mods(6, b.imods); gens(7, b.igens);
    std::vector<From> l;
    for (size_t i = 0; i < many(8); i++) {
        const u8 *o = rec(8, i); const int64_t start = u32(o + 20), end = u32(o + 24); Sample s; s.type = u16(o + 44); int64_t n = s.type & 0x8000 ? 0 : std::max<int64_t>(0, end - start); n = start > f.points() ? 0 : std::min(n, f.points() - start);
        s.name = wide((const char *)o, 20); s.frames = n; s.loopStart = inside(u32(o + 28) - start, 0, n); s.loopEnd = inside(u32(o + 32) - start, 0, n); s.rate = u32(o + 36); s.pitch = o[40]; s.correction = (int8_t)o[41]; s.link = u16(o + 42); s.format = fmt; s.bits = bits;
        auto all = [&f, start, n](const Sink &to) { const int64_t N = std::max<int64_t>(1, std::min<int64_t>(1 << 16, n)); std::vector<u8> raw((size_t)N * 2), hi((size_t)N); std::vector<double> d((size_t)N); for (int64_t done = 0; done < n; ) { const int64_t k = std::min(N, n - done); frames(f, start + done, k, raw.data(), hi.data(), d.data()); to(d.data(), k); done += k; } };
        if (up) { const Reader read = [all, n] { std::vector<double> a; a.reserve((size_t)n); all([&a](const double *d, int64_t k) { a.insert(a.end(), d, d + k); }); return a; }; l.push_back({ read, s.rate, s.loopStart, s.loopEnd }); configure(s, read, u); }
        else s.writer = [all, fmt, bits](Out &o) { std::vector<u8> raw((size_t)(1 << 16) * (size_t)(bits / 8)); all([&](const double *d, int64_t k) { encode(d, k, fmt, bits, raw.data()); o.write(raw.data(), k * (bits / 8)); }); };
        b.samples.push_back(std::move(s));
    }
    if (up) { checkFits(b, out); prepareGain(u, l, log); } log(writing(fmt, bits, up, u)); const std::string sz = writeV2(out, b, log); return finished(out, sz, b, fmt, bits, up, u);
}
static void most(size_t n, const char *what) { if (n > 65535) throw Fail("This bank has " + count((int64_t)n) + " " + what + "; a plain SF2 can hold at most 65,535. It can't be exported as one SF2."); }
static std::string record(int n, const std::string &name) { std::string r; for (uint32_t c : letters(name)) { r += c < 32 || c > 126 ? '?' : (char)c; if (c > 0xFFFF) r += '?'; } if (r.size() > 19) r.resize(19); r.resize((size_t)n, '\0'); return r; }
static void at16(std::string &r, size_t o, int64_t v) { r[o] = (char)v; r[o + 1] = (char)(v >> 8); }
static void at32(std::string &r, size_t o, int64_t v) { at16(r, o, v); at16(r, o + 2, v >> 16); }
std::string v2ToSf2(const std::string &in, const std::string &out, bool deep, const Log &log) {
    log("Reading " + baseName(in) + " ..."); const Bank b = readV2(in);
    most(b.presets.size(), "presets"); most(b.pzones.size(), "preset zones"); most(b.pgens.size(), "preset generators"); most(b.pmods.size(), "preset modulators"); most(b.insts.size(), "instruments"); most(b.izones.size(), "instrument zones"); most(b.igens.size(), "instrument generators"); most(b.imods.size(), "instrument modulators"); most(b.samples.size(), "samples");
    auto step = [](int64_t &e, int64_t start, int64_t n, const char *what) { if (start != e) throw Fail(std::string("The ") + what + " table isn't stored in order, so it can't be exported."); e += n; }; int64_t e = 0;
    for (auto &p : b.presets) step(e, p.zoneStart, p.zoneCount, "preset"); e = 0; for (auto &p : b.insts) step(e, p.zoneStart, p.zoneCount, "instrument"); e = 0; for (auto &z : b.pzones) step(e, z.genStart, z.genCount, "preset generator"); e = 0; for (auto &z : b.pzones) step(e, z.modStart, z.modCount, "preset modulator");
    e = 0; for (auto &z : b.izones) step(e, z.genStart, z.genCount, "instrument generator"); e = 0; for (auto &z : b.izones) step(e, z.modStart, z.modCount, "instrument modulator"); for (auto &p : b.presets) if (p.bank > 65535 || p.program > 65535) throw Fail("A preset's bank/program number is too large for SF2.");
    int64_t points = 0; std::vector<int64_t> starts; for (auto &s : b.samples) { starts.push_back(points); points += s.frames + 46; } const int64_t smpl = points * 2, sm24 = deep ? points + (points & 1) : 0;
    if (points > 0xFFFFFFFFLL || smpl + sm24 > 4000000000LL) throw Fail("The sample data is bigger than the 4 GB an SF2 can hold. Convert it to a lower depth first, or use fewer samples.");
    std::string t[9]; auto bags = [](const std::vector<Zone> &z, std::string &d, size_t g, size_t m) { for (auto &x : z) { w16(d, (int)x.genStart); w16(d, (int)x.modStart); } w16(d, (int)g); w16(d, (int)m); };
    auto gens = [](const std::vector<Gen> &l, std::string &d) { for (auto &x : l) { w16(d, x.oper); w16(d, x.amount); } d.append(4, '\0'); }; auto mods = [](const std::vector<Mod> &l, std::string &d) { for (auto &x : l) { w16(d, x.src); w16(d, x.dest); w16(d, x.amount); w16(d, x.amtSrc); w16(d, x.trans); } d.append(10, '\0'); };
    for (auto &p : b.presets) { std::string r = record(38, p.name); at16(r, 20, p.program); at16(r, 22, p.bank); at16(r, 24, p.zoneStart); t[0] += r; } std::string r = record(38, "EOP"); at16(r, 24, (int64_t)b.pzones.size()); t[0] += r;
    bags(b.pzones, t[1], b.pgens.size(), b.pmods.size()); mods(b.pmods, t[2]); gens(b.pgens, t[3]); for (auto &p : b.insts) { r = record(22, p.name); at16(r, 20, p.zoneStart); t[4] += r; } r = record(22, "EOI"); at16(r, 20, (int64_t)b.izones.size()); t[4] += r;
    bags(b.izones, t[5], b.igens.size(), b.imods.size()); mods(b.imods, t[6]); gens(b.igens, t[7]);
    for (size_t i = 0; i < starts.size(); i++) { const Sample &s = b.samples[i]; const int64_t st = starts[i]; r = record(46, s.name); at32(r, 20, st); at32(r, 24, st + s.frames); at32(r, 28, st + std::min(s.loopStart, s.frames)); at32(r, 32, st + std::min(s.loopEnd, s.frames)); at32(r, 36, s.rate); r[40] = (char)s.pitch; r[41] = (char)s.correction; at16(r, 42, s.link); at16(r, 44, s.type); t[8] += r; } t[8] += record(46, "EOS");
    size_t k = 0; while (k < b.name.size() && (u8)b.name[k] <= ' ') k++; const std::string info = infoList(k == b.name.size() ? "Exported bank" : b.name, "Exported from SF2v2 \"" + b.name + "\" (" + baseName(in) + ")", deep), pdta = pdtaList(t);
    const int64_t sdta = 4 + 8 + smpl + (deep ? 8 + sm24 : 0), riff = 4 + (int64_t)info.size() + 8 + sdta + (int64_t)pdta.size(); if (riff > 0xFFFFFFFFLL) throw Fail("Result would be bigger than 4 GB."); checkSpace(out, riff);
    File f(in); Temp tmp(out); Out &o = tmp.out; o.id("RIFF"); o.w32(riff); o.id("sfbk"); o.put(info); o.id("LIST"); o.w32(sdta); o.id("sdta"); log("Writing samples ..."); o.id("smpl"); o.w32(smpl);
    auto stream = [&](int pass) {      // 0: 16 bits; 1: the high 16 of 24 bits; 2: the low 8
        std::vector<u8> raw(2 << 16);
        for (auto &s : b.samples) { if (s.frames > 0) readFrames(source(f), b.dataStart + s.dataOffset, s, [&](const double *d, int64_t n) { for (int64_t i = 0; i < n; i++) { const double x = std::isnan(d[i]) ? 0 : d[i]; if (pass == 0) { const int v = (int)std::max(-32768.0, std::min(32767.0, std::rint(x * 32768.0))); raw[(size_t)i * 2] = (u8)v; raw[(size_t)i * 2 + 1] = (u8)(v >> 8); } else { const int v = (int)std::max(-8388608.0, std::min(8388607.0, std::rint(x * 8388608.0))); if (pass == 1) { raw[(size_t)i * 2] = (u8)(v >> 8); raw[(size_t)i * 2 + 1] = (u8)(v >> 16); } else raw[(size_t)i] = (u8)v; } } o.write(raw.data(), pass == 2 ? n : n * 2); }); o.zeros(pass == 2 ? 46 : 92); }
    };
    stream(deep ? 1 : 0); if (deep) { log("Writing 24-bit extension ..."); o.id("sm24"); o.w32(sm24); stream(2); if (points & 1) o.w8(0); } o.put(pdta); tmp.done();
    return "Done! " + baseName(out) + "  (" + size(fileSize(out)) + ", " + (deep ? "24" : "16") + "-bit)\n   " + count((int64_t)b.presets.size()) + " presets, " + count((int64_t)b.insts.size()) + " instruments, " + count((int64_t)b.samples.size()) + " samples";
}

// ------------------------------------------------------------------ a new bank from WAVs

std::string Wav::info() const { return std::string(channels == 1 ? "mono" : "stereo") + ",  " + depthName(tag, bits) + ",  " + count(rate) + " Hz,  " + count(frames) + " frames" + (hasLoop ? ",  has loop" : ""); }
Wav probe(const std::string &path) {
    File f(path); u8 h[12]; if (f.size < 12 || (need(f, 0, h, 12), memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4))) throw Fail("not a WAV file"); Wav w; w.path = path; bool fmt = false, data = false; int64_t bytes = 0;
    for (int64_t p = 12; p + 8 <= f.size; ) {
        u8 c[8], b[60] = { 0 }; need(f, p, c, 8); const int64_t s = p + 8, n = std::min(u32(c + 4), f.size - s);
        if (!memcmp(c, "fmt ", 4) && n >= 16) { need(f, s, b, std::min<int64_t>(n, 40)); w.tag = u16(b); w.channels = u16(b + 2); w.rate = u32(b + 4); w.bits = u16(b + 14); if (w.tag == 0xFFFE && n >= 26) w.tag = u16(b + 24); fmt = true; }
        else if (!memcmp(c, "smpl", 4) && n >= 36) { need(f, s, b, std::min<int64_t>(n, 60)); const int root = i32(b + 12); if (root > 0 && root <= 127) w.root = root; if (u32(b + 28) > 0 && n >= 60) { w.loopStart = u32(b + 44); w.loopEnd = u32(b + 48) + 1; w.hasLoop = w.loopEnd > w.loopStart; } }      // (a WAV's loop end is its last frame)
        else if (!memcmp(c, "data", 4)) { w.dataOffset = s; bytes = n; data = true; }
        p = s + n + (n & 1);
    }
    if (!fmt || !data) throw Fail("missing fmt/data chunk"); if (!supported(w.tag, w.bits)) throw Fail("unsupported WAV format (tag " + std::to_string(w.tag) + ", " + std::to_string(w.bits) + "-bit)");
    if (w.channels < 1 || w.channels > 2) throw Fail(std::to_string(w.channels) + " channels (only mono and stereo are supported)"); w.frames = bytes / (w.channels * (w.bits / 8)); if (w.frames <= 0) throw Fail("no audio data");
    if (w.hasLoop) { w.loopStart = inside(w.loopStart, 0, w.frames); w.loopEnd = inside(w.loopEnd, 0, w.frames); w.hasLoop = w.loopEnd > w.loopStart; } return w;
}
static void channel(const Wav &w, int c, const Sink &to) {
    File f(w.path); const int64_t N = 1 << 15, step = w.channels * (w.bits / 8); std::vector<u8> raw((size_t)(N * step)); std::vector<double> all((size_t)(N * w.channels)), one((size_t)N);
    for (int64_t done = 0; done < w.frames; ) { const int64_t n = std::min(N, w.frames - done); need(f, w.dataOffset + done * step, raw.data(), n * step); decode(raw.data(), n * w.channels, w.tag == 3 ? FLOAT : INT, w.bits, all.data(), w.tag == 1 && w.bits == 8); for (int64_t i = 0; i < n; i++) one[(size_t)i] = all[(size_t)(i * w.channels + c)]; to(one.data(), n); done += n; }
}
/// At most so many letters (those outside the basic plane count twice, as in the original).
static std::string cut(const std::string &s, size_t most) { size_t i = 0, n = 0; while (i < s.size()) { const u8 c = (u8)s[i]; const size_t w = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1; n += w == 4 ? 2 : 1; if (n > most) break; i += w; } return s.substr(0, i); }
std::string build(std::vector<Wav> l, const std::string &out, std::string name, bool one, int depth, Upscale u, const Log &log) {
    if (l.empty()) throw Fail("Add at least one WAV file."); const int f = DEPTH_FORMAT[depth], bits = DEPTH_BITS[depth]; size_t k0 = 0; while (k0 < name.size() && (u8)name[k0] <= ' ') k0++; if (k0 == name.size()) name = "My SF2v2 bank"; Bank b; b.name = name; b.comment = "Created with Soundfont Combiner";
    if (one) std::stable_sort(l.begin(), l.end(), [](const Wav &a, const Wav &c) { return a.root < c.root; }); const bool up = u.active(); std::vector<From> from; std::vector<int> first;
    for (const Wav &w : l) {
        const int at = (int)b.samples.size(); first.push_back(at);
        for (int c = 0; c < w.channels; c++) {
            const std::string end = w.channels == 1 ? "" : c == 0 ? " L" : " R"; Sample s; s.name = cut(stem(w.path), 31 - end.size()) + end; s.frames = w.frames; if (w.hasLoop) { s.loopStart = w.loopStart; s.loopEnd = w.loopEnd; } s.rate = w.rate; s.pitch = w.root; s.type = w.channels == 1 ? 1 : c == 0 ? 4 : 2; s.link = w.channels == 1 ? 0 : c == 0 ? at + 1 : at; s.format = f; s.bits = bits;
            if (up) { const Reader read = [&w, c] { if (w.frames > INT32_MAX) throw Fail("Sample '" + stem(w.path) + "' is too long to process."); std::vector<double> a; a.reserve((size_t)w.frames); channel(w, c, [&a](const double *d, int64_t n) { a.insert(a.end(), d, d + n); }); return a; }; from.push_back({ read, s.rate, s.loopStart, s.loopEnd }); configure(s, read, u); }
            else s.writer = [&w, c, f, bits](Out &o) { std::vector<u8> raw((size_t)(1 << 15) * (size_t)(bits / 8)); channel(w, c, [&](const double *d, int64_t n) { encode(d, n, f, bits, raw.data()); o.write(raw.data(), n * (bits / 8)); }); };
            b.samples.push_back(std::move(s));
        }
    }
    auto zone = [&b](const Wav &w, int sample, int c, int lo, int hi) { Zone z; z.genStart = (int64_t)b.igens.size(); if (lo >= 0) b.igens.push_back({ 43, lo | hi << 8 }); if (w.channels == 2) b.igens.push_back({ 17, (c == 0 ? -500 : 500) & 0xFFFF }); if (w.hasLoop) b.igens.push_back({ 54, 1 }); b.igens.push_back({ 58, w.root }); b.igens.push_back({ 53, sample }); z.genCount = (int64_t)b.igens.size() - z.genStart; b.izones.push_back(z); };       // keys, pan, looped, root key; the sample has to be last
    auto preset = [&b](const std::string &n, int program, int bank, int inst) { Preset p; p.name = n; p.program = program; p.bank = bank; p.zoneStart = (int64_t)b.pzones.size(); p.zoneCount = 1; b.pzones.push_back({ (int64_t)b.pgens.size(), 1, 0, 0 }); b.pgens.push_back({ 41, inst }); b.presets.push_back(p); };
    if (!one) for (size_t i = 0; i < l.size(); i++) { Inst n; n.name = cut(stem(l[i].path), 31); n.zoneStart = (int64_t)b.izones.size(); for (int c = 0; c < l[i].channels; c++) zone(l[i], first[i] + c, c, -1, 0); n.zoneCount = (int64_t)b.izones.size() - n.zoneStart; b.insts.push_back(n); preset(n.name, (int)i % 128, (int)i / 128, (int)b.insts.size() - 1); }
    else { int lo = 0; for (size_t i = 0; i < l.size(); i++) { int hi = i + 1 == l.size() ? 127 : (l[i].root + l[i + 1].root) / 2; if (hi < lo) hi = lo; for (int c = 0; c < l[i].channels; c++) zone(l[i], first[i] + c, c, lo, std::min(hi, 127)); lo = std::min(hi + 1, 127); } Inst n; n.name = cut(name, 31); n.zoneCount = (int64_t)b.izones.size(); b.insts.push_back(n); preset(n.name, 0, 0, 0); }
    if (up) { checkFits(b, out); prepareGain(u, from, log); } log(writing(f, bits, up, u)); const std::string sz = writeV2(out, b, log); return finished(out, sz, b, f, bits, up, u);
}
}
