// The flat view as MidiX's two Synthesia renderers show it, and the classic one's particle systems: made from the Android app's player/Falling.java and player/Motes.java, which say more. Keep them alike.
// MidiX is CTR495's, the Synthesia X pack in it Arduano's (code) and MBMS's (design and textures), used with written permission: THIRD-PARTY.md.
#pragma once
#include "Scene.h"
#include "Syn.h"
namespace falling {
inline bool black(int k) { const int p = k % 12; return k >= 0 && k < 128 && (p == 1 || p == 3 || p == 6 || p == 8 || p == 10); }
inline int mix(int a, int b, int t) { int o = 0; for (int s = 0; s < 24; s += 8) { const int p = a >> s & 255, q = b >> s & 255; o |= (p + ((q - p) * t >> 8)) << s; } return o; }
inline int clear(float solid) { return (int)((uint32_t)(63 - (int)(std::max(0.f, std::min(1.f, solid)) * 63 + 0.5f)) << 26); }
inline int stir(int a, int b, int c) { uint32_t h = (uint32_t)a * 73856093u ^ (uint32_t)b * 19349663u ^ (uint32_t)c * 83492791u; h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; return (int)(h ^ h >> 15); }
inline int knead(int k) { uint32_t h = (uint32_t)k; h ^= h >> 13; h *= 0x5BD1E995u; h ^= h >> 15; return (int)h; }
}
class Motes {
public:
    static constexpr int SYSTEMS = syn::SYSTEMS, BIRTHS = 4096, STEP = 2 * 8333;
    struct Lot {
        int n = 0, gone = 0, left = 0; uint32_t dice = 0; float drift = 0; std::vector<float> x, y, vx, vy, a, va, size, life, rest; std::vector<int> c;
        void room() { if ((size_t)n < c.size()) return; const size_t m = (size_t)std::max(256, n * 2); for (std::vector<float> *v : { &x, &y, &vx, &vy, &a, &va, &size, &life, &rest }) v->resize(m); c.resize(m); }
        float next() { dice = dice * 1664525u + 1013904223u; return (dice >> 8 & 0xFFFF) / 65536.f; }
    };
    Lot lots[SYSTEMS]; int64_t at = -1; const Syn *s = nullptr;
    // (the notes in the picture, for what they throw)
    int seen = 0; std::vector<float> low, high; std::vector<int> key, hue; float deep = 0;
    float f(int i, int row) { return s->f(row + i * syn::EACH); }
    int whole(int i, int row) { return s->i(row + i * syn::EACH); }
    void clear() { seen = 0; }
    /// A note in the picture on key k, from its lower to its upper end, in white keys' widths over the keys.
    void note(int k, float from, float to, int colour) { if ((size_t)seen == key.size()) { const size_t m = (size_t)std::max(256, seen * 2); low.resize(m); high.resize(m); key.resize(m); hue.resize(m); } low[seen] = from; high[seen] = to; key[seen] = k; hue[seen++] = colour; }
    /// Up to the song's time now.
    template <class O> void follow(O &o, int64_t now) {
        s = &o.syn(); if (!s->moves()) { if (at >= 0) for (Lot &l : lots) l.n = l.gone = 0; at = -1; return; }
        const int64_t to = now < 0 ? -1 : now / STEP; if (to == at) return; if (at < 0 || to < at || to - at > 120) { for (Lot &l : lots) { l.n = l.gone = 0; l.drift = 0; } at = to - 1; } if (to < 0) { at = -1; return; }
        while (at < to) { at++; step(o); }
    }
    template <class O> void step(O &o) {
        const float shape = o.shape(); deep = o.keyShare() * o.under() / o.white(); for (int i = 0; i < SYSTEMS; i++) { lots[i].left = BIRTHS; lots[i].dice = (uint32_t)at * 40503u + (uint32_t)(i * 7919 + 13); }
        for (int i = 0; i < SYSTEMS; i++) {
            const int from = whole(i, syn::P_SPAWN); if (from == 0) continue; Lot &l = lots[i]; const int subs = std::max(1, whole(i, syn::P_SUBS)); const float speed = f(i, syn::P_SPEED) / subs, part = f(i, syn::P_RATE) < 0.005f ? 0 : f(i, syn::P_RATE), base = part / (1 - part) * speed, area = f(i, syn::P_AREA);
            for (int sub = 0; sub < subs; sub++) {
                if (from == 1) { const int slot = o.step(at * 2); for (int k = o.firstKey(); k <= o.lastKey(); k++) { const int c = o.seen(slot, k); if (c < 0) continue; const float chance = base / (1 + base); while (l.left > 0 && chance > l.next()) born(i, o.middle(k) + (l.next() - 0.5f) * o.width(k) * area, 0, o.colour(k, c)); } }
                else for (int j = 0; j < seen && l.left > 0; j++) {
                    const int k = key[j]; const float top = high[j], end = from == 3 ? top : low[j], size = o.width(k) * (top - end) * shape; float chance = base; if (from == 2 && size > 0) chance *= size * o.keyShare(); chance /= 1 + chance;
                    while (l.left > 0 && chance > l.next()) { const float x = o.middle(k) + (l.next() - 0.5f) * o.width(k) * area, y = (top + end) / 2 + (l.next() - 0.5f) * (top - end); born(i, x, y, hue[j]); }
                }
                move(i, speed / 60, shape, 0);
            }
        }
    }
    void born(int i, float x, float y, int c) {
        Lot &l = lots[i]; if (l.left <= 0) return; l.left--; l.room(); const int n = l.n++; const float pi = 3.14159265f, way = pi * f(i, syn::P_ANG) + (l.next() - 0.5f) * pi * 2 * f(i, syn::P_ANG_R), v = f(i, syn::P_VEL) + (l.next() - 0.5f) * f(i, syn::P_VEL_R) * 2;
        l.life[n] = f(i, syn::P_LIFE) + (l.next() - 0.5f) * f(i, syn::P_LIFE_R) * 2; l.size[n] = f(i, syn::P_SIZE) + (l.next() - 0.5f) * f(i, syn::P_SIZE_R) * 2; l.x[n] = x; l.y[n] = y; l.a[n] = l.next() * pi * 2; l.va[n] = (l.next() - 0.5f) * f(i, syn::P_ROT); l.vx[n] = (float) std::cos((double)way) * v; l.vy[n] = (float) std::sin((double)way) * v; l.c[n] = c; l.rest[n] = 0;
        if (l.n - l.gone > whole(i, syn::P_MAX)) l.gone++;       // (the oldest make room)
    }
    /// t: seconds; before: the systems whose children these are, one bit for each.
    void move(int i, float t, float shape, int before) {
        before |= 1 << i; Lot &l = lots[i]; int child = whole(i, syn::P_CHILD) - 1; if (child >= 0 && (whole(child, syn::P_SPAWN) != 0 || (before >> child & 1) != 0)) child = -1; Lot *const kids = child < 0 ? nullptr : &lots[child];
        l.drift += t * f(i, syn::P_TURB_M); const float gx = f(i, syn::P_GH), gy = f(i, syn::P_GV), drag = f(i, syn::P_DRAG), wind = f(i, syn::P_TURB), grain = f(i, syn::P_TURB_S), damp = f(i, syn::P_DAMP), round = f(i, syn::P_RADIUS), F = t * 60; const bool ground = whole(i, syn::P_GROUND) != 0; int m = 0;
        for (int n = l.gone; n < l.n; n++) {
            float x = l.x[n], y = l.y[n], vx = l.vx[n], vy = l.vy[n], va = l.va[n]; const float size = l.size[n]; vx += gx * F; vy += gy * F; vx -= vx * drag * F; vy -= vy * drag * F;
            if (ground && y < 0) {
                y = -y; vy = -vy - damp; if (vy < 0) vy = y = 0; const float slip = vx - va * size * round; vx -= slip * 0.2f; if (std::fabs(size) > 0.000001f) va += slip * 0.2f / size / round; if (vy == 0 && y == 0) vx -= vx * 0.1f * F; else vx *= 0.9f;
            }
            if (wind > 0.005f) { vx += noise(x * grain, y * shape * grain, l.drift) * wind * F; vy += noise(x * grain, y * shape * grain, l.drift + 100) * wind * F; }
            const float dx = vx * F / shape, dy = vy * F / shape, life = l.life[n] - t; float rest = l.rest[n];
            if (kids != nullptr && kids->left > 0) {
                if (whole(i, syn::P_STREAK) == 0) { const float r = std::min(0.99f, f(child, syn::P_RATE)), base = r / (1 - r) * t, chance = base / (1 + base); while (kids->left > 0 && chance > l.next()) born(child, x + dx, y + dy, l.c[n]); }
                else { const float len = (float) std::sqrt((double)dx * dx + dy * dy), gap = std::max(f(child, syn::P_SIZE), 0.01f) * f(i, syn::P_GAP); while (rest < len && kids->left > 0) { born(child, x + dx * rest / len, y + dy * rest / len, l.c[n]); rest += gap; } rest = std::max(0.f, rest - len); }
            }
            x += dx; y += dy; if (life <= 0 || y < -deep) continue;
            l.x[m] = x; l.y[m] = y; l.vx[m] = vx; l.vy[m] = vy; l.va[m] = va; l.a[m] = l.a[n] - va * F; l.size[m] = size; l.life[m] = life; l.rest[m] = rest; l.c[m++] = l.c[n];
        }
        l.n = m; l.gone = 0; if (child >= 0) move(child, t, shape, before);
    }
    /// Smooth, from -1 to 1, by its place and z.
    static float noise(float x, float y, float z) {
        const int X = (int) std::floor((double)x), Y = (int) std::floor((double)y), Z = (int) std::floor((double)z); const float a = x - X, b = y - Y, c = z - Z, u = a * a * (3 - 2 * a), v = b * b * (3 - 2 * b), w = c * c * (3 - 2 * c); float o = 0;
        for (int i = 0; i < 8; i++) {
            const int p = i & 1, q = i >> 1 & 1, r = i >> 2; int h = (int)((uint32_t)(X + p) * 73856093u ^ (uint32_t)(Y + q) * 19349663u ^ (uint32_t)(Z + r) * 83492791u); h = falling::knead(h);
            const float g = ((h & 255) - 127.5f) / 127.5f * (a - p) + (((uint32_t)h >> 8 & 255) - 127.5f) / 127.5f * (b - q) + (((uint32_t)h >> 16 & 255) - 127.5f) / 127.5f * (c - r); o += g * (p == 1 ? u : 1 - u) * (q == 1 ? v : 1 - v) * (r == 1 ? w : 1 - w);
        }
        return o;
    }
    /// Those that are drawn there: 0 under the notes, 1 under the keys, 2 over them.
    template <class O> void draw(Quads &q, O &o, int where) {
        if (at < 0) return; const float unit = o.white(), left = o.edgeX(), line = o.strike(); const int pictures[] = { Skin::BLOB, Skin::CENTRED, Skin::SQUARE, Skin::CIRCLE };
        for (int i = 0; i < SYSTEMS; i++) {
            Lot &l = lots[i]; if (l.n == l.gone || whole(i, syn::P_WHERE) != where || !s->on(syn::LAY_1 + i)) continue; const int k = pictures[whole(i, syn::P_TEX)], white = (int) (f(i, syn::P_LIGHT) * 256 + 0.5f); const float fade = f(i, syn::P_FADE), shrink = f(i, syn::P_SHRINK), solid = f(i, syn::P_OPAC); const bool light = whole(i, syn::P_ADD) != 0, ground = whole(i, syn::P_GROUND) != 0; const float round = f(i, syn::P_RADIUS);
            for (int n = l.gone; n < l.n; n++) {
                const float life = l.life[n], size = l.size[n] * (shrink < 0.001f ? 1 : 1 - std::max(0.f, shrink - life) / shrink), by = solid * (fade < 0.001f ? 1 : 1 - std::max(0.f, fade - life) / fade), y = l.y[n] + (ground ? size * round / o.shape() : 0); if (by < 0.008f || std::fabs(size) * unit < 0.3f) continue;
                const float R = unit * size, X = left + l.x[n] * unit, Y = line - y * unit; if (Y + R < 0 || Y - R > o.under() || X + R < 0 || X - R > o.under() * o.shape()) continue; const float C = R * (float) std::cos((double)l.a[n]) * 0.5f, S = R * (float) std::sin((double)l.a[n]) * 0.5f; const int c = falling::mix(l.c[n], 0xFFFFFF, white);
                q.turned(k, X, Y, -S - C, S - C, S - C, S + C, light ? falling::mix(0, c, (int) (by * 256 + 0.5f)) | Skin::LIGHT : c | falling::clear(by), 2 * std::fabs(R));
            }
        }
    }
};
class Falling {
public:
    // ---- numbers and colours
    static float exp(float x) { return (float) std::exp((double)x); }
    static float sin(float x) { return (float) std::sin((double)x); }
    static float cos(float x) { return (float) std::cos((double)x); }
    static float sqrt(float x) { return (float) std::sqrt((double)x); }
    static float ln(float x) { return (float) std::log((double)x); }
    static float near(float x) { return (float) std::floor((double)x + 0.5f); }
    static float in(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
    static float more(float a, float b) { return a > b ? a : b; }
    static float less(float a, float b) { return a < b ? a : b; }
    /// 0 to 1 from a to b, gently.
    static float ease(float a, float b, float x) { const float t = in((x - a) / more(b - a, 0.0001f), 0, 1); return t * t * (3 - 2 * t); }
    /// From a to b by t 256ths.
    static int mix(int a, int b, int t) { return falling::mix(a, b, t); }
    static int part(float x) { return (int) (in(x, 0, 1) * 256 + 0.5f); }
    static int whiter(int c, float by) { return mix(c, 0xFFFFFF, part(by)); }
    static int dim(int c, float by) { return mix(0, c, part(by)); }
    /// For Quads: how solid a picture is.
    static int clear(float solid) { return falling::clear(solid); }
    static int hash(int a, int b, int c) { return falling::stir(a, b, c); }
    /// 0 to 1.
    static float chance(int h, int shift) { return ((uint32_t)h >> shift & 1023) / 1023.f; }

    // ---- the keys' places
    static float SHIFT(int kind, int p) { static const float A[3][5] = { { -0.0882f, 0.0835f, -0.1575f, -0.0063f, 0.1481f }, { -0.09f, 0.09f, -0.15f, 0, 0.15f }, { -0.081f, 0.095f, -0.155f, 0, 0.155f } }; return A[kind][p]; }
    static int of5(int k) { const int p = k % 12; return p == 1 ? 0 : p == 3 ? 1 : p == 6 ? 2 : p == 8 ? 3 : 4; }
    /// Which file (Skin::FILES) it takes.
    static int file(const Syn &s, bool neon) {
        if (neon) return s.i(syn::N_KEYS); const int y = s.i(syn::STYLE); const bool flat = s.on(syn::FLAT);
        return y < 2 ? flat ? Skin::FLAT9 : Skin::S9 : y == 2 ? flat ? Skin::FLATGLOW : Skin::GLOW : y == 3 ? Skin::S8 : Skin::S7;
    }
    /// How wide a black key is, for a white one's width.
    static float slim(int file) { return file == Skin::S9 || file == Skin::FLAT9 ? 0.63f : file == Skin::S8 ? 0.62f : 0.6f; }
    /// Where the pictures have a black key's middle, from the line between the white ones on: parts of a white key's width.
    static float nudge(int file, int k) { const int p = of5(k); return file == Skin::S9 || file == Skin::FLAT9 ? SHIFT(0, p) : file == Skin::GLOW || file == Skin::FLATGLOW ? SHIFT(1, p) : SHIFT(2, p); }
    /// How high the keyboard is.
    static float high(const Syn &s, bool neon, int keys, float w, float h) {
        const int y = s.i(syn::STYLE); const float all = (neon ? 0.158f : y == 3 ? 0.16f : y == 4 ? 0.165f : 0.158f * s.f(syn::KB_H)) / std::max(1, keys) * 128 * (w / h) / (16 / 9.f); return less(neon ? less(all, 0.151f) : all, 0.4f) * h;
    }

    // ---- what is remembered of the song: which note each key had, 120 times a second
    static constexpr int STEP = 8333, KEEP = 128;
    std::shared_ptr<Song> song; notes::Sight see; int64_t at[KEEP]; int look[KEEP + 1][128], from[KEEP + 1][128];
    explicit Falling(std::shared_ptr<Song> s) : song(std::move(s)) { see.over(&song->all); for (int64_t &a : at) a = -1; }
    /// (while the song may be read: Scene::build)
    void fill(int slot, int64_t us) { const int64_t t = us / song->unit; for (int k = 0; k < 128; k++) { notes::Seen o; int hard; const bool on = notes::sounding(see, k, (int)t, &o, &hard, 1) > 0; look[slot][k] = on ? o.color : -1; from[slot][k] = on ? o.start : 0; } }
    /// The slot of what was at step b.
    int step(int64_t b) { const int i = (int) (b & KEEP - 1); if (at[i] != b) { at[i] = b; fill(i, b * STEP); } return i; }
    int seen(int slot, int k) { return look[slot][k]; }

    // ---- one frame
    const Syn *s = nullptr; bool neon, fx, played; int kind, notes, board, ground; const Skin *skin = nullptr; const std::vector<Tint> *tints = nullptr; int64_t now; float calm; float u, w, h, nx, wide, unit, line, room, K, gloss, scale;       // (K: the keyboard's height; unit: a white key's width; line: where the keys begin)
    int first, last; float x[128] = {}, cx[128] = {}; bool black[128] = {}; bool cut; float cutBy;
    int lit[128] = {}; float level[128] = {};
    Motes motes;
    /// many: how many notes begin in the picture; most: in the song's fullest one; keyboard: it is shown. What depends on how full it is changes with it little by little, or not at all: a jump would show.
    void begin(const Syn &syn, bool isNeon, const Skin *pictures, const std::vector<Tint> &colours, int64_t us, int64_t many, double most, float unitPx, float W, float H, float left, float width, float white, float keyLine, bool keyboard, float shine) {
        s = &syn; neon = isNeon; skin = pictures; tints = &colours; now = us; calm = 1 - ease(2048, 8192, many); u = unitPx; w = W; h = H; nx = left; wide = width; unit = white; line = keyLine; room = h - line; played = keyboard; K = keyboard ? room : 0; gloss = shine; board = file(syn, neon);
        kind = neon ? s->i(syn::N_NOTES) : s->i(syn::STYLE) == 0 ? 1 : s->i(syn::STYLE) == 2 ? 2 : 0; notes = kind == 1 ? Skin::NOTE10 : kind == 2 ? Skin::NOTEGLOW : Skin::NOTE9; fx = neon && s->on(syn::N_FX); scale = more(0.25f, h / 1440);
        const int m = s->i(syn::LEN); const double full = most / 4096 * (m == 2 ? 2.5 : 1.25); cut = !neon && m > 0 && full > s->v[syn::DENS]; cutBy = s->f(syn::LEN_BY);
    }
    template <class S> void keys(int a, int z, const S &o) { first = a; last = z; for (int k = 0; k < 128; k++) { black[k] = falling::black(k); if (k >= a && k <= z) { x[k] = o.left(k); cx[k] = o.wide(k); } } }
    /// The colours of a note at its left and right.
    int left(int k, const Tint *t) { const int c = t->primary & 0xFFFFFF; if (!fx) return c; const int p = s->i(syn::N_PRESET); return p == 0 ? rainbow(k) : p == 1 ? 0xFF8505 : p == 3 ? s->i(syn::N_CUSTOM) : c; }
    int right(int k, const Tint *t) { return fx && s->i(syn::N_PRESET) == 1 ? 0xFFDE14 : left(k, t); }
    static int rainbow(int k) {
        const float p = in(k / 127.f, 0, 1) * 5.5f; const int i = (int) p; const float t = p - i, up = 0.035f + 0.965f * t, down = 1 - 0.965f * t; const int a = (int) (up * 255 + 0.5f), b = (int) (down * 255 + 0.5f), l = 9, f = 255;
        return i == 0 ? f << 16 | a << 8 | l : i == 1 ? b << 16 | f << 8 | l : i == 2 ? l << 16 | f << 8 | a : i == 3 ? l << 16 | b << 8 | f : i == 4 ? a << 16 | l << 8 | f : f << 16 | l << 8 | b;
    }

    // ---- behind the notes
    /// The background's colour; its own: what the app is set to, or -1.
    int back(int own) { if (neon) return ground = own >= 0 ? own : s->i(syn::N_BACK); if (!s->on(syn::BG)) return ground = 0; const int y = s->i(syn::STYLE); return ground = dim(own >= 0 ? own : y == 0 ? 0x252525 : y == 2 ? 0x0A0A0A : 0x303030, s->f(syn::BG_A)); }
    /// The lines between the keys; b: the background.
    void lines(Quads &q, int b) {
        if (neon) { if (!s->on(syn::N_GRID)) return; const float a = more(u, near(0.65f * h / 900)); for (int k = first + 1; k <= last; k++) if (!black[k]) q.rect(near(x[k]), 0, a, line, mix(b, 0x171717, 154)); return; }
        if (!s->on(syn::BG)) return; const int y = s->i(syn::STYLE), t = part(s->f(syn::LINE_A)); const float a = more(u, near(unit * 0.04f));
        for (int k = first; k <= last; k++) if (k % 12 == 0 || k % 12 == 5) { if (k == 0) continue; q.rect(near(x[k] - a / 2), 0, a, line, mix(b, y == 0 ? k % 12 == 0 ? 0x505050 : 0x323232 : y == 2 ? 0x1E1E1E : 0x505050, t)); }
    }
    /// A line across at Y where a bar or a beat begins; ticks: the notes go by those.
    void bar(Quads &q, int b, float y, bool beat, bool ticks) {
        if (neon) { if (!s->on(syn::N_GRID)) return; const float a = more(u, near(h / 900 * (beat ? 0.6f : 0.85f))); q.rect(nx, near(y), wide, a, mix(b, 0x171717, beat ? 128 : 218)); return; }
        if (beat || !ticks || !s->on(syn::BG)) return; const int o = s->i(syn::STYLE); const float a = more(u, near(unit * 0.04f)); q.rect(nx, near(y - a / 2), wide, a, mix(b, o == 0 ? 0x323232 : o == 2 ? 0x1E1E1E : 0x505050, part(s->f(syn::LINE_A))));
    }
    bool beats() { return neon && s->on(syn::N_GRID); }

    // ---- notes
    bool shows() { return neon || s->on(syn::LAY_NOTES); }
    /// Notes are to be shorter where they lie on top of each other: by the classic look's length mode.
    bool shortens() { return cut; }
    /// How int64_t a note is still drawn that would be H high, when the next one on its key begins rows after it: only by what the song has there, so that it stays the same all the way down.
    float shorter(float H, float rows) {
        if (rows <= 0 || H <= rows) return H; float by = in((H / rows - 1) / more(1, s->f(syn::DENS) * 8), 0, 1) * cutBy; if (s->i(syn::LEN) == 2) by = less(1, by * 1.5f);
        return more(more(less(H, least()), rows * 0.4f), (float) std::floor((double)H * (1 - by)));
    }
    float least() { return neon ? 0 : s->f(syn::MIN_H) * u; }
    /// 1 up to a notes, 0 from b on.
    static float few(int many, int a, int b) { return in((b - many) / (float) (b - a), 0, 1); }
    /// A note on key k, W wide. many: how many there would be on this key, were they all as far apart as this one and the next (and that is so all the way down: nothing may change while it falls); so many that round ones would only cost time are drawn simply.
    void note(Quads &q, int k, float X, float Y, float W, float H, const Tint *t, int many) {
        const bool dark = black[k]; int l = left(k, t), r = right(k, t); const bool plain = many > 320;
        if (neon) { const float in = less(0.7f * more(0.5f, h / 900), W * 0.07f); X += in; W -= in * 2; } else if (dark) { l = mix(l, 0, 77); r = mix(r, 0, 77); }
        if (fx) { glass(q, X, Y, W, H, l, r, many); return; }
        const int o = notes + (dark && kind == 0 ? 3 : 0), how = neon || kind == 1 ? 0 : Skin::HARD; const float a = W * skin->tall(o), b = W * skin->tall(o + 2); float e = near(a), f = near(b);        // (whole pixels, all that a note is made of: where two parts meet in the middle of a pixel, rounding decides from one picture to the next whether either has it, and short notes would come and go)
        if (H <= 2 * u && (plain || neon) || W < 3 * u) { q.rect(X, Y, W, H, l, r, r, l); return; }
        if (neon) { if (H < e + f) { e = near(a * H / more(a + b, 0.001f)); f = H - e; } }
        else {
            const float least = 2 * (dark && kind == 1 ? a * unit / W : a), grow = few(many, 240, 320); if (H < least && grow > 0) { const float to = near(H + (least - H) * grow); Y -= near((to - H) / 2); H = to; }
            if (H < e + f) { if (plain || H <= 5 * u) { q.cut(o + 1, X, Y, W, H, l | how, r | how, W, false, 0, 0, 1, 1); return; } e = near(a * H / more(a + b, 0.001f)); f = H - e; }
        }
        q.cut(o + 1, X, Y + e, W, H - e - f, l | how, r | how, W, false, 0, 0, 1, 1); q.cut(o, X, Y, W, e, l | how, r | how, W, false, 0, 0, 1, 1); q.cut(o + 2, X, Y + H - f, W, f, l | how, r | how, W, false, 0, 0, 1, 1);
        if (neon && s->on(syn::N_OUTLINE) && many < 160 && H > 5 * u && W > 5 * u) frame(q, X, Y, W, H, u, clear(0.65f * few(many, 80, 160)) | 0x1F1F1F);
        if (gloss > 0 && H - e - f > u && W > 8 * u) { const int g = (int) (130 * gloss) * 0x010101 | Skin::LIGHT, z = Skin::LIGHT; q.rect(X + W * 0.22f, Y + e, W * 0.1f, H - e - f, z, g, g, z); q.rect(X + W * 0.32f, Y + e, W * 0.1f, H - e - f, g, z, z, g); }
    }
    static void frame(Quads &q, float X, float Y, float W, float H, float a, int c) { q.rect(X, Y, W, a, c); q.rect(X, Y + H - a, W, a, c); q.rect(X, Y + a, a, H - 2 * a, c); q.rect(X + W - a, Y + a, a, H - 2 * a, c); }
    /// The neon effects' note: glass with a bright line in it, and light around it.
    void glass(Quads &q, float X, float Y, float W, float H, int l, int r, int many) {
        const bool plain = many > 320 || H <= 5 * u; if (H <= 2 * u || W < 3 * u) { q.rect(X, Y, W, H, l, r, r, l); return; }
        const float close = few(many, 24, 64), inner = few(many, 60, 140); if (close > 0 && s->on(syn::N_HALO) && s->v[syn::N_HALO_BY] > 0 && H > 2 * u) {
            const float g = s->f(syn::N_SPREAD) * h / 1440 * (0.25f + 0.75f * close); const int o = clear(in(0.24f + 0.6f * s->f(syn::N_HALO_BY) * 0.5f, 0, 1) * close), a = dim(l, 0.85f) | o, b = dim(r, 0.85f) | o; const float z = 0.5f / 32;
            if (g >= 2 * u) {
                q.cut(Skin::EDGE, X - g, Y, g, H, a, a, g, false, 1, 0, z, 1); q.cut(Skin::EDGE, X + W, Y, g, H, b, b, g, false, z, 0, 1, 1); q.turned(Skin::EDGE, X + W / 2, Y - g / 2, 0, -g / 2, W / 2, 0, a, g); q.turned(Skin::EDGE, X + W / 2, Y + H + g / 2, 0, g / 2, W / 2, 0, b, g);
                q.cut(Skin::CORNER, X - g, Y - g, g, g, a, a, g, false, 1, 1, z, z); q.cut(Skin::CORNER, X + W, Y - g, g, g, b, b, g, false, z, 1, 1, z); q.cut(Skin::CORNER, X - g, Y + H, g, g, a, a, g, false, 1, z, z, 1); q.cut(Skin::CORNER, X + W, Y + H, g, g, b, b, g, false, z, z, 1, 1);
            }
        }
        // (the picture of the chosen style shines through a little, as on glass)
        const float e = near(less(less(5 * u, W * 0.23f), H * 0.23f)); const bool soft = s->on(syn::N_SOFT); const int body = kind == 0 && W < unit * 0.9f ? Skin::NOTE9 + 3 : notes;
        if (plain || e < u) q.cut(Skin::GLASS, X, Y, W, H, l, r, W, false, 0, 0, 1, 1);
        else {
            q.cut(Skin::GLASS, X, Y + e, W, H - 2 * e, l, r, W, false, 0, 0, 1, 1); const float a = near(e * 0.4f), i = e * 0.5f, j = e * 0.12f;
            q.cut(Skin::GLASS, X + j, Y + a, W - 2 * j, e - a, l, r, W, false, 0, 0, 1, 1); q.cut(Skin::GLASS, X + j, Y + H - e, W - 2 * j, e - a, l, r, W, false, 0, 0, 1, 1); q.cut(Skin::GLASS, X + i, Y, W - 2 * i, a, l, r, W, false, 0, 0, 1, 1); q.cut(Skin::GLASS, X + i, Y + H - a, W - 2 * i, a, l, r, W, false, 0, 0, 1, 1);
            if (soft && close > 0) { const int c = clear(0.45f * close), v = l | c, z = r | c; q.rect(X, Y + a, j, e - a, v); q.rect(X + W - j, Y + a, j, e - a, z); q.rect(X, Y + H - e, j, e - a, v); q.rect(X + W - j, Y + H - e, j, e - a, z); q.rect(X + j, Y, i - j, a, v); q.rect(X + W - i, Y, i - j, a, z); q.rect(X + j, Y + H - a, i - j, a, v); q.rect(X + W - i, Y + H - a, i - j, a, z); q.rect(X - 0.5f * u, Y + e, u, H - 2 * e, v); q.rect(X + W - 0.5f * u, Y + e, u, H - 2 * e, z); }
            if (inner > 0) q.cut(body + 1, X + j, Y + e, W - 2 * j, H - 2 * e, 0xFFFFFF | clear(0.12f * inner), 0xFFFFFF | clear(0.12f * inner), W, false, 0, 0, 1, 1);
        }
        if (W >= 4 * u && H >= 3 * u) { const float by = s->f(syn::N_CORE) * 0.43f; const int c = dim(whiter(mix(l, r, 128), 0.78f), less(1, by)) | Skin::LIGHT; const float d = near(less(e * 0.4f, H / 4)); q.cut(Skin::CORE, X + W * 0.12f, Y + d, W * 0.76f, H - 2 * d, c, c, W, false, 0, 0, 1, 1); }
        if (!plain && H >= 6 * u) { const float g = 2 * u; const int a = dim(l, 0.25f) | Skin::LIGHT, b = dim(r, 0.25f) | Skin::LIGHT; q.rect(X + e * 0.5f, Y, W - e, g, a, b, b, a); q.rect(X + e * 0.5f, Y + H - g, W - e, g, a, b, b, a); }
        if (inner > 0 && s->on(syn::N_OUTLINE) && H > 6 * u && W > 6 * u) frame(q, X, Y, W, H, u, clear(0.3f * inner));
        if (gloss > 0 && H > 8 * u && W > 8 * u) { const int g = (int) (90 * gloss) * 0x010101 | Skin::LIGHT, z = Skin::LIGHT; q.rect(X + W * 0.16f, Y + e, W * 0.12f, H - 2 * e, z, g, g, z); }
    }

    // ---- which keys sound, how bright and in which colours
    /// After the notes: what the light is made from. sounding: each key's colour now, or nullptr.
    void sound(const Tint *const *sounding) {
        fill(KEEP, now); const int64_t b = now / STEP;
        for (int k = 0; k < 128; k++) {
            lit[k] = -1; level[k] = 0; if (k < first || k > last) continue;
            if (sounding[k] != nullptr) { level[k] = 1; lit[k] = 0; continue; }
            if (neon) for (int i = 0; i < 15 && b - i >= 0; i++) { const int o = step(b - i); if (look[o][k] < 0) continue; const float t = in(1 - (now - (b - i) * STEP) / 120000.f, 0, 1); level[k] = fx ? t * t * (3 - 2 * t) : t; lit[k] = 1 + look[o][k]; break; }
        }
        tone = sounding; motes.follow(*this, now);
    }
    const Tint *const *tone = nullptr; const Tint *of(int i) const { return &(*tints)[(size_t)i < tints->size() ? (size_t)i : 0]; }
    const Tint *tint(int k) const { return lit[k] < 0 ? nullptr : lit[k] == 0 ? tone[k] : of(lit[k] - 1); }

    // ---- between the notes and the keys
    void low(Quads &q) { if (!neon) motes.draw(q, *this, 0); }
    void middle(Quads &q) { if (neon) return; motes.draw(q, *this, 1); if (s->on(syn::SPARK) && s->on(syn::LAY_SPARK)) sparks(q); }
    /// Each step a key sounds it throws sparks with some chance; they are gone when it stops.
    void sparks(Quads &q) {
        const int kind = s->i(syn::SPARK_TEX); const float white = s->f(syn::SPARK_L), odds = kind == 0 ? 0.5f : kind == 1 ? 0.8f : 0.9f, small = (K > 0 ? K : h * 0.15f) / h / 0.15f; const int64_t b = now / (2 * STEP);
        for (int i = 1; i < 19; i++) {        // (what falls off lives longer, and goes on by itself)
            if (b - i < 0) break; const int o = step((b - i) * 2); const float age = (now - (b - i) * 2 * STEP) / 1e6f, n = age * 60;
            for (int k = first; k <= last; k++) if (look[o][k] >= 0) {
                const int g = hash((int) (b - i), k, 3); if ((g & 1023) >= (kind == 0 ? 20 : 10)) continue; const int d = hash((int) (b - i), k, 4); const float vy = chance(d, 0) * 0.003f, up = vy * n - 0.0005f * n * n; if (up < 0 || age >= 0.3f) continue;
                const float a = chance(d, 10) * 2 - 1, r = unit * (0.2f + 0.5f * chance(d, 20)), X = x[k] + cx[k] / 2 + (chance(g, 10) - 0.5f) * 0.01f * n * wide * small, Y = line - up * wide * small; q.turned(Skin::DEBRIS, X, Y, r * (sin(a) + cos(a)) * -0.5f, r * (cos(a) - sin(a)) * -0.5f, r * (cos(a) - sin(a)) * -0.5f, r * (sin(a) + cos(a)) * 0.5f, 0xFFFFFF, 2 * r);
            }
        }
        for (int k = first; k <= last; k++) if (lit[k] == 0) {
            const int c = whiter(left(k, tone[k]), white); const float W = cx[k];
            for (int i = 0; i < 13; i++) {
                if (b - i < 0 || !born(b - i, k)) break; const float age = (now - (b - i) * 2 * STEP) / 1e6f; if (age >= 0.2f) break; const int g = hash((int) (b - i), k, 1); if (chance(g, 0) >= odds) continue;
                const int d = hash((int) (b - i), k, 5); const float bright = 1 - std::fabs(age * 10 - 1), big = 0.7f + 0.3f * bright, R = W * big * (kind == 0 ? 1.4f : kind == 1 ? 1.5f : 1.6f) * 0.7071f, a = (chance(d, 0) * 2 - 1) / 5, r1 = chance(g, 10), r2 = chance(g, 20);
                const float X = x[k] + W * (kind == 0 ? 0.4f + 0.2f * r1 : kind == 1 ? 0.2f + 0.6f * r1 : 0.7f - 0.4f * r1), Y = line - W * (kind == 0 ? 0.2f * r2 : kind == 1 ? 0.12f * r2 : -0.4f * r2), t = kind == 2 ? 1.7f : 1, C = R * cos(a), S = R * sin(a), way = ((uint32_t)d >> 12 & 1) == 0 ? 1 : -1;
                q.turned(kind == 0 ? Skin::SPARK : kind == 1 ? Skin::SPARK_ROUND : Skin::FLAME, X, Y, C * way, -S * t * way, S, C * t, c, 2 * R);
            }
        }
    }
    /// Whether what key k threw at step b (a 60th of a second) is still its own: it has sounded since; and, if it is set so, with the same note.
    bool born(int64_t b, int k) { const int o = step(b * 2); return look[o][k] >= 0 && (!s->on(syn::SPARK_NEW) || from[o][k] == from[KEEP][k]); }

    // ---- the keyboard
    /// bar: the colour of the strip over the keys if it is not to be the picture's, or -1.
    void keyboard(Quads &q, int bar) {
        const int whites[] = { 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6 }; const bool all = neon || s->on(syn::LAY_KEYS); q.rect(nx, line, wide, h - line, all ? 0 : ground); if (!all) return;
        const bool seven = board == Skin::S7, eight = board == Skin::S8, glow = board >= Skin::GLOW, nine = !seven && !eight && !glow, seen = !neon || s->on(syn::N_LIT);
        const float strip = K * (glow ? 0.02f : seven ? 0.05f : eight ? 0.07f : neon ? 0.05f : 0.045f), y = line + strip, H = K - strip; const int a = falling::black(first) ? first - 1 : first, z = falling::black(last) ? last + 1 : last, how = glow && !neon ? Skin::HARD : 0;
        const float cream = s->f(syn::KB_W) + 0.2f; const int up = neon ? 0xADADAD : nine ? 0xFF0000 | (int) (less(1, 0.98f * cream) * 255 + 0.5f) << 8 | (int) (less(1, 0.9f * cream) * 255 + 0.5f) : 0xFFFFFF; float X = nx - (falling::black(first) ? unit * (1 - slim(board) / 2) : 0); bool was = false;
        for (int k = a; k <= z; k++) if (!falling::black(k)) {
            const Tint *t = k < 128 && k >= first && k <= last && seen ? tint(k) : nullptr; const float by = t == nullptr ? 0 : level[k]; const bool down = t != nullptr && (neon || lit[k] == 0); const int part = Skin::KEYS + whites[k % 12];
            if (neon) { white(q, k, a, z, part, X, y, H, up, up, 0); if (down) white(q, k, a, z, part, X, y, H, left(k, t) | clear(by), right(k, t) | clear(by), Skin::DOWN); }
            else { const int c = down ? left(k, t) : up; white(q, k, a, z, part, X, y, H, c | how, c | how, down ? Skin::DOWN : 0); }
            if (nine && k > a) {
                const bool beside = falling::black(k - 1), on = beside && k - 1 >= first && lit[k - 1] == 0 && seen; const float at = beside && k - 1 >= first ? x[k - 1] + cx[k - 1] : X;
                if (neon) { if (beside) shade(q, on ? Skin::SHADOW_DOWN : Skin::SHADOW, X, y, H, unit); }
                else if (down) { if (!was) shade(q, Skin::SHADOW_LARGE, X, y, H, w); if (beside) shade(q, on ? Skin::SHADOW_DOWN : Skin::SHADOW, at, y, H, w); }
                else if (beside && !on) shade(q, Skin::SHADOW_DOWN, at, y, H, w);
            } else if (nine && neon) shade(q, Skin::SHADOW_LARGE, X, y, H, unit);
            was = down; X += unit;
        }
        if (fx) q.rect(nx, line, wide, strip, bar >= 0 ? bar : 0x030405); else { q.picture(Skin::BAR, nx, line, wide, strip, 0xFFFFFF, strip, true, false); if (bar >= 0) { if (glow) q.rect(nx, line, wide, strip, bar); else { const float r = near(strip * 3 / 11); q.rect(nx, y - r, wide, r, bar); } } }
        for (int k = first; k <= last; k++) if (black[k]) {
            const Tint *t = seen ? tint(k) : nullptr; const float by = t == nullptr ? 0 : level[k]; const bool down = t != nullptr && (neon || lit[k] == 0); const float top = y - K * (eight ? 0.023f : seven ? 0 : neon ? 0.015f - 0.009f * by : down ? 0.006f : 0.015f), end = h - K / (seven ? neon ? 2.5f : 2.755f : eight && !neon ? 2.8f : 2.9f), more = neon ? 1.5f * u : 0; const int p = Skin::BLACKS + of5(k);
            if (neon) { q.picture(p, x[k] - more, top, cx[k] + 2 * more, end - top, 0xFFFFFF, cx[k], false, false); if (down) q.cut(p + 5, x[k] - more, top, cx[k] + 2 * more, end - top, left(k, t) | clear(by), right(k, t) | clear(by), cx[k], false, 0, 0, 1, 1); }
            else q.picture(down ? p + 5 : p, x[k], top, cx[k], end - top, (down ? left(k, t) : 0xFFFFFF) | how, cx[k], false, false);
        }
        if (nine && !neon && s->on(syn::LABELS) && s->v[syn::LABEL_BY] > 0) for (int k = first; k <= last; k++) if (k % 12 == 0) label(q, k);
    }
    /// A white key; the outermost ones are whole on their outer side.
    void white(Quads &q, int k, int a, int z, int part, float X, float y, float H, int l, int r, int down) {
        if (k != a && k != z) { q.cut(part + down, X, y, unit, H, l, r, unit, false, 0, 0, 1, 1); return; }
        const float at = k % 12 == 5 ? 0.3f : k % 12 == 11 ? 0.7f : 0.5f; q.cut((k == a ? Skin::WHOLE : part) + down, X, y, unit * at, H, l, l, unit, false, 0, 0, at, 1); q.cut((k == z ? Skin::WHOLE : part) + down, X + unit * at, y, unit * (1 - at), H, r, r, unit, false, at, 0, 1, 1);
    }
    void shade(Quads &q, int k, float X, float y, float H, float most) { const float W = less(most, H / skin->tall(k)); q.picture(k, X, y, W, H, 0xFFFFFF, W, false, false); }
    void label(Quads &q, int k) {
        const int n = k / 12 - (s->on(syn::C4) ? 1 : 0), letters = n < 0 || n > 9 ? 3 : 2; const float e = unit * 0.42f * s->f(syn::LABEL_BY) / 0.8f * s->f(syn::KB_H) * (letters > 2 ? 0.8f : 1), step = e * (letters > 2 ? 0.55f : 0.72f); if (e < 3 * u) return;
        float X = x[k] + unit / 2 - step * (letters - 1) / 2; const float y = h - unit * 0.25f - e * 0.86f; const int c = clear(k == 60 ? 0.64f : 0.36f) | 0xFFFFFF;
        for (int i = 0; i < letters; i++) { const int g = i == 0 ? 10 : n < 0 ? i == 1 ? 11 : -n : n > 9 ? i == 1 ? n / 10 : n % 10 : n; q.picture(Skin::LETTERS + g, X - e * 20 / 56, y, e * 40 / 56, e, c, e * 40 / 56, false, false); X += step; }
    }

    // ---- over all
    void high(Quads &q) {
        if (neon) { if (!played) return; if (fx) edge(q); if (s->on(syn::N_LIT) && s->on(syn::N_GLOW)) glows(q); if (fx) hits(q); else if (s->on(syn::N_PARTS)) contacts(q); return; }
        motes.draw(q, *this, 2); if (s->on(syn::FLARE) && s->on(syn::LAY_FLARE)) flares(q); if (s->on(syn::SPARK) && s->on(syn::LAY_GLOW)) haze(q);
    }
    void haze(Quads &q) {
        const float by = 0.15f * s->f(syn::SPARK_G); if (by <= 0) return; const int kind = s->i(syn::SPARK_TEX); const float odds = kind == 0 ? 0.5f : kind == 1 ? 0.8f : 0.9f; const int64_t b = now / (2 * STEP);
        for (int k = first; k <= last; k++) if (lit[k] == 0) for (int i = 0; i < 13; i++) {
            if (b - i < 0 || !born(b - i, k)) break; const float age = (now - (b - i) * 2 * STEP) / 1e6f; if (age >= 0.2f) break; const int g = hash((int) (b - i), k, 2); if (chance(g, 0) >= odds) continue;
            const float R = cx[k] * 1.8f, X = x[k] + cx[k] * (0.4f + 0.2f * chance(g, 10)), Y = line - cx[k] * 0.2f * chance(g, 20) - K * 0.02f; q.picture(Skin::HAZE, X - R, Y - R, 2 * R, 2 * R, 0xFFFFFF | clear(by * (1 - std::fabs(age * 10 - 1))), 2 * R, false, false);
        }
    }
    void flares(Quads &q) {
        const float in = more(0.001f, s->f(syn::FLARE_IN)), out = more(0.001f, s->f(syn::FLARE_OUT)), by = s->f(syn::FLARE_BY), low = s->f(syn::FLARE_LOW), H = unit * s->f(syn::FLARE_H) * h / w; const int n = (int) less(KEEP - 2, (in + out) * 120 + 2); const int64_t b = now / STEP, a = b - n < 0 ? 0 : b - n;
        const int white = part(s->f(syn::FLARE_L));
        for (int k = first; k <= last; k++) {
            float e = look[step(a)][k] >= 0 ? 1 : 0; int c = -1;
            for (int64_t i = a; i <= b; i++) { const int o = look[step(i)][k]; const float t = (i == b ? now - b * STEP : STEP) / 1e6f; if (o >= 0) { c = o; e = less(1, e + t / in); } else e = more(0, e - t / out); }
            if (lit[k] == 0) c = 0; if (e <= 0 || c < 0) continue; const int rgb = mix(left(k, lit[k] == 0 ? tone[k] : of(c)), 0xFFFFFF, white); const float X = x[k] - unit * 0.08f, W = cx[k] + unit * 0.16f;
            if (by > 0) { const int o = dim(rgb, e * by) | Skin::LIGHT; q.cut(Skin::FLARE, X, line - H * 0.6f, W, H * 0.6f, o, o, W, false, 0, 1, 1, 0.4f); } if (low > 0) { const int o = dim(rgb, e * low) | Skin::LIGHT; q.cut(Skin::FLARE, X, line, W, H * 0.4f, o, o, W, false, 0, 0.4f, 1, 0); }
        }
    }

    // ---- the neon look's light
    void edge(Quads &q) {
        if (!s->on(syn::N_LIT) || !s->on(syn::N_GLOW)) return; const float by = s->f(syn::N_GLOW_BY), a = more(u, near(h / 1440 * 1.8f)); if (by <= 0) return; const int p = s->i(syn::N_PRESET);
        for (int k = first; k <= last; k++) { const Tint *t = tint(k); int c = t != nullptr ? left(k, t) : p == 0 ? rainbow(k) : p == 1 ? 0xFFB308 : p == 3 ? s->i(syn::N_CUSTOM) : of(0)->primary & 0xFFFFFF; const float e = less(1, level[k]); c = whiter(c, e * 0.35f); if (!black[k]) q.rect(x[k], line - a, unit, a, dim(c, (0.18f + 0.7f * e) * by) | Skin::LIGHT); else if (e > 0) q.rect(x[k], line - a, cx[k], a, dim(c, 0.7f * e * by) | Skin::LIGHT); }
    }
    void glows(Quads &q) {
        const float by = s->f(syn::N_GLOW_BY); if (by <= 0) return; const float z = more(0.5f, h / 900);
        for (int k = first; k <= last; k++) { const Tint *t = tint(k); if (t == nullptr) continue; const float e = level[k] * by, R = less(cx[k] * 2.6f, K * 0.85f), H = less(K * 0.55f, more(18 * z, cx[k] * 2.2f)), X = x[k] + cx[k] / 2; const int l = left(k, t), r = right(k, t);
            q.cut(Skin::SOFT, X - R, h - K * 0.58f - K * 0.75f, 2 * R, K * 1.5f, dim(l, e * 0.7f) | Skin::LIGHT, dim(r, e * 0.7f) | Skin::LIGHT, 2 * R, false, 0, 0, 1, 1); q.cut(Skin::SOFT, X - R * 0.825f, line - H / 2, R * 1.65f, H, dim(l, e * 1.1f) | Skin::LIGHT, dim(r, e * 1.1f) | Skin::LIGHT, R * 1.65f, false, 0, 0, 1, 1); }
    }
    void contacts(Quads &q) {
        const float z = more(0.5f, h / 900); const int o = s->i(syn::N_LOOK);
        for (int k = first; k <= last; k++) { const Tint *t = tint(k); if (t == nullptr) continue; for (int i = 0; i < 3; i++) {
            const float p = (now % 24000000) / 240000.f + (k - first) * 0.618034f + i / 3.f, age = p - (int) p, e = level[k] * (1 - age) * 0.65f, drift = sin((k - first) * 2.1f + i * 4.7f), R = more(5 * z, cx[k] * (0.6f - age * 0.25f)) / 2, X = x[k] + cx[k] / 2 + drift * age * cx[k] * 0.7f, Y = line - age * more(cx[k] * 1.6f, 35 * z), a = -drift * age;
            q.turned(o == 0 ? Skin::SPARK : o == 1 ? Skin::SPARK_ROUND : Skin::FLAME, X, Y, R * cos(a), R * sin(a), -R * sin(a), R * cos(a), mix(left(k, t), right(k, t), 128) | clear(e), 2 * R); } }
    }
    static constexpr int HITS = 384, BOLTS = 6144;  int hitKey[HITS], hitLook[HITS], hitFrom[HITS]; float hitAge[HITS], hitBy[HITS]; bool hitOne[HITS];
    /// Where notes began not int64_t ago.
    void hits(Quads &q) {
        const float peak = less(more(s->f(syn::N_HIT_PEAK), s->f(syn::N_HIT_IN)), s->f(syn::N_HIT_LONG)) / 1000, start = s->f(syn::N_HIT_IN) / 1000, big = s->f(syn::N_HIT_LONG) / 1000, end = more(s->f(syn::N_HIT_OUT) / 1000, big), last = s->f(syn::N_LAST) / 1000, keep = more(end, last); const bool stack = s->on(syn::N_STACK);
        const int64_t b = now / STEP; const int back = (int) (keep * 1e6f / STEP) + 1; int n = 0, live = 0; for (int k = first; k <= this->last; k++) { bool any = look[KEEP][k] >= 0; for (int i = 0; i <= back && b - i >= 0 && !any; i += 2) any = look[step(b - i)][k] >= 0; if (any) live++; }
        const int each = (int) less(stack ? 12 : 4, more(1, HITS / more(1, live)));       // (so that every key gets its share)
        for (int k = first; k <= this->last && n + each <= HITS; k++) {
            int before = -1, many = 0; const int a = n;
            for (int i = -1; i <= back && b - i >= 0; i++) {
                const int o = i < 0 ? KEEP : step(b - i); if (look[o][k] < 0) continue; const int f = from[o][k]; if (f == before) continue; before = f; const float age = (now - (int64_t) f * song->unit) / 1e6f; if (age < 0) continue; if (age >= keep) break; many++; if (n - a >= each) continue;
                hitKey[n] = k; hitLook[n] = look[o][k]; hitFrom[n] = f; hitAge[n] = age; hitOne[n] = stack || n == a; n++;
            }
            for (int i = a; i < n; i++) hitBy[i] = stack ? 1 : 1 + 0.12f * less(5, sqrt(many - 1));
        }
        if (n == 0) return; const int o = s->i(syn::N_HIT_TINT), Q = s->i(syn::N_QUALITY); const float power = s->f(syn::N_HIT), below = s->on(syn::N_LIT) && s->on(syn::N_GLOW) ? s->f(syn::N_GLOW_BY) : 0;
        if (power > 0) for (int i = 0; i < n; i++) if (hitOne[i] && hitAge[i] < end) {
            const int k = hitKey[i]; const Tint *t = of(hitLook[i]); const int l = left(k, t), r = right(k, t), c = o == 0 ? 0xFFFFFF : o == 1 ? t->primary & 0xFFFFFF : o == 2 ? mix(l, r, 128) : s->i(syn::N_HIT_OWN);
            const float age = hitAge[i], rise = ease(0, start, age), pulse = rise * (1 - ease(peak, big, age)), slow = rise * (1 - ease(peak, end, age)), I = power * hitBy[i], X = x[k] + cx[k] / 2, wideness = more(cx[k] * 3.3f, 82 * scale), H = 0.7071f;
            soft(q, X, line, wideness * 0.46f * H, 30 * scale * H, 0.34f * I * slow, c, below); soft(q, X, line, wideness * 0.42f * H, 2.4f * scale * H, 1.8f * I * pulse, whiter(c, 0.25f * pulse), below); soft(q, X, line - 9 * scale, in(wideness / scale * 0.15f, 12, 24) * scale * H, 18 * scale * H, 0.55f * I * pulse, c, 1); soft(q, X, line, 5 * scale, 3.4f * scale, 3.8f * I * pulse, whiter(c, 0.93f * pulse), below);
            if (s->on(syn::N_RINGS)) { const float p = in(age / end, 0, 1), A = 1 - exp(-rise * (1 - p) * (1 - p) * s->f(syn::N_RING_BY) * I), R = (7 + 48 * p) * scale / 0.86f; if (A > 0.004f) half(q, Skin::RING, X, line, R * 1.22f, R * 0.48f, dim(c, A), below); }
            if (s->on(syn::N_RAYS)) { const float A = 1 - exp(-pulse * s->f(syn::N_RAY_BY) * 1.1f * I), R = 80 * scale; if (A > 0.004f) half(q, Skin::RAYS, X, line, R, R, dim(c, A), below); }
        }
        if (!s->on(syn::N_PARTS) || !s->on(syn::N_BOLTS)) return; float want = s->f(syn::N_COUNT); if (Q == 1) want = less(want, 8); else if (Q == 2) want = less(want, 12); if (s->on(syn::N_ADAPTIVE)) want *= 0.35f + 0.65f * calm; const int each2 = (int) less(near(want), BOLTS / n);
        for (int i = 0; i < n; i++) if (hitAge[i] < last) {
            const int k = hitKey[i]; const Tint *t = of(hitLook[i]); const int l = left(k, t), r = right(k, t); const float age = hitAge[i], life = age / last, fade = (1 - life) * (1 - life) * ease(0, 0.008f, age), damp = exp(-2.8f * age), way = (1 - damp) / 2.8f, X = x[k] + cx[k] / 2;
            for (int j = 0; j < each2; j++) {
                const int g = hash(hitFrom[i], k, j + 11); const float r0 = chance(g, 0), r1 = chance(g, 10), r2 = chance(g, 20), hot = r2 > 0.78f ? 1.8f : 1, vx = (r0 * 2 - 1) * (110 + r1 * 220) * scale, vy = (130 + r2 * 420) * scale * 1.06f; float ox = vx * way, dx = vx * damp; const float oy = vy * way - 260 * scale * age * age, dy = vy * damp - 520 * scale * age;
                if (Q >= 3 && r1 > 0.68f) { const float p = age * 18; ox += sin(p) * age * 16 * scale; dx += (sin(p) + p * cos(p)) * 16 * scale; }
                const float d = more(0.001f, sqrt(dx * dx + dy * dy)), ex = dx / d, ey = -dy / d, W = more(u, (1.5f + r1) * scale), T = (5 + r2 * 10 + age * 12) * scale, A = 1 - exp(-1.9f * fade * hot * hitBy[i]); if (A < 0.01f || oy < -K) continue;
                const float px = X + ox - ex * T * 0.28f, py = line - oy - ey * T * 0.28f; q.turned(Skin::BOLT, px, py, -ey * W, ex * W, -ex * T / 2, -ey * T / 2, dim(whiter(r0 < 0.5f ? l : r, 0.5f), A) | Skin::LIGHT, 2 * W);
            }
        }
    }
    /// A soft light, exp(-(x/a)^2 - (y/b)^2) times A in the middle, as a bright one comes out: wider and no brighter than white. below: how much of it falls on the keys.
    void soft(Quads &q, float X, float Y, float a, float b, float A, int c, float below) {
        if (A < 0.01f) return; const float full = 1 - exp(-A), r = sqrt(more(0.01f, ln(A / -ln(1 - full / 2)))) / 0.4163f; half(q, Skin::SOFT, X, Y, a * r, b * r, dim(c, full), below);
    }
    /// Light picture k, its lower half times below.
    void half(Quads &q, int k, float X, float Y, float a, float b, int c, float below) { if (below == 1) { q.cut(k, X - a, Y - b, 2 * a, 2 * b, c | Skin::LIGHT, c | Skin::LIGHT, 2 * a, false, 0, 0, 1, 1); return; } q.cut(k, X - a, Y - b, 2 * a, b, c | Skin::LIGHT, c | Skin::LIGHT, 2 * a, false, 0, 0, 1, 0.5f); if (below > 0) { const int o = dim(c, below) | Skin::LIGHT; q.cut(k, X - a, Y, 2 * a, b, o, o, 2 * a, false, 0, 0.5f, 1, 1); } }

    // ---- for the particle systems
    const Syn &syn() const { return *s; } int firstKey() { return first; } int lastKey() { return last; } float middle(int k) { return (x[k] + cx[k] / 2 - nx) / unit; } float width(int k) { return cx[k] / unit; } float white() { return unit; } float edgeX() { return nx; } float strike() { return line; } float shape() { return w / h; } float keyShare() { return K / h; } float under() { return h; }
    int colour(int k, int look) { return left(k, of(look)); }
};
