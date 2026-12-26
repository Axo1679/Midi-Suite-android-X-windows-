#include "Scene.h"

// ------------------------------------------------------------------ colours

Tint::Tint(int c, double d, double vd) : primary(c & 0xFFFFFF) {
    const double r = (c >> 16 & 255) / 255.0, g = (c >> 8 & 255) / 255.0, b = (c & 255) / 255.0, M = std::max(r, std::max(g, b)), C = M - std::min(r, std::min(g, b));
    double h = C == 0 ? 0 : M == r ? (g - b) / C : M == g ? (b - r) / C + 2 : (r - g) / C + 4; if (h < 0) h += 6;
    const int H = (int)(h * 60 + 0.5) % 360, S = (int)((M > 0 ? C / M : 0) * 100 + 0.5), V = (int)(M * 100 + 0.5);
    dark = rgb(H, S, std::min(100, (int)(V * d))); veryDark = rgb(H, S, std::min(100, (int)(V * vd)));
}
int Tint::rgb(int H, int S, int V) {
    const double h = H / 60.0, v = V / 100.0, C = v * (S / 100.0), m = v - C; double r = 0, g = 0, b = 0;
    switch ((int)h) { case 0: r = C; g = C * h; break; case 1: r = C * (2 - h); g = C; break; case 2: g = C; b = C * (h - 2); break; case 3: g = C * (4 - h); b = C; break; case 4: r = C * (h - 4); b = C; break; default: r = C; b = C * (6 - h); }
    return (int)((r + m) * 255 + 0.5) << 16 | (int)((g + m) * 255 + 0.5) << 8 | (int)((b + m) * 255 + 0.5);
}
std::vector<int> Tint::palette(int n) {
    std::vector<int> c(std::max(n, 16)); for (int i = 10, k = 0; k < 16; i = (i + 7) % 16, k++) c[k] = rgb(360 * i / 16, 80, 100);
    std::swap(c[2], c[4]); for (int i = 16; i < n; i++) c[i] = rgb((int)(i * 137.508) % 360, i % 2 ? 65 : 85, i % 2 ? 90 : 100);
    c.resize(n); return c;
}
void Quads::add(const Quads &o) {
    const size_t all = (size_t)(n + o.n) * 4; if (all > abgr.size()) { abgr.resize(std::max(all, abgr.size() * 2)); xy.resize(abgr.size() * 2); }
    if (o.n) { memcpy(&xy[n * 8], o.xy.data(), o.n * 32); memcpy(&abgr[n * 4], o.abgr.data(), o.n * 16); } n += o.n;
}
Crew &drawers() { static Crew c(std::max(1, std::min(4, (int)std::thread::hardware_concurrency() - 1))); return c; }

namespace {
const float SHARP = 0.65f, KB = 0.25f, RATIO = 0.1775f;
struct Keys { bool black[130]; int whites[131]; Keys() { whites[0] = 0; for (int i = 0; i < 130; i++) { const int p = i % 12; black[i] = p == 1 || p == 3 || p == 6 || p == 8 || p == 10; whites[i + 1] = whites[i] + !black[i]; } } } K;
bool black(int k) { return k >= 0 && k < 128 && K.black[k]; }
float near(float f) { return (float)std::floor((double)(f + 0.5f)); }
/// java.util.Random, for the same colours as on Android.
struct Random { uint64_t s; explicit Random(int64_t seed) : s((seed ^ 0x5DEECE66DULL) & ((1ULL << 48) - 1)) {} int next(int n) { while (true) { s = (s * 0x5DEECE66DULL + 0xB) & ((1ULL << 48) - 1); const int32_t b = (int32_t)(s >> 17); const int32_t v = b % n; if ((int64_t)b - v + (n - 1) <= INT32_MAX) return v; } } };
const Tint KBBACK(0x999999, 0.4, 0), WHITE(0xFFFFFF, 0.8, 0.6), BLACKKEY(0x404040, 0.5, 0);
}
Scene::Scene(std::shared_ptr<Song> s) : song(s) { for (Share &x : shares) x.see.over(s.get()); }
const std::vector<Tint> &Scene::tints(const ViewSettings &v) {
    if (!tint.empty() && tintsFor == v.colors && tintsLoop == v.loopColors) return tint;
    tintsFor = v.colors; tintsLoop = v.loopColors; tint.clear(); Random r(1); const int own = (int)v.colors.size();
    for (int i = 0, n = std::max(1, std::min(song->colors, 65536)); i < n; i++) {
        if (i < own || (v.loopColors && own)) { tint.emplace_back(v.colors[i % own]); continue; }
        const int a = r.next(360), b = 60 + r.next(40), c = 80 + r.next(20); tint.emplace_back(Tint::rgb(a, b, c), 0.6, 0.2);
    }
    return tint;
}
void Scene::build(Quads &q, const ViewSettings &v, int width, int height, int unit, int64_t timeUs) {
    u = (float)unit; q.clear(); if (width < 1 || height < 1) return;
    tints(v); w = width; h = height;
    if (bkgFor != v.background) { bkgFor = v.background; bkg = Tint(v.background, 0.7f, 1.3f); }
    if (redFor != v.bar) { redFor = v.bar; red = Tint(v.bar, 0.5, 0.2); }
    globals(v, timeUs); background(q); if (lines) measures(q);
    for (auto &l : lit) l = nullptr;
    int order[130], all = 0; for (int layer = 0; layer < 2; layer++) for (int k = std::max(0, startNote - 1); k <= std::min(127, endNote + 1); k++) if (K.black[k] == (layer == 1)) order[all++] = k;
    drawers().run(PARTS, [&](int p) { Share &x = shares[p]; x.q.clear(); for (int i = all * p / PARTS, z = all * (p + 1) / PARTS; i < z; i++) notes(x, order[i]); });
    for (Share &x : shares) q.add(x.q);
    if (v.keyboard) { if (flat) keysFlat(q); else keys(q); }
    q.rect(nx - 50, ny - 50, ncx + 100, 50, 0); q.rect(nx - 50, ny + h, ncx + 100, 50, 0); q.rect(nx - wcx - 50, ny - 50, wcx + 50, h + 100.f, 0); q.rect(nx + ncx, ny - 50, wcx + 50, h + 100.f, 0);
}
void Scene::globals(const ViewSettings &v, int64_t t) {
    now = t; clean = v.clean; lines = v.lines; flat = v.flat; span = std::max<int64_t>(1, (int64_t)(3.0 * v.noteSpeed * 1000000));
    startNote = std::min(v.firstKey, v.lastKey); endNote = std::max(v.firstKey, v.lastKey);
    if (v.keys == ViewSettings::ALL88) { startNote = 21; endNote = 108; } else if (v.keys == ViewSettings::SONG) { startNote = song->minNote; endNote = song->maxNote; } else if (v.keys == ViewSettings::ALL128) { startNote = 0; endNote = 127; }
    ncx = (float)w; const float buffer = (K.black[startNote] ? SHARP / 2 : 0) + (K.black[endNote] ? SHARP / 2 : 0);
    wcx = ncx / std::max(0.5f, K.whites[endNote + 1] - K.whites[startNote] + buffer);
    if (!v.keyboard) ncy = (float)h; else { const float max = h * KB, ideal = ((wcx / RATIO) / 0.95f + 2 * u) / 0.93f; ncy = std::floor(h - std::min(ideal, max) + 0.5f); }
    const int64_t per = std::max<int64_t>(1, (int64_t)((float)span / ncy + 0.5f));
    if (clean) rnd = (t >= 0 ? (t + per - 1) / per : t / per) * per; else rnd = (t - (t < 0 ? per : 0)) / per * per;
}
float Scene::noteX(int k) const {
    float x = ((K.black[startNote] ? 1 : 0) - (K.black[k] ? 1 : 0)) * SHARP / 2;
    if (K.black[k]) { const int p = k % 12; x += p == 1 || p == 6 ? -SHARP / 5 : p == 3 || p == 10 ? SHARP / 5 : 0; }
    return nx + wcx * (K.whites[k] - K.whites[startNote] + x);
}
void Scene::background(Quads &q) {
    q.rect(nx, ny, ncx, ncy, bkg.primary); if (!lines) return;
    for (int i = startNote + 1; i <= endNote; i++) if (!K.black[i - 1] && !K.black[i]) { const float x = near(nx + wcx * (K.whites[i] - K.whites[startNote] + (K.black[startNote] ? SHARP / 2 : 0))); q.rect(x - u, ny, 3 * u, ncy, bkg.dark, bkg.veryDark, bkg.veryDark, bkg.dark); }
}
static int64_t beat(int64_t tick, int64_t type, int64_t from, int div) { const int64_t o = tick - from; return o > 0 ? (o * type - 1) / (div * 4LL) + 1 : o * type / (div * 4LL); }
void Scene::measures(Quads &q) {
    const Song &s = *song; const int div = s.division; if (div & 0x8000) return;
    int ti = std::max(0, Song::last(s.tempoUs, now)), si = Song::last(s.signUs, now); if (si < 0 && !s.sign.empty() && s.signUs[0] <= s.firstNoteUs) si = 0;
    const int64_t dt = now - s.tempoUs[ti]; int64_t cur = dt >= 0 ? s.tempoTick[ti] + div * dt / s.tempo[ti] : s.tempoTick[ti] - (div * -dt + 1) / s.tempo[ti] - 1, per = 4, type = 4, from = 0;
    if (si >= 0) { per = s.sign[si] >> 8; type = 1LL << (s.sign[si] & 31); from = s.signTick[si]; }
    cur--;
    for (int guard = 0; guard < 100000; guard++) {
        int64_t nt = from + beat(cur + 1, type, from, div) * div * 4 / type;
        while (ti + 1 < (int)s.tempo.size() && nt > s.tempoTick[ti + 1]) ti++;
        while (si + 1 < (int)s.sign.size() && nt > s.signTick[si + 1]) { si++; per = s.sign[si] >> 8; type = 1LL << (s.sign[si] & 31); from = s.signTick[si]; nt = from + beat(from + 1, type, from, div) * div * 4 / type; }
        const int64_t b = beat(nt, type, from, div), at = s.tempoUs[ti] + s.tempo[ti] * (nt - s.tempoTick[ti]) / div; if (at > now + span) return;
        const float y = near(ny + ncy * (1 - (float)(at - rnd) / span));
        if (per != 0 && std::llabs(b) % per == 0 && y + u > ny) q.rect(nx, y - u, ncx, 3 * u, bkg.dark, bkg.dark, bkg.veryDark, bkg.veryDark);
        if (nt <= cur) return;
        cur = nt;
    }
}
/// Key k's notes, oldest first, only those owning a row of the picture; and what lights the key.
void Scene::notes(Share &x, int k) {
    const Song &s = *song; const int64_t a = s.keyAt[k], z = s.keyAt[k + 1]; if (a == z) return;
    const int U = s.unit, t = (int)(now / U - (now % U < 0)), top = (int)std::min<int64_t>(INT_MAX, (now + span) / U + 1); if (t > s.blockPeak[s.blockAt[k + 1] - 1]) return;
    const int rows = (int)ncy, sh = s.shift; const int64_t mask = (1LL << sh) - 1; if ((int)x.next.size() < rows + 2) x.next.resize(rows + 2);
    for (int i = 0; i <= rows + 1; i++) x.next[i] = i;
    int left = rows; size_t n = 0; bool keyDone = false; auto &found = x.found; if (found.empty()) found.resize(256);
    int64_t since = INT64_MAX, upTo = 0, most = 0; float was = -1e9f;      // (a note that begins at since or later, in the row of the last one, and ends by upTo is behind it; most: how long it may be)
    for (int64_t i = s.noteAfter(x.see, k, top) - 1; i >= a; i--) {
        if (((i - a) & mask) == mask || (n == 0 && !keyDone)) { const int64_t b = s.blockAt[k] + ((i - a) >> sh); if (s.blockPeak[b] < t) break; if (s.blockMax[b] < t || (clean && s.blockFirst[b] >= since && s.blockMax[b] <= upTo && (keyDone || s.blockFirst[b] > t))) { i = a + ((i - a) >> sh << sh); continue; } }
        const Note &o = x.see[i]; const int e = o.end, b = o.start; if (e < b || e < t || (b >= since && e <= upTo && (clean || e - b <= most) && (keyDone || b > t))) continue;
        if (!keyDone && b <= t && e > t) { lit[k] = &tint[o.color]; keyDone = true; }
        if (left <= 0) { if (keyDone) break; if (b > t) i = s.noteAfter(x.see, k, t); continue; }      // (only what lights the key is still wanted)
        // its rows, counted from the notes' bottom: covered already by later notes?
        float y = ny + ncy * (1 - (float)((int64_t)b * U - rnd) / span), cy; y = std::floor(y + 0.5f);
        if (clean) cy = std::max(u, y - near(ny + ncy * (1 - (float)((int64_t)e * U - rnd) / span))); else cy = near(ncy * ((float)((int64_t)(e - b) * U) / span));
        if (cy < 1) continue;
        if (y != was || e > upTo) { was = y; upTo = e; most = e - b; since = std::min<int64_t>(b, (int64_t)((rnd + (double)span * (1 - (y + 0.5 - ny) / ncy)) / U) + 2); }
        const int r0 = std::max(0, (int)(y - cy - ny)), r1 = std::min(rows, (int)(y - ny)); if (r1 <= r0 && (y - cy - ny >= rows || y <= ny)) continue;
        int r = x.root(r0); if (r >= r1) continue;
        while (r < r1) { x.next[r] = r + 1; left--; r = x.root(r + 1); }
        if (n == found.size()) found.resize(n * 2);
        found[n++] = o;
    }
    if (n == 0) return;
    const float px = noteX(k), cx = K.black[k] ? wcx * SHARP : wcx, in = std::max(std::min(std::floor(wcx * 0.15f / 2 + 0.5f), 3 * u), u), lo = ny - 5, hi = ny + ncy + 5; Quads &q = x.q;
    while (n > 0) {
        const Note &o = found[--n]; const int e = o.end, b = o.start; float y = std::floor(ny + ncy * (1 - (float)((int64_t)b * U - rnd) / span) + 0.5f), cy;
        if (clean) cy = std::max(u, y - near(ny + ncy * (1 - (float)((int64_t)e * U - rnd) / span))); else cy = near(ncy * ((float)((int64_t)(e - b) * U) / span));
        if (y > hi) { cy -= y - hi; y = hi; }
        if (y - cy < lo) { cy -= lo - (y - cy); y = lo + cy; }
        const Tint &c = tint[o.color]; if (flat) { q.rect(px, y - cy, cx, cy, c.primary); continue; }
        q.rect(px, y - cy, cx, cy, c.veryDark); if (cy > in * 2 && cx > in * 2) q.rect(px + in, y - cy + in, cx - in * 2, cy - in * 2, c.primary, c.dark, c.dark, c.primary);
    }
}

// ------------------------------------------------------------------ the keyboard

void Scene::keys(Quads &q) {
    const Tint &kb = KBBACK, &white = WHITE; const float ky = ny + ncy, kcy = h - ncy, tr = std::max(3 * u, near(kcy * 0.02f)), rcy = near(kcy * 0.05f), sp = 2 * u, topCY = near((kcy - sp - rcy - tr) * 0.95f), nearCY = kcy - sp - rcy - tr - topCY;
    q.rect(nx, ky, ncx, kcy, kb.veryDark); q.rect(nx, ky, ncx, tr, bkg.primary, bkg.primary, kb.veryDark, kb.veryDark); q.rect(nx, ky + tr, ncx, rcy, red.dark, red.dark, red.primary, red.primary); q.rect(nx, ky + tr + rcy, ncx, sp, kb.dark);
    const float gap = std::max(u, near(wcx * 0.05f)), gap1 = gap - std::floor(gap / 2 + 0.5f), scy = topCY * 0.67f, y = ky + tr + rcy + sp;
    int a = K.black[startNote] ? startNote - 1 : startNote, z = K.black[endNote] ? endNote + 1 : endNote; float x = nx + (K.black[startNote] ? wcx * (SHARP / 2 - 1) : 0);
    for (int i = a; i <= z; i++) {
        if (black(i)) continue;
        const Tint *c = i < 128 ? lit[i] : nullptr; const float kx = x + gap1, kw = wcx - gap;
        if (!c) {
            q.rect(kx, y, kw, topCY + nearCY, white.dark, white.dark, white.primary, white.primary); q.rect(kx, y + topCY, kw, nearCY, white.dark, white.dark, white.veryDark, white.veryDark); q.rect(kx, y + topCY, kw, 2 * u, kb.dark, kb.dark, white.veryDark, white.veryDark);
            if (i == 60) { const float mg = near(wcx * 0.25f), mw = wcx - mg * 2 - gap, my = std::max(y + topCY - mw - 5 * u, y + scy + 5 * u); if (mw > 0 && y + topCY - 5 * u > my) q.rect(kx + mg, my, mw, y + topCY - 5 * u - my, white.dark); }
        } else {
            q.rect(kx, y, kw, topCY + nearCY - 2 * u, c->dark, c->dark, c->primary, c->primary); q.rect(kx, y + topCY + nearCY - 2 * u, kw, 2 * u, c->dark);
            if (i == 60) { const float mg = near(wcx * 0.25f), mw = wcx - mg * 2 - gap, my = std::max(y + topCY + nearCY - mw - 7 * u, y + scy + 5 * u); if (mw > 0 && y + topCY + nearCY - 7 * u > my) q.rect(kx + mg, my, mw, y + topCY + nearCY - 7 * u - my, c->dark); }
        }
        q.rect(std::floor(kx + kw + 0.5f), y, gap, topCY + nearCY, kb.veryDark, kb.primary, kb.primary, kb.veryDark); x += wcx;
    }
    a = startNote != 21 && !K.black[startNote] && startNote > 0 && K.black[startNote - 1] ? startNote - 1 : startNote; z = endNote != 108 && !K.black[endNote] && endNote != 127 && black(endNote + 1) ? endNote + 1 : endNote;
    for (int i = a; i <= z; i++) if (black(i)) {
        const float cx = wcx * SHARP, bx = noteX(i), t1 = bx + cx * 0.15f, t2 = t1 + cx * 0.7f; const bool on = lit[i]; const Tint &c = on ? *lit[i] : BLACKKEY; const float up = on ? nearCY * 0.25f : nearCY; const int p = c.primary, side = on ? c.dark : c.veryDark;
        q.quad(t1, y + scy - up, t2, y + scy - up, bx + cx, y + scy, bx, y + scy, p, p, side, side); q.quad(t1, y - up, t1, y + scy - up, bx, y + scy, bx, y, p, p, side, side); q.quad(t2, y + scy - up, t2, y - up, bx + cx, y, bx + cx, y + scy, p, p, side, side); q.rect(t1, y - up, t2 - t1, scy, side);
        const float t = y - up;
        if (on) { q.quad(t1, t, t2, t, t2, t + scy * 0.35f, t1, t + scy * 0.25f, p, p, p, p); q.quad(t1, t + scy * 0.25f, t2, t + scy * 0.35f, t2, t + scy * 0.75f, t1, t + scy * 0.65f, p, p, c.dark, c.dark); }
        else { q.quad(t1, t, t2, t, t2, t + scy * 0.45f, t1, t + scy * 0.35f, c.dark, c.dark, p, p); q.quad(t1, t + scy * 0.35f, t2, t + scy * 0.45f, t2, t + scy * 0.65f, t1, t + scy * 0.55f, p, p, c.veryDark, c.veryDark); }
    }
}
static int lighter(int c, float t) { const int r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255; return (int)(r + (255 - r) * t + 0.5f) << 16 | (int)(g + (255 - g) * t + 0.5f) << 8 | (int)(b + (255 - b) * t + 0.5f); }
static void face(Quads &q, const Tint *c, float x, float y, float cx, float cy, int off) { if (!c) q.rect(x, y, cx, cy, off); else { const int t = lighter(c->primary, 0.3f); q.rect(x, y, cx, cy, t, t, c->primary, c->primary); } }
/// The flat look: plain keys under a flat bar, without any depth.
void Scene::keysFlat(Quads &q) {
    const float bar = std::floor((h - ncy) * 0.05f + 0.5f), y = ny + ncy + bar, cy = h - ncy - bar, gap = std::max(u, near(wcx * 0.05f)), gap1 = gap - std::floor(gap / 2 + 0.5f), scy = std::floor(cy * 0.62f + 0.5f);
    q.rect(nx, y, ncx, cy, KBBACK.veryDark); q.rect(nx, y - bar, ncx, bar, red.primary);
    const int a = K.black[startNote] ? startNote - 1 : startNote, z = K.black[endNote] ? endNote + 1 : endNote; float x = nx + (K.black[startNote] ? wcx * (SHARP / 2 - 1) : 0);
    for (int i = a; i <= z; i++) if (!black(i)) {
        const Tint *c = i < 128 ? lit[i] : nullptr; face(q, c, x + gap1, y, wcx - gap, cy, WHITE.primary);
        if (i == 60) { const float mg = near(wcx * 0.25f), mw = wcx - mg * 2 - gap, my = std::max(y + cy - mw - 5 * u, y + scy + 5 * u); if (mw > 0 && y + cy - 5 * u > my) q.rect(x + gap1 + mg, my, mw, y + cy - 5 * u - my, c ? lighter(c->primary, 0.5f) : WHITE.dark); }
        x += wcx;
    }
    for (int i = startNote; i <= endNote; i++) if (black(i)) face(q, lit[i], noteX(i), y, wcx * SHARP, scy, KBBACK.veryDark);
}
