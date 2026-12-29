#include "Trail.h"

const char *const TrailSettings::PRESETS[6] = { "Far", "Medium", "Close", "Very Close", "Top", "Perspective" };
void TrailSettings::preset(int i) {     // (x, y, z, FOV, angle, turn, forwards, backwards)
    static const double P[6][8] = { { 0.4, 0.5, 0, 60, 32.08, 0, 14, 0.2 }, { 0.37, 0.52, 0, 60, 34.98, 0, 5.52, 0.2 }, { 0.33, 0.55, 0, 60, 39.62, 0, 3.06, 0.2 }, { -0.2, 0.7, 0, 50, 90, 0, 3, 1 }, { -3.77, 10, -1.53, 26, 90, -90, 7.93, 0.64 }, { 1.07, 0.67, -0.32, 60, 33.24, -13.84, 14, 0.98 } };
    const double *p = P[i]; offsetX = p[0]; offsetY = p[1]; offsetZ = p[2]; fov = p[3]; angle = p[4]; turn = p[5]; spin = 0; distance = p[6]; back = p[7];
}
namespace {
struct Keys { bool black[258]; int num[258]; Keys() { for (int i = 0, b = 0, w = 0; i < 258; i++) { const int n = i % 12; black[i] = n == 1 || n == 3 || n == 6 || n == 8 || n == 10; num[i] = black[i] ? b++ : w++; } } } K;
// the key shapes: x, y, z of each corner; brightness; how near the front (white keys: x 2 and 3 are beside the black keys)
const float WL = 5, BL = 6.9f, F = 0.69f, E = WL * F;
const float WHITE[] = { 0, 0, -WL, 0, 0.7f, -WL, 1, 0.7f, -WL, 1, 0, -WL, 0, 0.7f, -WL, 0, 1, -WL, 1, 1, -WL, 1, 0.7f, -WL, 1, 1, -E, 1, 1, -WL, 0, 1, -WL, 0, 1, -E, 0, 1, -WL, 0.03f, 0.95f, -WL - 0.1f, 0.97f, 0.95f, -WL - 0.1f, 1, 1, -WL, 0, 0.9f, -WL - 0.07f, 0.03f, 0.95f, -WL - 0.1f, 0.97f, 0.95f, -WL - 0.1f, 1, 0.9f, -WL - 0.07f, 0, 1, -E, 0, 1, -WL, 0, 0, -WL, 0, 0, -E, 1, 1, -E, 1, 1, -WL, 1, 0, -WL, 1, 0, -E, 2, 0, 0, 2, 1, 0, 3, 1, 0, 3, 0, 0, 2, 1, 0, 2, 1, -E, 2, 0, -E, 2, 0, 0, 3, 1, 0, 3, 1, -E, 3, 0, -E, 3, 0, 0, 2, 1, 0, 2, 1, -E, 3, 1, -E, 3, 1, 0, 0, 1, -E, 2, 1, -E, 2, 0, -E, 0, 0, -E, 1, 1, -E, 3, 1, -E, 3, 0, -E, 1, 0, -E };
const float WHITE_LIGHT[] = { .7f, .8f, .8f, .7f, .6f, .6f, .6f, .6f, 1, 1, 1, 1, 1, .9f, .9f, 1, .9f, .9f, .9f, .9f, .6f, .6f, .6f, .6f, .6f, .6f, .6f, .6f, .8f, .8f, .8f, .8f, .6f, .6f, .6f, .6f, .6f, .6f, .6f, .6f, 1, 1, 1, 1, .6f, .6f, .6f, .6f, .6f, .6f, .6f, .6f };
const float WHITE_MIX[] = { 1, 1, 1, 1, 1, 1, 1, 1, F, 1, 1, F, 1, 1, 1, 1, 1, 1, 1, 1, F, 1, 1, F, F, 1, 1, F, 0, 0, 0, 0, 0, F, F, 0, 0, F, F, 0, 0, F, F, 0, F, F, F, F, F, F, F, F };
const float CUT[] = { 0, .6f, .2f, .8f, .4f, 1, 0, .55f, .15f, .7f, .3f, .85f, .45f, 1 };
const float SHARP[] = { 0, 0, -BL, 0, 1, -BL + 1, 1, 1, -BL + 1, 1, 0, -BL, 0, 1, -BL + 1, 0, 1, 0, 1, 1, 0, 1, 1, -BL + 1, 0, 0, 0, 0, 0, -BL, 0, 1, -BL + 1, 0, 1, 0, 1, 0, 0, 1, 0, -BL, 1, 1, -BL + 1, 1, 1, 0, 0, -1, 0, 0, 1, 0, 1, 1, 0, 1, -1, 0, 0, 0, 0, 0, 0, -BL, 0, -1, -BL, 0, -1, 0, 1, 0, 0, 1, 0, -BL, 1, -1, -BL, 1, -1, 0, 0, 0, -BL, 0, -1, -BL, 1, -1, -BL, 1, 0, -BL };
const float SHARP_LIGHT[] = { .9f, .95f, .95f, .9f, 1, .94f, .94f, 1, .8f, .8f, .9f, .8f, .8f, .8f, .9f, .8f, .9f, .9f, .9f, .9f, .8f, .8f, .8f, .8f, .8f, .8f, .8f, .8f, .9f, 1, 1, .9f };
const float SHARP_MIX[] = { 1, 1, 1, 1, 1, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 1, 1, 0, 1, 1, 1, 1 };
const float WIDER_L[] = { 0, 0, 1 / 3.f, 0, 2 / 3.f, 0, 0, .25f, 0, .5f, 0, .75f };
const float WIDER_R[] = { .666f, 0, 1 / 3.f, 0, 0, .75f, 0, .5f, 0, .25f, 0, 0 };
int clampTo(float f) { return f <= 0 ? 0 : f >= 255 ? 255 : (int)(f + 0.5f); }
uint32_t col(int rgb, float add) {
    if (add == 0) return Quads::chip(rgb);
    const float d = add * 255; return 0xFF000000u | (uint32_t)clampTo((rgb & 255) + d) << 16 | clampTo((rgb >> 8 & 255) + d) << 8 | clampTo((rgb >> 16 & 255) + d);
}
uint32_t mixed(const float *c, int k) { return 0xFF000000u | (uint32_t)clampTo(c[k * 3 + 2] * 255) << 16 | clampTo(c[k * 3 + 1] * 255) << 8 | clampTo(c[k * 3] * 255); }
/// A playing note's strength, 0.5 falling to 0 over its last second.
double fade(int start, int end, int64_t now, int U) { const double len = std::min(1e6, (double)((end - (int64_t)start) * U)), left = std::min(1e6, (double)(end * (int64_t)U - now)); return len <= 0 || left <= 0 ? 0 : std::pow(std::min(1.0, left / len), 0.3) / 2; }
// matrices, for row vectors as OpenTK's
struct Mat { double m[16]; };
Mat mul(const Mat &a, const Mat &b) { Mat r = {}; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) for (int k = 0; k < 4; k++) r.m[i * 4 + j] += a.m[i * 4 + k] * b.m[k * 4 + j]; return r; }
Mat turned(int axis, double deg) { const double t = deg / 180.0 * M_PI, c = std::cos(t), s = std::sin(t); return axis == 0 ? Mat{ { 1, 0, 0, 0, 0, c, s, 0, 0, -s, c, 0, 0, 0, 0, 1 } } : axis == 1 ? Mat{ { c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, 0, 0, 0, 1 } } : Mat{ { c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 } }; }
}
Trail::Trail(std::shared_ptr<Song> s, Scene *c) : song(s), scene(c) { see.over(&s->all); for (Lane &l : lanes) l.see.over(&s->all); }

void Trail::build(const TrailSettings &s, const ViewSettings &v, int w, int h, int64_t now) {
    aura.n = keys.n = 0; for (Mesh &m : notes) m.n = 0;
    if (w < 1 || h < 1) return;
    const auto &tints = scene->tints(v); const double unit = 400000 * v.noteSpeed / 0.06;       // microseconds of song to a keyboard's width of depth
    std::shared_lock<std::shared_mutex> look(song->looking); beat = scene->beat(v); vis = beat ? (double)beat->at(now) : (double)now; each = unit; song->seen(now, (int64_t)std::min(1e12, beat ? when(std::max(0.1, s.distance), now) - now : std::max(0.1, s.distance) * unit));
    vertical = s.vertical; shown(v);
    places(s.sameWidth);
    // --- the camera. (a picture narrower than 3:2 sees as far to the sides as one that wide)
    const double aspect = (double)w / h, tan = std::tan(std::max(5.0, std::min(160.0, s.fov)) / 180.0 * M_PI / 2) * std::max(1.0, 1.5 / aspect), nr = 0.02, fr = 100;
    Mat m = { { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, s.offsetZ, -s.offsetY, s.offsetX, 1 } };
    m = mul(m, Mat{ { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1 } }); m = mul(m, turned(2, s.spin)); m = mul(m, turned(1, s.turn)); m = mul(m, turned(0, s.angle));
    m = mul(m, Mat{ { 1 / (aspect * tan), 0, 0, 0, 0, 1 / tan, 0, 0, 0, 0, -(fr + nr) / (fr - nr), -1, 0, 0, -2 * fr * nr / (fr - nr), 0 } }); for (int i = 0; i < 16; i++) camera[i] = (float)m.m[i];
    // --- rows of the picture along the notes' plane, for leaving out hidden notes: the angle the camera sees them at
    rowH = std::max(0.05, std::fabs(vertical ? s.offsetX : s.offsetY)); rowS = vertical ? -s.offsetY : s.offsetX; rowK = std::min(h / tan * 0.67, 24000 / M_PI); most = pixel(0) * std::max(3.0, h * 0.003);       // (one to a pixel at the edges of the picture, where they cover the least)
    const double zBack = s.clip ? 0 : -s.back, zFar = std::max(0.1, s.distance); row0 = row(zBack); rows = row(zFar) - row0 + 1; if ((int)rowAt.size() < rows + 2) rowAt.resize(rows + 2);
    far_ = -1; zEdge = zFar;
    for (int i = 0; i <= rows; i++) {
        const double at = (row0 + i) / rowK, z = at >= 1.5707 ? 1e9 : std::tan(at) * rowH - rowS, t = std::ceil(when(z, now) / song->unit);
        rowAt[i] = i == 0 ? INT64_MIN : at >= 1.5707 || t > 9e18 ? INT64_MAX : t < -9e18 ? INT64_MIN : (int64_t)t;
        if (i > 1 && z > 0.05 && z < zFar) { far_ = i; break; }
    }
    if (far_ >= 0) {
        const auto at = [&](int64_t t) { return pos(t, now); };
        int64_t bin = 4; if (!beat) while (bin < deep(at(rowAt[far_]), unit)) bin *= 2; else while (bin < 1LL << 40 && at(rowAt[far_] + bin) - at(rowAt[far_]) < pixel(at(rowAt[far_]))) bin *= 2;
        int64_t t = (rowAt[far_] + bin - 1) / bin * bin; const int64_t end = (int64_t)std::ceil(when(zFar, now) / song->unit);
        zEdge = at(t); int i = far_; runs.clear();
        for (; t < end; t += bin) {
            if (!beat) { if ((t & (bin * 2 - 1)) == 0 && bin < deep(at(t), unit)) bin *= 2; }
            else {      // (where the tempo changes, they may have to be shorter again)
                const double z = at(t), one = pixel(z); if (runs.size() >= 511) { /* no more kinds */ }
                else if ((t & (bin * 2 - 1)) == 0 && at(t + bin) - z < one && bin < 1LL << 40) bin *= 2; else while (bin > 4 && at(t + bin) - z >= one * 2) bin /= 2;
            }
            if ((int)rowAt.size() < i + 8) rowAt.resize(i * 2 + 64);
            int level = 0; while (4LL << level < bin) level++;
            if (runs.empty() || runs.back().level != level) runs.push_back({ i, 0, level, t >> level });
            runs.back().count += 4; for (int j = 0; j < 4; j++) rowAt[i++] = t + bin / 4 * j;
        }
        rowAt[i] = t; rows = i; if (i == far_) far_ = -1;
        const int n = far_ < 0 ? 0 : (rows - far_) / 4; mid.resize((size_t)n + 1); faint_.resize((size_t)n + 1); const double fade = zFar * 0.85;
        for (int j = 0; j < n; j++) { const int o = far_ + j * 4; const double z = beat ? (at(rowAt[o]) + at(rowAt[o + 4])) / 2 : ((rowAt[o] + rowAt[o + 4]) * 0.5 * song->unit - now) / unit; mid[j] = (float)std::min(zFar, z); faint_[j] = z > fade ? (float)std::max(0.0, (zFar - z) / (zFar - fade)) : 1; }
        if (tintsAt != scene->painted || lightAt != s.lightShade) { tintsAt = scene->painted; lightAt = s.lightShade; for (auto &a : shelf) for (Shelf &x : a) std::fill(x.tag.begin(), x.tag.end(), INT64_MIN); for (auto &a : more) a.clear(); }
    }
    rowAt[rows + 1] = INT64_MAX;
    eye[0] = (float)-s.offsetZ; eye[1] = (float)(vertical ? s.offsetX : s.offsetY); eye[2] = (float)(vertical ? s.offsetY : -s.offsetX); reach = (float)zFar; behind = (float)-zBack; thick = 0; if (s.box) for (int k = first; k < last; k++) thick = std::max(thick, (float)(wd[k] * s.noteWidth));
    lighter = (int)(100 * gloss); darker = (int)(-90 * gloss); deeper = (int)(-150 * gloss);
    // --- the keys' movement, in 60ths of a second of the song
    const int moves = steps(now); for (int k = first; k < last; k++) playing(k, now, moves, s, tints);
    const float camX = (float)-s.offsetZ; std::vector<int> order; for (int &k : kept) k = -1;        // (with box the sides of all keys come first, then the tops: found once for both)
    if (s.box) for (int a = first, b = last - 1; a <= b; ) { const bool l = std::fabs(x0[a] - 0.5f - camX) >= std::fabs(x0[b] - 0.5f - camX); order.push_back((l ? a++ : b--) << 1 | 1); }     // (from the sides in to the camera, so nearer boxes cover farther ones)
    const int mid = (int)order.size(); for (int layer = 0; layer < 2; layer++) for (int k = first; k < last; k++) if (s.sameWidth ? layer == 0 : K.black[k] == (layer == 1)) order.push_back(k << 1);
    const int all = (int)order.size(), half = mid > 0 ? PARTS / 2 : 0;
    for (int pass = half > 0 ? 0 : 1; pass < 2; pass++) {
        const int p0 = pass ? half : 0, many = pass ? PARTS - half : half, o0 = pass ? mid : 0, size = pass ? all - mid : mid;
        drawers().run(many, [&](int p) { for (int i = o0 + size * p / many, z = o0 + size * (p + 1) / many; i < z; i++) lane(p0 + p, order[i] >> 1, now, unit, zBack, zFar, s, tints, camX, order[i] & 1); });
    }
    if (s.aura) glows(s);
    auraFirst = vertical ? s.offsetY < 0.025 : s.offsetX > 0; if (v.keyboard) keyboard(s);
}
/// Each key's left edge and width, over the whole keyboard's.
void Trail::places(bool same) {
    if (same) { for (int i = 0; i < 257; i++) { x0[i] = (float)(i - first) / (last - first); wd[i] = 1.f / (last - first); } radius = 1.f / (last - first); return; }
    const double a = K.black[first] ? K.num[first - 1] + 0.5 : K.num[first], b = K.black[last - 1] ? K.num[last] - 0.5 : K.num[last - 1], n = b - a + 1;
    for (int i = 0; i < 257; i++) {
        if (!K.black[i]) { x0[i] = (float)((K.num[i] - a) / n); wd[i] = (float)(1 / n); continue; }
        const double wide = 0.6 / n; double off = wide / 2; switch (K.num[i] % 5) { case 0: off *= 1.4; break; case 1: off /= 1.4; break; case 2: off *= 1.5; break; case 4: off /= 1.5; break; default: break; }
        x0[i] = (float)((K.num[i + 1] - a) / n - off); wd[i] = (float)wide;
    }
    radius = (float)(0.6 / n);
}
/// The notes sounding on key k: its colours, how far it is down, and its glow.
void Trail::shown(const ViewSettings &v) {
    first = std::min(v.firstKey, v.lastKey); last = std::max(v.firstKey, v.lastKey) + 1;
    if (v.keys == ViewSettings::ALL88) { first = 21; last = 109; } else if (v.keys == ViewSettings::ALL128) { first = 0; last = 128; } else if (v.keys == ViewSettings::SONG) { first = song->minNote; last = song->maxNote + 1; }
}
int Trail::steps(int64_t now) {
    double step = before == INT64_MIN ? -1 : (now - before) / 1e6 * 60; if (step < 0 || step > 60) { memset(press, 0, sizeof press); step = 1; owed = 0; }
    before = now; owed += step; const int steps = (int)owed; owed -= steps; return steps;
}
void Trail::follow(const TrailSettings &s, const ViewSettings &v, int64_t now) { const auto &tints = scene->tints(v); std::shared_lock<std::shared_mutex> look(song->looking); shown(v); const int moves = steps(now); for (int k = first; k < last; k++) playing(k, now, moves, s, tints); }
void Trail::playing(int k, int64_t now, int steps, const TrailSettings &s, const std::vector<Tint> &tints) {
    const int U = song->unit, t = (int)std::max<int64_t>(-1, now / U), c = k * 3; lit[k] = false; glow[k] = 0; int top = 0, under = 0; double push = 0; notes::Seen on[16]; int hard[16]; const int n = notes::sounding(see, k, t, on, hard);
    for (int i = 0; i < n; i++) {
        const int e = on[i].end, b = on[i].start, rgb = tints[(size_t)on[i].color].primary; if (i == 0) top = rgb; else if (i == 1) under = rgb;
        push += s.velocity ? hard[i] / 127.0 * s.down : s.down; const double f = std::max(10 - (now - b * (int64_t)U) * 60 / 1e6, 0.0); glow[k] = std::max(glow[k], fade(b, e, now, U) + f * f / 600);
    }
    for (int i = 0; i < steps; i++) { press[k] = std::max(press[k] / 1.05 - s.up, 0.0); if (n > 0) press[k] = std::min(1.0, press[k] + push); }
    if (n == 0) return;
    lit[k] = true; for (int j = 0; j < 3; j++) { const int q = 16 - 8 * j; left[c + j] = (top >> q & 255) / 255.f; right[c + j] = left[c + j] * 0.8f + (n > 1 ? (under >> q & 255) / 255.f * 0.8f + 0.2f : 1) * 0.2f; }
}
/// A side of a note, each corner across, below the plane, away from the keyboard.
inline void Trail::face(Mesh &m, const float *p, uint32_t c) const {
    m.room(); float *o = &m.xyz[(size_t)m.n * 12]; uint32_t *q = &m.abgr[(size_t)m.n++ * 4]; q[0] = q[1] = q[2] = q[3] = c;
    if (vertical) for (int i = 0; i < 12; i += 3) { o[i] = p[i]; o[i + 1] = p[i + 2]; o[i + 2] = -p[i + 1]; } else memcpy(o, p, 48);
}
/// A face's colours as if it were round: a top is lighter on its left and darker on its right, a side darker below.
void Trail::round(uint32_t *c, bool side) const { if (side) { c[2] = shade(c[2], deeper); c[3] = shade(c[3], deeper); } else { c[0] = shade(c[0], darker); c[1] = shade(c[1], darker); c[2] = shade(c[2], lighter); c[3] = shade(c[3], lighter); } }
/// Four rows as one colour. add: how much lighter; glow: notes that are lighter still; f: how much is left of it.
static uint32_t mean(const notes::Row *v, const std::vector<Tint> &tints, float add, const Trail::Glow *glow, size_t glows, float f) {
    float r = 0, q = 0, b = 0, a = 0;
    for (int j = 0; j < 4; j++) if (v[j].cover > 0) {
        const int c = tints[(size_t)v[j].color].primary; const float p = v[j].cover / 4; float x = c >> 16 & 255, y = c >> 8 & 255, w = c & 255, d = add;
        for (size_t i = 0; i < glows; i++) if (glow[i].start == v[j].start && glow[i].color == v[j].color) { d += glow[i].shade * 255; break; }
        if (d != 0) { x = std::max(0.f, std::min(255.f, x + d)); y = std::max(0.f, std::min(255.f, y + d)); w = std::max(0.f, std::min(255.f, w + d)); }
        r += p * x; q += p * y; b += p * w; a += p;
    }
    return (uint32_t)clampTo(a * f * 255) << 24 | (uint32_t)clampTo(b * f) << 16 | clampTo(q * f) << 8 | clampTo(r * f);
}
static float sideOf(const TrailSettings &s) { return (s.lightShade ? 0.2f : -0.3f) * 255; }
/// Which notes of key k can be seen, latest first: into keep; and what its far rows look like.
void Trail::cull(Lane &l, int k, int from, int to, const TrailSettings &s, const std::vector<Tint> &tints) {
    int near = rows;       // (the rows that single notes are drawn in)
    if (far_ >= 0) {
        near = far_; to = (int)std::min<int64_t>(to, rowAt[far_] - 1); auto &out = far[k]; out.clear(); const float side = sideOf(s);
        for (size_t i = 0; i < runs.size(); i++) {
            const Run &r = runs[i]; bool again = false; for (size_t j = 0; j < i; j++) again |= runs[j].level == r.level;
            Shelf &x = again ? more[k][(int)i] : shelf[k][r.level]; if (x.level != r.level) { x.level = r.level; std::fill(x.tag.begin(), x.tag.end(), INT64_MIN); }
            const size_t need = (size_t)r.count / 32 + 3; if (x.tag.size() < need) { size_t n = 4; while (n < need) n *= 2; x.tag.assign(n, INT64_MIN); x.row.resize(n * 32); x.bin.resize(n * 16); }
            // (each key's begin elsewhere, so that they are not all due in the same frame)
            const int64_t shift = k * 20, first = r.first + shift;
            for (int64_t q = first, z = q + r.count; q < z; ) {
                const int64_t tile = q >> 5; const size_t slot = (size_t)tile & (x.tag.size() - 1); Row *t = &x.row[slot * 32]; uint32_t *b = &x.bin[slot * 16];
                if (x.tag[slot] != tile) { notes::rows32(l.see, k, r.level, (tile * 32 - shift) * (1LL << r.level), t); for (int i = 0; i < 8; i++) { b[i] = mean(t + i * 4, tints, 0, nullptr, 0, 1); b[i + 8] = mean(t + i * 4, tints, side, nullptr, 0, 1); } x.tag[slot] = tile; }
                const int in = (int)(q & 31), n = (int)std::min<int64_t>(32 - in, z - q); out.push_back({ t + in, b + in / 4, (r.at - far_ + (int)(q - first)) / 4, n / 4 }); q += n;
            }
        }
    }
    const size_t most = (size_t)near + 2; if (keep[k].size() < most) keep[k].resize(most); if (l.gap.size() < most * 2) l.gap.resize(most * 2);
    kept[k] = notes::along(l.see, k, from, to, rowAt.data(), near, keep[k].data(), l.gap.data());
}
static uint32_t faint(uint32_t c, float a) { return (uint32_t)clampTo(a * 255) << 24 | (uint32_t)clampTo((c >> 16 & 255) * a) << 16 | clampTo((c >> 8 & 255) * a) << 8 | clampTo((c & 255) * a); }
/// How bright a gap is between notes that all but touch: a black line as thin as a pixel would come and go, or be as wide as one that is much wider.
static const float SEAM = 0.88f;
bool Trail::full(uint32_t c, int i) const { return faint_[(size_t)i] > 0 && (int)(c >> 24) >= 255 * SEAM * faint_[(size_t)i] - 1; }
/// The same for the far bins: a few that are darker, between as many full ones on either side.
void Trail::close(uint32_t *B, int n, int k, int64_t now) {
    int run = 0, end = INT_MIN; for (int j = kept[k] - 1; j >= 0; j--) end = std::max(end, (int)keep[k][(size_t)j].end);        // (what lies before the first bin: how many bins the single notes end before it)
    const double bin = std::max(1e-9, (mid[0] - zEdge) * 2), lead = end == INT_MIN ? 9 : std::max(0.0, (zEdge - pos(end, now)) / bin); if (lead == 0) run = 9;
    for (int i = 0; i < n; ) {
        if (full(B[i], i)) { run++; i++; continue; }
        const int a = i; while (i < n && !full(B[i], i)) i++;
        if (i == n) return;
        const int many = i - a; const bool open = a == 0; const double gap = mid[(size_t)i] - mid[(size_t)a] + (open ? lead * bin : 0);
        if ((gap >= most && many + (open ? lead : 0) > 2) || (!open && run < many && run < a)) { run = 0; continue; }
        int after = 0; while (after < many && i + after < n && full(B[i + after], i + after)) after++;
        if (after == many) { const uint32_t c = open ? B[i] : B[a - 1], d = B[i]; for (int j = a; j < i; j++) { uint32_t v = 0; for (int h = 0; h < 32; h += 8) v |= (uint32_t)(int)(((c >> h & 255) + (d >> h & 255)) * 0.5f * SEAM) << h; B[j] = v; } }
        run = 0;
    }
}
/// What of the key lies in the far rows, as strips from the middle of one bin to the next; colours are times their cover.
void Trail::distance(int k, Lane &l, Mesh &m, int64_t now, double unit, double zFar, const TrailSettings &s, const std::vector<Tint> &tints, float camX, bool sides, float xa, float xb) {
    const std::vector<Seg> &segs = far[k]; const int U = song->unit, n = (rows - far_) / 4; if ((int)l.bins.size() < n + 1) l.bins.resize((size_t)n + 64);
    uint32_t *B = l.bins.data(), any = 0; const float add = sides ? sideOf(s) : 0, side = (xa + xb) / 2 < camX ? xb : xa, high = xb - xa; const double fade = zFar * 0.85;
    double lit = zEdge; for (const Glow &g : l.glow) lit = std::max(lit, g.z);      // (as far as the notes reach that glow; they have all begun by t)
    const int t = (int)std::min<int64_t>(INT_MAX, now / U); const auto old = [t](const Row *v) { return (v[0].cover > 0 && v[0].start <= t) || (v[1].cover > 0 && v[1].start <= t) || (v[2].cover > 0 && v[2].start <= t) || (v[3].cover > 0 && v[3].start <= t); };
    for (const Seg &g : segs) {
        memcpy(B + g.at, g.bin + (sides ? 8 : 0), (size_t)g.n * 4); for (int i = 0; i < g.n; i++) any |= B[g.at + i];
        const auto shines = [&](int i) { return !l.glow.empty() && (i == 0 || mid[i - 1] < lit); };        // (the bin may begin before where they end)
        if (faint_[g.at + g.n - 1] < 1 || shines(g.at)) for (int i = 0; i < g.n; i++) { const float f = faint_[g.at + i]; const bool glows = shines(g.at + i) && old(g.row + i * 4); if (f < 1 || glows) B[g.at + i] = mean(g.row + i * 4, tints, add, l.glow.data(), glows ? l.glow.size() : 0, f); }
    }
    if (!any) return;
    close(B, n, k, now);
    float z0 = (float)zEdge; uint32_t c0 = B[0];
    for (int i = 0; i <= n; i++) {
        while (i > 0 && i + 1 < n && B[i] == c0 && B[i + 1] == c0) i++;        // (one long strip where nothing changes)
        const float z = i < n ? mid[i] : (float)zFar; const uint32_t c = B[std::min(i, n - 1)];
        if ((c0 >> 24 | c >> 24) != 0 && z > z0) {
            const float top[] = { xb, 0, z0, xb, 0, z, xa, 0, z, xa, 0, z0 }, wall[] = { side, 0, z0, side, 0, z, side, -high, z, side, -high, z0 }; face(m, sides ? wall : top, c0);
            uint32_t *o = &m.abgr[(size_t)m.n * 4 - 4]; o[1] = o[2] = c; if (gloss > 0) round(o, sides);
        }
        z0 = z; c0 = c;
    }
    // (the boxes' near ends, where they can still be told from their tops)
    if (!sides) return;
    const double last = std::min(fade, high * rowK * 0.75 - rowS);
    for (size_t x = segs.size(); x-- > 0; ) {
        const Seg &g = segs[x]; if (g.at > 0 && mid[g.at - 1] > last) continue;
        for (int r = g.n * 4 - 1; r >= 0; r--) if (g.row[r].cover > 0 && (r > 0 ? g.row[r - 1].cover == 0 : x == 0 || segs[x - 1].row[segs[x - 1].n * 4 - 1].cover == 0)) {
            const Row &o = g.row[r]; const uint32_t c = col(tints[o.color].primary, -0.2f); const float z = (float)pos(o.start, now); if (z < zEdge || z > fade) continue;
            const double seen = high / (z + rowS) * rowK * 0.75; if (seen < 1) continue;
            const float p[] = { xb, -high, z, xb, 0, z, xa, 0, z, xa, -high, z }; face(m, p, faint(c, (float)std::min(1.0, seen - 1) * std::min(1.f, o.cover * 2)));
        }
    }
}
/// Between single notes that are shorter than a row: of all that begin in one row only one is drawn, and it may cover no more than a sliver of it, so the rest would stay dark where there are many. It gets what is there on the whole:
/// the colour on top times how much of the row's time is notes.
void Trail::between(int k, Lane &l, Mesh &m, int64_t now, int n, const TrailSettings &s, const std::vector<Tint> &tints, float camX, bool sides, float xa, float xb) {
    if (n < 1) return;
    const auto &found = keep[k]; const float add = sides ? sideOf(s) : 0, side = (xa + xb) / 2 < camX ? xb : xa, high = xb - xa; int reach = found[n - 1].end, under = n - 1; double zr = pos(reach, now); bool tiny = false;
    const auto seam = [&](float z0, float z1, uint32_t c = 0) {
        const float top[] = { xb, 0, z0, xb, 0, z1, xa, 0, z1, xa, 0, z0 }, wall[] = { side, 0, z0, side, 0, z1, side, -high, z1, side, -high, z0 };
        face(m, sides ? wall : top, c ? c : faint(col(tints[found[(size_t)under].color].primary, add / 255), SEAM)); if (gloss > 0) round(&m.abgr[(size_t)m.n * 4 - 4], sides);
    };
    int first = found[n - 1].start;       // (where what sounds without a gap began)
    for (int j = n - 2; j >= 0; j--) {        // (the row of the latest one, before the far rows, may be longer than others)
        const int b = found[j].start, e = found[j].end; const double zb = pos(b, now), px = pixel(zb); bool beside = false, small = false;
        if (b > reach && zb - zr < std::max(most, px * 4)) {        // (as long as what is on either side: all that touches, not one note)
            const int64_t need = ((int64_t)b - reach) * 9 / 5; int r = e; for (int q = j - 1; q >= 0 && found[(size_t)q].start <= r && ((int64_t)r - b < need || pos(r, now) - zb < px); q--) r = std::max(r, (int)found[(size_t)q].end);
            beside = need <= std::min((int64_t)r - b, (int64_t)reach - first); small = pos(r, now) - zb < px; tiny = zr - pos(first, now) < px;
        }
        if (b > reach && ((small || tiny) && zb - zr < px * (j == 0 ? 4 : 2) || zb - zr < px && !beside)) {
            const double units = beat ? (when(zb + px, now) - when(zb, now)) / song->unit : px * each / song->unit; int level = 0; while (level < 38 && (double)(1LL << level) < units) level++; if (beside) level = std::min(38, level + 2);
            const int64_t q = ((int64_t)reach + b) >> (1 + level), tile = q >> 5; auto &x = close_[k][level]; if (!x) { x.reset(new Close); x->tag.assign(32, INT64_MIN); x->row.resize(32 * 32); }
            const size_t slot = (size_t)(tile & 31); if (x->tag[slot] != tile) { notes::rows32(l.see, k, level, tile * 32 * (1LL << level), &x->row[slot * 32]); x->tag[slot] = tile; }
            const Row &r = x->row[slot * 32 + (size_t)(q & 31)]; float z0 = (float)zr, z1 = (float)zb; if (s.clip) { z0 = std::max(0.f, z0); z1 = std::max(0.f, z1); }
            if (r.cover > 0 && r.color >= 0 && z1 > z0) {
                const float top[] = { xb, 0, z0, xb, 0, z1, xa, 0, z1, xa, 0, z0 }, wall[] = { side, 0, z0, side, 0, z1, side, -high, z1, side, -high, z0 };
                face(m, sides ? wall : top, faint(col(tints[(size_t)r.color].primary, add / 255), std::min(1.f, r.cover))); if (gloss > 0) round(&m.abgr[(size_t)m.n * 4 - 4], sides);
            }
        }
        else if (b > reach && zb - zr < most && beside) {
            float z0 = (float)zr, z1 = (float)zb; if (s.clip) { z0 = std::max(0.f, z0); z1 = std::max(0.f, z1); }
            if (z1 > z0) seam(z0, z1);
        }
        if (b > reach) first = b;
        if (e >= reach) { reach = e; zr = pos(e, now); under = j; }
    }
    // (and from the last one to the far rows)
    if (far_ >= 0 && zr < zEdge && full(l.bins[0], 0) && zEdge - zr < most && (zEdge - zr) * 1.8 <= zr - pos(first, now)) seam((float)zr, (float)zEdge);
    else if (far_ >= 0 && zr < zEdge && l.bins[0] >> 24 && zEdge - zr < pixel(zEdge) * 1.5) seam((float)zr, (float)zEdge, l.bins[0]);
}
/// Key k's notes that can be seen; sides: the boxes' sides and near ends, else their tops.
void Trail::lane(int part, int k, int64_t now, double unit, double zBack, double zFar, const TrailSettings &s, const std::vector<Tint> &tints, float camX, bool sides) {
    const notes::Score &g = song->all; if (g.keyAt[k + 1] == g.keyAt[k]) return;
    Lane &l = lanes[part]; Mesh &m = notes[part]; const int U = song->unit; const int from = (int)std::max(-1.0, std::floor(when(zBack, now) / U)), to = (int)std::min(INT_MAX - 1.0, far_ >= 0 ? (double)rowAt[rows] : std::floor(when(zFar, now) / U));
    if (to < 0) return;
    if (sides || kept[k] < 0) cull(l, k, from, to, s, tints);
    const int n = kept[k]; const float full = wd[k], wide = (float)(full * s.noteWidth), x = x0[k] - 0.5f + (full - wide) / 2;
    l.glow.clear();
    if (far_ >= 0 && (s.changeTint || s.changeSize)) for (int j = n - 1; j >= 0; j--) {
        const notes::Seen &o = keep[k][j]; if ((int64_t)o.start * U >= now) break;
        const double z2 = pos(o.end, now); if (z2 <= zEdge) continue;
        const float f = (float)fade(o.start, o.end, now, U); if (s.changeTint) l.glow.push_back({ o.start, o.color, f * 0.7f, z2 });
        if (s.changeSize && !sides) { const float g = wide * 0.3f * f, a = x - g, b = x + wide + g, z = (float)std::min(z2, zFar * 0.85), p[] = { b, 0, (float)zEdge, b, 0, z, a, 0, z, a, 0, (float)zEdge }; face(m, p, col(tints[o.color].primary, s.changeTint ? f * 0.7f : 0)); }       // (what is wider than the strips shows beside them)
    }
    if (far_ >= 0) distance(k, l, m, now, unit, zFar, s, tints, camX, sides, x, x + wide);
    between(k, l, m, now, n, s, tints, camX, sides, x, x + wide);
    for (int j = 0; j < n; j++) {
        const notes::Seen &o = keep[k][sides ? j : n - 1 - j]; const int e = o.end, b = o.start, rgb = tints[o.color].primary; float z1 = (float)std::min(far_ >= 0 ? zEdge : zFar * 1.5, pos(e, now)), z2 = (float)pos(b, now), xa = x, xb = x + wide, light = 0;
        if (s.clip) { z1 = std::max(0.f, z1); z2 = std::max(0.f, z2); }
        if ((int64_t)b * U < now && (int64_t)e * U > now) { const float f = (float)fade(b, e, now, U); if (s.changeTint) light = f * 0.7f; if (s.changeSize) { xa -= wide * 0.3f * f; xb += wide * 0.3f * f; } }
        if (!sides) { const float p[] = { xb, 0, z2, xb, 0, z1, xa, 0, z1, xa, 0, z2 }; face(m, p, col(rgb, light)); if (gloss > 0) round(&m.abgr[(size_t)m.n * 4 - 4], false); continue; }
        const float side = (xa + xb) / 2 < camX ? xb : xa, p[] = { side, 0, z2, side, 0, z1, side, -wide, z1, side, -wide, z2 }; face(m, p, col(rgb, light + (s.lightShade ? 0.2f : -0.3f))); if (gloss > 0) round(&m.abgr[(size_t)m.n * 4 - 4], true);       // (the side that faces the camera)
        if (z2 < (vertical ? s.offsetY : -s.offsetX)) continue;        // (its near end is behind the camera)
        const float q[] = { xb, -wide, z2, xb, 0, z2, xa, 0, z2, xa, -wide, z2 }; face(m, q, col(rgb, light - 0.2f)); if (gloss > 0) { uint32_t *c = &m.abgr[(size_t)m.n * 4 - 4]; c[0] = c[3] = shade(c[0], deeper); }
    }
}
bool Trail::lights(u8 *rgba) const {
    float c[32 * 3] = {}; bool any = false;
    for (int k = first; k < last; k++) if (lit[k] && glow[k] > 0) {
        any = true; const float a = x0[k] * 32, b = a + wd[k] * 32, g = (float)std::min(1.0, glow[k] * 1.6 + 0.2);
        for (int i = std::max(0, (int)a); i < 32 && i < b; i++) { const float f = (std::min(b, i + 1.f) - std::max(a, (float)i)) * g * 3.5f; for (int j = 0; j < 3; j++) c[i * 3 + j] += f * left[k * 3 + j]; }
    }
    for (int i = 0; i < 32; i++) { for (int j = 0; j < 3; j++) rgba[i * 4 + j] = (u8)clampTo(c[i * 3 + j] * 255); rgba[i * 4 + 3] = 255; }
    return any;
}
void Trail::glows(const TrailSettings &s) {
    for (int k = first; k < last; k++) {
        if (!lit[k]) continue;
        const float w = wd[k]; float a = x0[k] - 0.5f, b = a + w; if (!K.black[k] && s.sameWidth) { a -= w * WIDER_L[k % 12]; b += w * WIDER_R[k % 12]; }
        const float size = (float)(radius * 12 * glow[k] * (s.auraRadius != 1 ? s.auraRadius / 25 + 1 : 1)), m = (a + b) / 2, z = 0, y = 0.025f; const uint32_t c1 = mixed(left, k), c2 = mixed(right, k); aura.room();
        // (upright, facing the camera; with vertical notes flat on the keyboard)
        if (vertical) { aura.corner(0, m - size, y, -size, c1); aura.corner(1, m - size, y, size, c1); aura.corner(2, m + size, y, size, c2); aura.corner(3, m + size, y, -size, c2); }
        else { aura.corner(0, m - size, size, z, c1); aura.corner(1, m - size, -size, z, c1); aura.corner(2, m + size, -size, z, c2); aura.corner(3, m + size, size, z, c2); }
        aura.n++;
    }
}
void Trail::keyboard(const TrailSettings &s) {
    for (int layer = 0; layer < 2; layer++) for (int k = first; k < last; k++) {
        const bool sharp = K.black[k]; if (sharp != (layer == 1)) continue;
        float w = wd[k], x = x0[k]; if (!sharp && s.sameWidth) { x -= w * WIDER_L[k % 12]; w += w * (WIDER_L[k % 12] + WIDER_R[k % 12]); }
        x -= 0.5f; const float deep = sharp ? (s.sameWidth ? 1 : 0.97f) : s.sameWidth ? 1 : 1.17f; float high, front, up;
        if (sharp) { high = w / deep; front = w; up = s.sameWidth ? 1.2f : 1.1f; } else { high = s.sameWidth ? wd[first] * 2 * 0.9f : w; front = s.sameWidth ? wd[first] * 2 * 1.01f : w; up = -0.3f; }
        float cs = 1, sn = 0, drop = 0; if (s.tilt) { const double t = -press[k] / 20; cs = (float)std::cos(t); sn = (float)std::sin(t); } else drop = (float)(press[k] / (sharp ? 1.2 : 2));
        float cl = CUT[K.num[k] % 7 * 2], cr = CUT[K.num[k] % 7 * 2 + 1]; if (k == first) cl = 0; else if (k == last - 1) cr = 1;
        const float *p = sharp ? SHARP : WHITE, *light = sharp ? SHARP_LIGHT : WHITE_LIGHT, *mix = sharp ? SHARP_MIX : WHITE_MIX; const int corners = sharp ? sizeof SHARP_LIGHT / 4 : sizeof WHITE_LIGHT / 4;
        for (int i = 0; i < corners; i += 4) {
            keys.room();
            for (int c = 0; c < 4; c++) {
                const int o = (i + c) * 3; float px = p[o]; const float py = p[o + 1], pz = p[o + 2] * deep - 4; if (px > 2.5f) px = cr; else if (px > 1.5f) px = cl;
                const float y = py * cs - pz * sn, z = py * sn + pz * cs + 4, b = light[i + c], f = mix[i + c], base = sharp ? 0 : 1; uint32_t color = 0xFF000000u;
                for (int j = 0; j < 3; j++) { const float l = lit[k] ? left[k * 3 + j] * 0.8f + base * 0.2f : base, r = lit[k] ? right[k * 3 + j] * 0.8f + base * 0.2f : base, q = l * f + r * (1 - f); color |= (uint32_t)clampTo((sharp ? 1 - b + q * b : q * b) * 255) << 8 * j; }
                keys.corner(c, px * 0.95f * w + x, (y - drop + up) * high, z * front + (vertical ? 0.05f : 0), color);
            }
            keys.n++;
        }
    }
}
