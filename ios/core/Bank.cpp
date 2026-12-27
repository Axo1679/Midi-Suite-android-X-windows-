#include "Bank.h"

std::atomic<int64_t> SoundBank::budget{400LL << 20};
static std::mutex LOCK; static int64_t total = 0; static std::atomic<int64_t> tick{0};

static int u16(const u8 *b) { return b[0] | b[1] << 8; }
static int s16(const u8 *b) { return (int16_t)u16(b); }
static int32_t i32(const u8 *b) { return (int32_t)((uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24); }
static int64_t u32(const u8 *b) { return (uint32_t)i32(b); }
static int64_t i64(const u8 *b) { return (int64_t)((uint64_t)u32(b) | (uint64_t)u32(b + 4) << 32); }
static int64_t clampTo(int64_t v, int64_t lo, int64_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static bool is(const u8 *p, const char *id) { return memcmp(p, id, 4) == 0; }

SoundBank::SoundBank(const std::string &p) : path(p), file(p) {
    const std::string l = lower(p); v2 = l.size() >= 6 && l.compare(l.size() - 6, 6, ".sf2v2") == 0;
    if (v2) readV2(); else readSf2();
    for (auto &q : presets) byNumber.emplace(q->bank * 65536LL + q->program, q.get());      // (the first of a number counts)
}
SoundBank::~SoundBank() { std::lock_guard<std::mutex> l(LOCK); total -= loaded; }

/// A part of the file, copied. (Shorter where the file ends)
static Bytes part(const File &f, int64_t at, int64_t n) { Bytes b((size_t)std::max<int64_t>(0, std::min(n, f.size - at))); if (!b.empty() && f.read(at, b.data(), (int64_t)b.size()) != (int64_t)b.size()) throw Fail("The file could not be read."); return b; }
void SoundBank::readSf2() {
    const int64_t len = file.size; const std::string name = baseName(path); u8 d[12]; const auto look = [&](int64_t at) { memset(d, 0, sizeof d); file.f.read(at, d, sizeof d); };
    look(0); if (len < 12 || !is(d, "RIFF")) throw Fail(name + ": not a RIFF file.");
    if (!is(d + 8, "sfbk")) throw Fail(name + ": not a SoundFont 2 file.");
    struct Part { const char *id; int rec; const u8 *p; int64_t n; Bytes own; } t[9] = { { "phdr", 38, nullptr, 0, {} }, { "pbag", 4, nullptr, 0, {} }, { "pmod", 10, nullptr, 0, {} }, { "pgen", 4, nullptr, 0, {} }, { "inst", 22, nullptr, 0, {} }, { "ibag", 4, nullptr, 0, {} }, { "imod", 10, nullptr, 0, {} }, { "igen", 4, nullptr, 0, {} }, { "shdr", 46, nullptr, 0, {} } };
    int64_t smpl = 0, smplLength = 0; bool got = false;
    for (int64_t at = 12; at + 8 <= len; ) {
        look(at); const int64_t size = u32(d + 4), start = at + 8, end = std::min(start + size, len);
        if (is(d, "LIST") && size >= 4 && start + 4 <= len) {
            const bool audio = is(d + 8, "sdta"), tables = is(d + 8, "pdta"); got = got || tables;
            if (audio || tables) for (int64_t a = start + 4; a + 8 <= end; ) {
                look(a); const int64_t n = u32(d + 4), s = a + 8;
                if (audio && is(d, "smpl")) { smpl = s; smplLength = n; }
                if (tables) for (Part &x : t) if (is(d, x.id)) { x.own = part(file.f, s, n); x.p = x.own.data(); x.n = (int64_t)x.own.size(); }
                a = s + n + (n & 1);
            }
        }
        at = std::min(start + size + (size & 1), len);
    }
    if (!got) throw Fail(name + ": no preset data found.");
    if (smplLength == 0) throw Fail(name + ": no sample data (SF3/ROM-only banks aren't supported).");
    for (Part &x : t) if (x.n < x.rec || x.n % x.rec != 0) throw Fail(name + ": '" + x.id + "' chunk is missing or damaged.");
    const int64_t points = smplLength / 2; dataStart = smpl;
    auto zones = [](const Part &x, std::vector<Zone> &z) {
        for (int64_t i = 0, n = x.n / 4 - 1; i < n; i++) { const u8 *o = x.p + i * 4; const int g = u16(o), m = u16(o + 2); z.push_back({ g, std::max(0, u16(o + 4) - g), m, std::max(0, u16(o + 6) - m) }); }
    };
    auto gens = [](const Part &x, std::vector<GenValue> &g) { for (int64_t i = 0, n = x.n / 4 - 1; i < n; i++) g.push_back({ u16(x.p + i * 4), u16(x.p + i * 4 + 2) }); };
    auto mods = [](const Part &x, std::vector<Mod> &m) { for (int64_t i = 0, n = x.n / 10 - 1; i < n; i++) { const u8 *o = x.p + i * 10; m.push_back({ u16(o), u16(o + 2), s16(o + 4), u16(o + 6), u16(o + 8) }); } };
    for (int64_t i = 0, n = t[0].n / 38 - 1; i < n; i++) {
        const u8 *o = t[0].p + i * 38; std::unique_ptr<Preset> p(new Preset);
        p->program = u16(o + 20); p->bank = u16(o + 22); p->zoneStart = u16(o + 24); p->zoneCount = std::max<int64_t>(0, u16(o + 38 + 24) - p->zoneStart); presets.push_back(std::move(p));
    }
    zones(t[1], pzones); mods(t[2], pmods); gens(t[3], pgens);
    for (int64_t i = 0, n = t[4].n / 22 - 1; i < n; i++) { const u8 *o = t[4].p + i * 22; const int s = u16(o + 20); insts.push_back({ s, std::max(0, u16(o + 42) - s) }); }
    zones(t[5], izones); mods(t[6], imods); gens(t[7], igens);
    for (int64_t i = 0, n = t[8].n / 46 - 1; i < n; i++) {
        const u8 *o = t[8].p + i * 46; const int64_t start = u32(o + 20), end = u32(o + 24); std::unique_ptr<Sample> s(new Sample);
        int64_t frames = (u16(o + 44) & 0x8000) != 0 ? 0 : std::max<int64_t>(0, end - start);
        frames = start > points ? 0 : std::min(frames, points - start);
        s->name.assign((const char *)o, strnlen((const char *)o, 20)); s->frames = frames; s->loopStart = clampTo(u32(o + 28) - start, 0, frames); s->loopEnd = clampTo(u32(o + 32) - start, 0, frames);
        s->rate = u32(o + 36); s->pitch = o[40]; s->correction = (int8_t)o[41]; s->offset = start * 2; samples.push_back(std::move(s));
    }
}

void SoundBank::readV2() {
    enum { META, PHDR, PZONE, PMOD, PGEN, INST, IZONE, IMOD, IGEN, SHDR, DATA, SECTIONS }; const int64_t HEADER = 256, GUARD = 46;
    const int64_t len = file.size; if (len < HEADER) throw Fail("File is too small to be an SF2v2."); const Bytes head = part(file.f, 0, HEADER); const u8 *d = head.data();
    if (memcmp(d, "SF2v2BNK", 8) != 0) throw Fail("Not an SF2v2 file.");
    if (u32(d + 8) != 2) throw Fail("Unsupported SF2v2 version " + std::to_string(u32(d + 8)) + ".");
    const int64_t flags = u32(d + 12);
    if (i64(d + 16) != len) throw Fail("File is damaged or incomplete (size doesn't match).");
    int64_t off[SECTIONS], n[SECTIONS];
    for (int i = 0; i < SECTIONS; i++) { off[i] = i64(d + 24 + i * 16); n[i] = i64(d + 32 + i * 16); if (n[i] < 0 || off[i] < HEADER || off[i] > len - n[i]) throw Fail("Section table is damaged."); }
    int64_t playStart = i64(d + 24 + SECTIONS * 16), playLength = i64(d + 32 + SECTIONS * 16);
    if ((flags & 2) == 0 || playStart < HEADER || playLength < 0 || playStart > len - playLength) playStart = playLength = 0;
    dataStart = off[DATA];
    auto each = [&](int s, int rec, const std::function<void(const u8 *)> &f) { if (n[s] % rec != 0) throw Fail("A table has a bad size."); const Bytes b = part(file.f, off[s], n[s]); for (int64_t i = 0, z = n[s] / rec; i < z; i++) f(b.data() + i * rec); };
    auto zones = [&](int s, std::vector<Zone> &z) { each(s, 16, [&](const u8 *o) { z.push_back({ u32(o), u32(o + 4), u32(o + 8), u32(o + 12) }); }); };
    auto gens = [&](int s, std::vector<GenValue> &g) { each(s, 8, [&](const u8 *o) { g.push_back({ u16(o), i32(o + 4) }); }); };
    auto mods = [&](int s, std::vector<Mod> &m) { each(s, 10, [&](const u8 *o) { m.push_back({ u16(o), u16(o + 2), s16(o + 4), u16(o + 6), u16(o + 8) }); }); };
    each(PHDR, 52, [&](const u8 *o) { std::unique_ptr<Preset> p(new Preset); p->program = i32(o + 32); p->bank = i32(o + 36); p->zoneStart = u32(o + 40); p->zoneCount = u32(o + 44); presets.push_back(std::move(p)); });
    zones(PZONE, pzones); mods(PMOD, pmods); gens(PGEN, pgens);
    each(INST, 40, [&](const u8 *o) { insts.push_back({ u32(o + 32), u32(o + 36) }); });
    zones(IZONE, izones); mods(IMOD, imods); gens(IGEN, igens);
    each(SHDR, 80, [&](const u8 *o) {
        std::unique_ptr<Sample> s(new Sample);
        s->name.assign((const char *)o, strnlen((const char *)o, 32)); s->offset = i64(o + 32); s->frames = i64(o + 40); s->loopStart = i64(o + 48); s->loopEnd = i64(o + 56);
        s->rate = u32(o + 64); s->pitch = o[68]; s->correction = (int8_t)o[69]; s->format = o[76]; s->bits = o[77];
        const bool ok = s->format == 1 ? s->bits == 8 || s->bits == 16 || s->bits == 24 || s->bits == 32 : s->format == 3 && (s->bits == 32 || s->bits == 64);
        if (!ok) throw Fail("Sample '" + s->name + "' has an unknown depth.");
        const int64_t b = s->bits / 8;
        if (s->offset < 0 || s->frames < 0 || s->offset > n[DATA] || s->frames > (n[DATA] - s->offset) / b) throw Fail("Sample '" + s->name + "' points outside the sample data.");
        samples.push_back(std::move(s));
    });
    if (playLength > 0) {
        int64_t pt = 0; bool ok = true; std::vector<int64_t> at;
        for (auto &s : samples) { at.push_back(playStart + pt * 2); pt = (pt + s->frames + GUARD + 3) & ~3LL; if (pt > playLength) { ok = false; break; } }
        if (ok && pt * 2 <= playLength) for (size_t i = 0; i < samples.size(); i++) samples[i]->playAt = at[i];
    }
}

Audio16 SoundBank::audio(Sample &s) {
    Audio16 a; if (s.failed || s.frames < 1) return a;
    const bool raw = !v2 || s.playAt >= 0 || (s.format == 1 && s.bits == 16);
    const int64_t at = s.playAt >= 0 ? s.playAt : dataStart + s.offset;
    if (raw && (at & 1) == 0) {
        const u8 *p = s.where.load(std::memory_order_acquire); if (!p) { std::lock_guard<std::mutex> l(LOCK); p = s.where; if (!p) { p = file.at(at, s.frames * 2); if (!p) { s.failed = true; return a; } s.where.store(p, std::memory_order_release); } }
        a.d = (const int16_t *)p; return a;
    }
    s.used = ++tick;
    std::lock_guard<std::mutex> l(LOCK);
    if (!s.data) {
        const int64_t bytes = s.frames * 2; const int b = raw ? 2 : s.bits / 8;
        if (bytes > budget || at + s.frames * b > file.size) { s.failed = true; return a; }
        while (total + bytes > budget && evict(&s)) { /* until it fits */ }
        std::shared_ptr<std::vector<int16_t>> v; try { v = std::make_shared<std::vector<int16_t>>((size_t)s.frames); } catch (std::bad_alloc &) { return a; }
        Bytes some; const u8 *p = nullptr; const int64_t each = 1 << 17;
        for (int64_t i = 0; i < s.frames; i++, p += b) {
            if (i % each == 0) { try { some = part(file.f, at + i * b, std::min(each, s.frames - i) * b); } catch (...) { s.failed = true; return a; } p = some.data(); }
            double x;
            if (raw) { (*v)[i] = (int16_t)s16(p); continue; }
            if (s.format == 3) { if (b == 4) { float f; memcpy(&f, p, 4); x = f; } else memcpy(&x, p, 8); }
            else x = b == 1 ? (int8_t)p[0] / 128.0 : b == 3 ? (p[0] | p[1] << 8 | (int8_t)p[2] * 65536) / 8388608.0 : i32(p) / 2147483648.0;
            x = std::rint(x * 32768); (*v)[i] = (int16_t)(x > 32767 ? 32767 : x < -32768 ? -32768 : x == x ? x : 0);
        }
        s.data = v; total += bytes; loaded += bytes;
    }
    a.own = s.data; a.d = a.own->data(); return a;
}
/// Drops the least recently used sample; voices playing it keep it until they end.
bool SoundBank::evict(const Sample *keep) {
    Sample *old = nullptr;
    for (auto &s : samples) if (s.get() != keep && s->data && (!old || s->used < old->used)) old = s.get();
    if (!old) return false;
    old->data.reset(); total -= old->frames * 2; loaded -= old->frames * 2; return true;
}
void SoundBank::preload(const std::function<bool()> &go) {
    for (auto &s : samples) {
        if (!go()) return;
        { std::lock_guard<std::mutex> l(LOCK); if (total + s->frames * 2 > budget) return; }
        Audio16 a = audio(*s); volatile int sum = 0;
        if (a.d && !a.own) for (int64_t i = 0; i < s->frames; i += 2048) sum = sum + a.d[i];        // (one point of each page: brings it in)
    }
}

// ------------------------------------------------------------------ presets to regions

static void put(std::vector<Mod> &l, const Mod &m) {
    for (Mod &x : l) if (x.src == m.src && x.dest == m.dest && x.amtSrc == m.amtSrc && x.trans == m.trans) { x = m; return; }
    l.push_back(m);
}
/// The SF2 specification's default modulators, but for velocity to filter cutoff, which most players leave out.
static const Mod DEFAULT_MODS[] = { { 0x0502, ATTENUATION, 960, 0, 0 }, { 0x000D, VIBLFO_PITCH, 50, 0, 0 }, { 0x0081, VIBLFO_PITCH, 50, 0, 0 }, { 0x0587, ATTENUATION, 960, 0, 0 },
    { 0x028A, PAN, 500, 0, 0 }, { 0x058B, ATTENUATION, 960, 0, 0 }, { 0x00DB, REVERB, 200, 0, 0 }, { 0x00DD, CHORUS, 200, 0, 0 } };

int SoundBank::apply(const std::vector<Zone> &zones, const std::vector<GenValue> &gens, int64_t z, int link, int *g) {
    const Zone &zn = zones[(size_t)z];
    for (int64_t i = zn.genStart; i < zn.genStart + zn.genCount && i < (int64_t)gens.size(); i++) {
        const GenValue &x = gens[(size_t)i];
        if (x.oper == link) return x.amount;
        if (x.oper < GENS) g[x.oper] = x.oper == INSTRUMENT || x.oper == SAMPLE || x.oper == KEY_RANGE || x.oper == VEL_RANGE ? x.amount : (int16_t)x.amount;
    }
    return -1;
}
void SoundBank::applyMods(const std::vector<Zone> &zones, const std::vector<Mod> &mods, int64_t z, std::vector<Mod> &into) {
    const Zone &zn = zones[(size_t)z];
    for (int64_t i = zn.modStart; i < zn.modStart + zn.modCount && i < (int64_t)mods.size(); i++) put(into, mods[(size_t)i]);
}
const std::vector<SoundBank::Region> &SoundBank::regions(Preset &pr) {
    if (pr.built.load(std::memory_order_acquire)) return pr.regions;
    std::lock_guard<std::mutex> l(building);
    if (pr.built) return pr.regions;
    int p0[GENS] = {}, pg[GENS], i0[GENS], ig[GENS], defaults[GENS] = {};
    defaults[FC] = 13500; defaults[SCALE_TUNE] = 100; defaults[ROOT_KEY] = defaults[KEYNUM] = defaults[VELOCITY] = -1; defaults[KEY_RANGE] = defaults[VEL_RANGE] = 127 << 8;
    for (int g : { MODLFO_DELAY, VIBLFO_DELAY, ME_DELAY, ME_ATTACK, ME_HOLD, ME_DECAY, ME_RELEASE, VE_DELAY, VE_ATTACK, VE_HOLD, VE_DECAY, VE_RELEASE }) defaults[g] = -12000;
    p0[KEY_RANGE] = p0[VEL_RANGE] = 127 << 8;
    std::vector<Mod> pm0;
    for (int64_t z = pr.zoneStart, pz = std::min<int64_t>(pr.zoneStart + pr.zoneCount, pzones.size()); z < pz; z++) {
        memcpy(pg, p0, sizeof pg);
        const int inst = apply(pzones, pgens, z, INSTRUMENT, pg);
        if (inst < 0) { if (z == pr.zoneStart) { memcpy(p0, pg, sizeof p0); applyMods(pzones, pmods, z, pm0); } continue; }
        if (inst >= (int)insts.size()) continue;
        std::vector<Mod> pm = pm0; applyMods(pzones, pmods, z, pm);
        const Inst &in = insts[inst]; memcpy(i0, defaults, sizeof i0);
        std::vector<Mod> im0(DEFAULT_MODS, DEFAULT_MODS + 8);
        for (int64_t y = in.zoneStart, iz = std::min<int64_t>(in.zoneStart + in.zoneCount, izones.size()); y < iz; y++) {
            memcpy(ig, i0, sizeof ig);
            const int smp = apply(izones, igens, y, SAMPLE, ig);
            if (smp < 0) { if (y == in.zoneStart) { memcpy(i0, ig, sizeof i0); applyMods(izones, imods, y, im0); } continue; }
            if (smp >= (int)samples.size() || samples[smp]->frames < 1) continue;
            Region r;
            r.loKey = std::max(ig[KEY_RANGE] & 0xFF, pg[KEY_RANGE] & 0xFF); r.hiKey = std::min(ig[KEY_RANGE] >> 8 & 0xFF, pg[KEY_RANGE] >> 8 & 0xFF);
            r.loVel = std::max(ig[VEL_RANGE] & 0xFF, pg[VEL_RANGE] & 0xFF); r.hiVel = std::min(ig[VEL_RANGE] >> 8 & 0xFF, pg[VEL_RANGE] >> 8 & 0xFF);
            if (r.loKey > r.hiKey || r.loVel > r.hiVel) continue;
            memcpy(r.gen, ig, sizeof ig);
            for (int g = MODLFO_PITCH; g <= FINE_TUNE; g++)
                if (g != END_COARSE && g != KEY_RANGE && g != VEL_RANGE && g != KEYNUM && g != VELOCITY && g != LOOP_START_COARSE && g != LOOP_END_COARSE && g != INSTRUMENT) r.gen[g] += pg[g];
            r.gen[SCALE_TUNE] += pg[SCALE_TUNE];
            r.mods = im0; applyMods(izones, imods, y, r.mods);
            r.mods.insert(r.mods.end(), pm.begin(), pm.end());
            r.mods.erase(std::remove_if(r.mods.begin(), r.mods.end(), [](const Mod &m) { return m.amount == 0 || m.dest >= GENS; }), r.mods.end());
            r.sample = samples[smp].get();
            if (r.gen[EXCLUSIVE] != 0) pr.exclusive = true;
            pr.regions.push_back(std::move(r));
        }
    }
    pr.built.store(true, std::memory_order_release);
    return pr.regions;
}

// ------------------------------------------------------------------ the list

SoundBank::Preset *FontList::Entry::find(int b, int lsbIn, int program, bool drum) const {
    if (!enabled || !bank) return nullptr;
    if (drum) {
        if ((sb >= 0 && sb != 128) || (sp >= 0 && dp >= 0 && sb != 128)) return nullptr;
        if (sp >= 0) return dp < 0 || dp == program ? bank->find(128, sp) : nullptr;
        return bank->find(128, program);
    }
    if (sb < 0 && sp < 0 && db == 0 && dp < 0 && lsb == 0) return lsbIn == 0 || b != 0 ? bank->find(b, program) : nullptr;
    if (lsbIn != lsb) return nullptr;
    const int src = sb < 0 ? b - db : b == db ? sb : -1;
    if (src < 0) return nullptr;
    if (sp < 0) return bank->find(src, program);
    return program == std::max(0, dp) ? bank->find(src, sp) : nullptr;
}
FontList::Hit FontList::scan(int bank, int lsb, int program, bool drum) const {
    for (size_t i = entries.size(); i-- > 0; ) if (SoundBank::Preset *p = entries[i].find(bank, lsb, program, drum)) return { entries[i].bank.get(), p };
    return {};
}
FontList::Hit FontList::find(int bank, int lsb, int program, bool drum) {
    std::lock_guard<std::mutex> l(m);
    const int key = (drum ? 1 << 30 : 0) | bank << 16 | lsb << 8 | program;
    auto i = cache.find(key); if (i != cache.end()) return i->second;
    Hit p = scan(bank, lsb, program, drum);
    if (!p.preset && lsb != 0) p = scan(bank, 0, program, drum);
    if (!p.preset && drum) p = scan(bank, 0, 0, true);
    if (!p.preset && !drum && bank != 0) p = scan(0, 0, program, false);
    if (!p.preset && !drum) p = scan(0, 0, 0, false);
    if (!p.preset && !drum) for (size_t k = entries.size(); k-- > 0 && !p.preset; ) { const Entry &e = entries[k]; if (e.enabled && e.bank && !e.bank->presets.empty() && e.bank->presets[0]->bank != 128) p = { e.bank.get(), e.bank->presets[0].get() }; }
    return cache[key] = p;
}
