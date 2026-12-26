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
Trail::Trail(std::shared_ptr<Song> s, Scene *c) : song(s), scene(c), see(s.get()) { for (Lane &l : lanes) l.see.over(s.get()); }

void Trail::build(const TrailSettings &s, const ViewSettings &v, int w, int h, int64_t now) {
    aura.n = keys.n = 0; for (Mesh &m : notes) m.n = 0;
    if (w < 1 || h < 1) return;
    const auto &tints = scene->tints(v); const double unit = 400000 * v.noteSpeed / 0.06;       // microseconds of song to a keyboard's width of depth
    vertical = s.vertical; first = std::min(v.firstKey, v.lastKey); last = std::max(v.firstKey, v.lastKey) + 1;
    if (v.keys == ViewSettings::ALL88) { first = 21; last = 109; } else if (v.keys == ViewSettings::ALL128) { first = 0; last = 128; } else if (v.keys == ViewSettings::SONG) { first = song->minNote; last = song->maxNote + 1; }
    places(s.sameWidth);
    // --- the camera. (a picture narrower than 3:2 sees as far to the sides as one that wide)
    const double aspect = (double)w / h, tan = std::tan(std::max(5.0, std::min(160.0, s.fov)) / 180.0 * M_PI / 2) * std::max(1.0, 1.5 / aspect), nr = 0.02, fr = 100;
    Mat m = { { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, s.offsetZ, -s.offsetY, s.offsetX, 1 } };
    m = mul(m, Mat{ { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1 } }); m = mul(m, turned(2, s.spin)); m = mul(m, turned(1, s.turn)); m = mul(m, turned(0, s.angle));
    m = mul(m, Mat{ { 1 / (aspect * tan), 0, 0, 0, 0, 1 / tan, 0, 0, 0, 0, -(fr + nr) / (fr - nr), -1, 0, 0, -2 * fr * nr / (fr - nr), 0 } }); for (int i = 0; i < 16; i++) camera[i] = (float)m.m[i];
    // --- rows of the picture along the notes' plane, for leaving out hidden notes: the angle the camera sees them at
    rowH = std::max(0.05, std::fabs(vertical ? s.offsetX : s.offsetY)); rowS = vertical ? -s.offsetY : s.offsetX; rowK = std::min(h / tan * 0.67, 24000 / M_PI);       // (one to a pixel at the edges of the picture, where they cover the least)
    const double zBack = s.clip ? 0 : -s.back, zFar = std::max(0.1, s.distance); row0 = row(zBack); rows = row(zFar) - row0 + 1; if ((int)rowAt.size() < rows + 2) rowAt.resize(rows + 2);
    far_ = -1; zEdge = zFar;
    for (int i = 0; i <= rows; i++) {
        const double at = (row0 + i) / rowK, z = at >= 1.5707 ? 1e9 : std::tan(at) * rowH - rowS, t = std::ceil((now + z * unit) / song->unit);
        rowAt[i] = i == 0 ? INT64_MIN : at >= 1.5707 || t > 9e18 ? INT64_MAX : t < -9e18 ? INT64_MIN : (int64_t)t;
        if (i > 1 && z > 0.05 && z < zFar) { far_ = i; break; }
    }
    if (far_ >= 0) {
        const auto at = [&](int64_t t) { return (t * (double)song->unit - now) / unit; };
        int64_t bin = 4; while (bin < deep(at(rowAt[far_]), unit)) bin *= 2;
        int64_t t = (rowAt[far_] + bin - 1) / bin * bin; const int64_t end = (int64_t)std::ceil((now + zFar * unit) / song->unit);
        zEdge = at(t); int i = far_; runs.clear();
        for (; t < end; t += bin) {
            if ((t & (bin * 2 - 1)) == 0 && bin < deep(at(t), unit)) bin *= 2;
            if ((int)rowAt.size() < i + 8) rowAt.resize(i * 2 + 64);
            int level = 0; while (4LL << level < bin) level++;
            if (runs.empty() || runs.back().level != level) runs.push_back({ i, 0, level, t >> level });
            runs.back().count += 4; for (int j = 0; j < 4; j++) rowAt[i++] = t + bin / 4 * j;
        }
        rowAt[i] = t; rows = i; if (i == far_) far_ = -1;
    }
    rowAt[rows + 1] = INT64_MAX;
    eye[0] = (float)-s.offsetZ; eye[1] = (float)(vertical ? s.offsetX : s.offsetY); eye[2] = (float)(vertical ? s.offsetY : -s.offsetX); reach = (float)zFar; behind = (float)-zBack; thick = 0; if (s.box) for (int k = first; k < last; k++) thick = std::max(thick, (float)(wd[k] * s.noteWidth));
    // --- the keys' movement, in 60ths of a second of the song
    double step = before == INT64_MIN ? -1 : (now - before) / 1e6 * 60; if (step < 0 || step > 60) { memset(press, 0, sizeof press); step = 1; owed = 0; }
    before = now; owed += step; const int steps = (int)owed; owed -= steps; for (int k = first; k < last; k++) playing(k, now, steps, s, tints);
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
void Trail::playing(int k, int64_t now, int steps, const TrailSettings &s, const std::vector<Tint> &tints) {
    const Song &g = *song; const int U = g.unit, t = (int)std::max<int64_t>(-1, now / U), c = k * 3, sh = g.shift; const int64_t a = g.keyAt[k]; lit[k] = false; glow[k] = 0; int n = 0, top = 0, under = 0; double push = 0;
    if (g.keyAt[k + 1] > a && t >= 0) for (int64_t i = g.noteAfter(see, k, t - 1) - 1; i >= a && n < 16; i--) {
        const int64_t block = g.blockAt[k] + ((i - a) >> sh); if (g.blockPeak[block] <= t) break; if (g.blockMax[block] <= t) { i = a + ((i - a) >> sh << sh); continue; }
        const Note &x = see[i]; const int e = x.end, b = x.start; if (e <= t || e < b) continue;
        const int rgb = tints[x.color].primary; if (n == 0) top = rgb; else if (n == 1) under = rgb;
        n++; push += s.velocity ? x.velocity / 127.0 * s.down : s.down; const double f = std::max(10 - (now - b * (int64_t)U) * 60 / 1e6, 0.0); glow[k] = std::max(glow[k], fade(b, e, now, U) + f * f / 600);
    }
    for (int i = 0; i < steps; i++) { press[k] = std::max(press[k] / 1.05 - s.up, 0.0); if (n > 0) press[k] = std::min(1.0, press[k] + push); }
    if (n == 0) return;
    lit[k] = true; for (int j = 0; j < 3; j++) { const int q = 16 - 8 * j; left[c + j] = (top >> q & 255) / 255.f; right[c + j] = left[c + j] * 0.8f + (n > 1 ? (under >> q & 255) / 255.f * 0.8f + 0.2f : 1) * 0.2f; }
}
/// A side of a note, each corner across, below the plane, away from the keyboard.
void Trail::face(Mesh &m, const float *p, uint32_t c) const { m.room(); for (int i = 0; i < 4; i++, p += 3) if (vertical) m.corner(i, p[0], p[2], -p[1], c); else m.corner(i, p[0], p[1], p[2], c); m.n++; }
/// Which notes of key k can be seen, latest first: into keep; and what its far rows look like.
void Trail::cull(Lane &l, int k, int from, int to) {
    const Song &g = *song; const int64_t a = g.keyAt[k]; auto &found = keep[k]; if (found.empty()) found.resize(64); const int sh = g.shift; const int64_t mask = (1LL << sh) - 1;
    int near = rows;       // (the rows that single notes are drawn in)
    if (far_ >= 0) {
        near = far_; to = (int)std::min<int64_t>(to, rowAt[far_] - 1); auto &out = far[k]; if ((int)out.size() < rows - far_) out.resize(rows - far_ + 64);
        for (const Run &r : runs) {
            Shelf &x = shelf[k][r.level]; const size_t need = (size_t)r.count / 32 + 3; if (x.tag.size() < need) { size_t n = 4; while (n < need) n *= 2; x.tag.assign(n, INT64_MIN); x.row.resize(n * 32); }
            // (each key's begin elsewhere, so that they are not all due in the same frame)
            for (int64_t q = r.first + k * 5, z = q + r.count; q < z; ) {
                const int64_t tile = q >> 5; const size_t slot = (size_t)tile & (x.tag.size() - 1); Row *t = &x.row[slot * 32]; if (x.tag[slot] != tile) { fill(l, k, r.level, tile, t); x.tag[slot] = tile; }
                const int in = (int)(q & 31), n = (int)std::min<int64_t>(32 - in, z - q); std::copy(t + in, t + in + n, &out[r.at - far_ + (r.count - (z - q))]); q += n;
            }
        }
    }
    if ((int)l.next.size() < near + 2) l.next.resize(near + 64);
    for (int i = 0; i <= near + 1; i++) l.next[i] = i;
    int left = near, r0 = near; size_t n = 0;     // (latest first, so the row only goes down)
    int64_t since = INT64_MAX, until = 0;       // (a note that begins at since or later and ends before until lies in rows that are taken)
    for (int64_t i = g.noteAfter(l.see, k, to) - 1; i >= a && left > 0; i--) {
        if (((i - a) & mask) == mask || n == 0) { const int64_t b = g.blockAt[k] + ((i - a) >> sh); if (g.blockPeak[b] < from) break; if (g.blockMax[b] < from || (g.blockFirst[b] >= since && g.blockMax[b] < until)) { i = a + ((i - a) >> sh << sh); continue; } }
        const Note &x = l.see[i]; const int e = x.end, b = x.start; if (e < b || e < from || (b >= since && e < until)) continue;
        while (r0 > 0 && rowAt[r0] > b) r0--;
        int r1 = r0 + 1;
        if (r1 < near && rowAt[std::min(near, r1 + 8)] <= e) { int lo = std::min(near, r1 + 8), hi = near + 1; while (hi - lo > 1) { const int m = (lo + hi) / 2; if (rowAt[m] <= e) lo = m; else hi = m; } r1 = lo; }
        while (r1 < near && rowAt[r1 + 1] <= e) r1++;
        r1 = std::min(near, r1);
        int r = l.root(r0); const bool seen = r < r1;
        while (r < r1) { l.next[r] = r + 1; left--; r = l.root(r + 1); }
        r = l.root(r0); since = r > r0 ? rowAt[r0] : INT64_MAX; until = r < near ? rowAt[r + 1] : INT64_MAX;
        if (!seen) continue;
        if (n == found.size()) found.resize(n * 2);
        found[n++] = x;
    }
    kept[k] = (int)n;
}
/// 32 rows of 1 << level units of the song's time. A row begun or ended in counts by its part, and all who are in it count; one that is full needs no more.
void Trail::fill(Lane &l, int k, int level, int64_t tile, Row *to) {
    const Song &g = *song; const int64_t a = g.keyAt[k], T0 = (tile * 32 - k * 5) * (1LL << level), T1 = T0 + (32LL << level); const int sh = g.shift; const int64_t mask = (1LL << sh) - 1; const float each = 1.f / (float)(1LL << level);
    for (int i = 0; i < 32; i++) to[i] = { 0, 0, -1 };
    if (T1 <= 0 || T0 > INT_MAX) return;
    int full = 0; bool first = true;
    for (int64_t i = g.noteAfter(l.see, k, (int)std::min<int64_t>(INT_MAX - 1, T1 - 1)) - 1; i >= a && full < 32; i--, first = false) {
        if (((i - a) & mask) == mask || first) { const int64_t b = g.blockAt[k] + ((i - a) >> sh); if (g.blockPeak[b] < T0) break; if (g.blockMax[b] < T0) { i = a + ((i - a) >> sh << sh); continue; } }
        const Note &x = l.see[i]; const int64_t e = x.end, b = x.start; if (e < b || e < T0) continue;
        const int64_t s = std::max(b, T0), z = std::min(e, T1); int q = (int)((s - T0) >> level); const int last = z > s ? (int)((z - 1 - T0) >> level) : q;
        for (; q <= last; q++) {
            Row &r = to[q]; if (r.color < 0) { r.color = x.color; r.start = x.start; } else if (r.cover >= 1) continue;
            const int64_t s0 = T0 + ((int64_t)q << level), s1 = s0 + (1LL << level); r.cover += (float)(std::min(z, s1) - std::max(s, s0)) * each; if (r.cover >= 1) { r.cover = 1; full++; }
        }
    }
}
static uint32_t faint(uint32_t c, float a) { return (uint32_t)clampTo(a * 255) << 24 | (uint32_t)clampTo((c >> 16 & 255) * a) << 16 | clampTo((c >> 8 & 255) * a) << 8 | clampTo((c & 255) * a); }
/// What of the key lies in the far rows, as strips from the middle of one bin to the next; colours are times their cover.
void Trail::distance(int k, Lane &l, Mesh &m, int64_t now, double unit, double zFar, const TrailSettings &s, const std::vector<Tint> &tints, float camX, bool sides, float xa, float xb) {
    const Row *const V = far[k].data() - far_; const int U = song->unit, n = (rows - far_) / 4; if ((int)l.bins.size() < n * 5) l.bins.resize(n * 5 + 64);
    float *B = l.bins.data(); const float add = sides ? (s.lightShade ? 0.2f : -0.3f) * 255 : 0, side = (xa + xb) / 2 < camX ? xb : xa, high = xb - xa; const double fade = zFar * 0.85; bool any = false;
    const auto packed = [B](int i) { const float *p = B + i * 5; return (uint32_t)clampTo(p[3] * 255) << 24 | (uint32_t)clampTo(p[2]) << 16 | clampTo(p[1]) << 8 | clampTo(p[0]); };
    for (int i = 0; i < n; i++) {
        float r = 0, q = 0, b = 0, a = 0; const int o = far_ + i * 4;
        for (int j = o; j < o + 4; j++) if (V[j].cover > 0) {
            const int c = tints[V[j].color].primary; const float f = V[j].cover / 4; float x = c >> 16 & 255, y = c >> 8 & 255, w = c & 255, d = add;
            if (!l.glow.empty()) for (const Glow &g : l.glow) if (g.start == V[j].start && g.color == V[j].color) { d += g.shade * 255; break; }
            if (d != 0) { x = std::max(0.f, std::min(255.f, x + d)); y = std::max(0.f, std::min(255.f, y + d)); w = std::max(0.f, std::min(255.f, w + d)); }
            r += f * x; q += f * y; b += f * w; a += f;
        }
        const double z = ((rowAt[o] + rowAt[o + 4]) * 0.5 * U - now) / unit;
        const float f = z > fade ? (float)std::max(0.0, (zFar - z) / (zFar - fade)) : 1; float *p = B + i * 5; p[0] = r * f; p[1] = q * f; p[2] = b * f; p[3] = a * f; p[4] = (float)std::min(zFar, z); any |= a > 0;
    }
    if (!any) return;
    float z0 = (float)zEdge; uint32_t c0 = packed(0);
    for (int i = 0; i <= n; i++) {
        while (i > 0 && i + 1 < n && packed(i) == c0 && packed(i + 1) == c0) i++;        // (one long strip where nothing changes)
        const float z = i < n ? B[i * 5 + 4] : (float)zFar; const uint32_t c = packed(std::min(i, n - 1));
        if ((c0 >> 24 | c >> 24) != 0 && z > z0) {
            const float top[] = { xb, 0, z0, xb, 0, z, xa, 0, z, xa, 0, z0 }, wall[] = { side, 0, z0, side, 0, z, side, -high, z, side, -high, z0 }; face(m, sides ? wall : top, c0);
            m.abgr[m.n * 4 - 3] = m.abgr[m.n * 4 - 2] = c;
        }
        z0 = z; c0 = c;
    }
    // (the boxes' near ends, where they can still be told from their tops)
    if (sides) for (int r = rows - 1; r >= far_; r--) if (V[r].cover > 0 && (r == far_ || V[r - 1].cover == 0)) {
        const Row &o = V[r]; const uint32_t c = col(tints[o.color].primary, -0.2f); const float z = (float)(((int64_t)o.start * U - now) / unit); if (z < zEdge || z > fade) continue;
        const double seen = high / (z + rowS) * rowK * 0.75; if (seen < 1) continue;
        const float p[] = { xb, -high, z, xb, 0, z, xa, 0, z, xa, -high, z }; face(m, p, faint(c, (float)std::min(1.0, seen - 1) * std::min(1.f, V[r].cover * 2)));
    }
}
/// Key k's notes that can be seen; sides: the boxes' sides and near ends, else their tops.
void Trail::lane(int part, int k, int64_t now, double unit, double zBack, double zFar, const TrailSettings &s, const std::vector<Tint> &tints, float camX, bool sides) {
    const Song &g = *song; if (g.keyAt[k + 1] == g.keyAt[k]) return;
    Lane &l = lanes[part]; Mesh &m = notes[part]; const int U = g.unit; const int from = (int)std::max(-1.0, std::floor((now + zBack * unit) / U)), to = (int)std::min(INT_MAX - 1.0, far_ >= 0 ? (double)rowAt[rows] : std::floor((now + zFar * unit) / U));
    if (to < 0 || g.blockPeak[g.blockAt[k + 1] - 1] < from) return;
    if (sides || kept[k] < 0) cull(l, k, from, to);
    const int n = kept[k]; const float full = wd[k], wide = (float)(full * s.noteWidth), x = x0[k] - 0.5f + (full - wide) / 2;
    l.glow.clear();
    if (far_ >= 0 && (s.changeTint || s.changeSize)) for (int j = n - 1; j >= 0; j--) {
        const Note &o = keep[k][j]; if ((int64_t)o.start * U >= now) break;
        const double z2 = ((int64_t)o.end * U - now) / unit; if (z2 <= zEdge) continue;
        const float f = (float)fade(o.start, o.end, now, U); if (s.changeTint) l.glow.push_back({ o.start, o.color, f * 0.7f });
        if (s.changeSize && !sides) { const float g = wide * 0.3f * f, a = x - g, b = x + wide + g, z = (float)std::min(z2, zFar * 0.85), p[] = { b, 0, (float)zEdge, b, 0, z, a, 0, z, a, 0, (float)zEdge }; face(m, p, col(tints[o.color].primary, s.changeTint ? f * 0.7f : 0)); }       // (what is wider than the strips shows beside them)
    }
    if (far_ >= 0) distance(k, l, m, now, unit, zFar, s, tints, camX, sides, x, x + wide);
    for (int j = 0; j < n; j++) {
        const Note &o = keep[k][sides ? j : n - 1 - j]; const int e = o.end, b = o.start, rgb = tints[o.color].primary; float z1 = (float)std::min(far_ >= 0 ? zEdge : zFar * 1.5, ((int64_t)e * U - now) / unit), z2 = (float)(((int64_t)b * U - now) / unit), xa = x, xb = x + wide, shade = 0;
        if (s.clip) { z1 = std::max(0.f, z1); z2 = std::max(0.f, z2); }
        if ((int64_t)b * U < now && (int64_t)e * U > now) { const float f = (float)fade(b, e, now, U); if (s.changeTint) shade = f * 0.7f; if (s.changeSize) { xa -= wide * 0.3f * f; xb += wide * 0.3f * f; } }
        if (!sides) { const float p[] = { xb, 0, z2, xb, 0, z1, xa, 0, z1, xa, 0, z2 }; face(m, p, col(rgb, shade)); continue; }
        const float side = (xa + xb) / 2 < camX ? xb : xa, p[] = { side, 0, z2, side, 0, z1, side, -wide, z1, side, -wide, z2 }; face(m, p, col(rgb, shade + (s.lightShade ? 0.2f : -0.3f)));       // (the side that faces the camera)
        if (z2 < (vertical ? s.offsetY : -s.offsetX)) continue;        // (its near end is behind the camera)
        const float q[] = { xb, -wide, z2, xb, 0, z2, xa, 0, z2, xa, -wide, z2 }; face(m, q, col(rgb, shade - 0.2f));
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
