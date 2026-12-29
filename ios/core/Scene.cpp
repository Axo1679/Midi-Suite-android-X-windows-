#include "Falling.h"
#include <map>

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
    const size_t all = (size_t)(n + o.n) * 4; if (all > abgr.size()) { abgr.resize(std::max(all, abgr.size() * 2)); xy.resize(abgr.size() * 2); if (skin) uv.resize(xy.size()); }
    if (skin && o.n) memcpy(&uv[(size_t)n * 8], o.uv.data(), (size_t)o.n * 32);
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
Scene::~Scene() = default;
void Scene::follow(const ViewSettings &v, int width, int height, int64_t timeUs) { if (!v.falling || v.neon || !v.syn.moves()) return; if (!passing) passing.reset(new Quads()); build(*passing, v, width, height, 1, timeUs); }
Scene::Scene(std::shared_ptr<Song> s) : song(s) { for (Share &x : shares) x.see.over(&s->all); }
const std::vector<Tint> &Scene::tints(const ViewSettings &v) {
    if (!tint.empty() && tintsFor == v.colors && tintsLoop == v.loopColors) return tint;
    painted++; tintsFor = v.colors; tintsLoop = v.loopColors; tint.clear(); Random r(1); const int own = (int)v.colors.size();
    for (int i = 0, n = std::max(1, std::min(song->colors, 65536)); i < n; i++) {
        if (i < own || (v.loopColors && own)) { tint.emplace_back(v.colors[i % own]); continue; }
        const int a = r.next(360), b = 60 + r.next(40), c = 80 + r.next(20); tint.emplace_back(Tint::rgb(a, b, c), 0.6, 0.2);
    }
    return tint;
}
void Scene::build(Quads &q, const ViewSettings &v, int width, int height, int unit, int64_t timeUs) {
    u = (float)unit; file = Falling::file(v.syn, v.neon); const Skin *skin = v.falling ? Skin::of(file) : nullptr; q.clear(skin); if (width < 1 || height < 1) return;
    tints(v); w = width; h = height;
    if (bkgFor != v.background) { bkgFor = v.background; bkg = Tint(v.background, 0.7f, 1.3f); }
    if (redFor != v.bar) { redFor = v.bar; red = Tint(v.bar, 0.5, 0.2); }
    std::shared_lock<std::shared_mutex> look(song->looking); by = beat(v); globals(v, by ? by->at(timeUs) : timeUs); { const int64_t shown = now; now = timeUs; until = by ? std::max(now, by->back((double)(shown + span))) : now + span; }
    song->seen(timeUs, until - now);
    if (falling) {
        if (!fall) fall.reset(new Falling(song)); fall->begin(v.syn, neon, skin, tint, timeUs, std::max<int64_t>(0, song->passed(until) - song->passed(now)), song->maxNps(song->totalUs) * ((double)span / 1e6), u, (float)w, (float)h, nx, ncx, wcx, ny + ncy, v.keyboard, gloss); fall->keys(startNote, endNote, *this); fall->motes.clear(); seen = v.syn.byNotes() && !neon;
        behind = fall->back(v.background == ViewSettings().background ? -1 : v.background); q.rect(nx, ny, ncx, (float)h, behind); if (lines) { fall->lines(q, behind); measures(q); }
    } else { background(q); if (lines) measures(q); }
    q.plain = q.n;
    under = falling && clean && fall->shortens() ? (int)ncy / 2 : 0;
    if (by) { const int n = (int)std::max(1.f, ncy), most = n + under; rowAt.resize((size_t)most + 2); rowAt[0] = INT64_MIN; for (int i = 1; i <= most; i++) rowAt[(size_t)i] = (int64_t)std::ceil(by->back(rnd + (double)span * (i - under) / n) / (double)song->unit); rowAt[(size_t)most + 1] = INT64_MAX; }
    for (auto &l : lit) l = nullptr;
    int order[130], all = 0; for (int layer = 0; layer < 2; layer++) for (int k = std::max(0, startNote - 1); k <= std::min(127, endNote + 1); k++) if (K.black[k] == (layer == 1)) order[all++] = k;
    drawers().run(PARTS, [&](int p) { Share &x = shares[p]; x.q.clear(skin); x.seen = 0; for (int i = all * p / PARTS, z = all * (p + 1) / PARTS; i < z; i++) notes(x, order[i]); });
    if (falling) { for (const Share &x : shares) for (int i = 0; i < x.seen; i++) fall->motes.note(x.keys[(size_t)i], x.ends[(size_t)i * 2], x.ends[(size_t)i * 2 + 1], x.hues[(size_t)i]); fall->sound(lit); fall->low(q); }
    for (Share &x : shares) q.add(x.q);
    if (falling) fall->middle(q);
    if (v.keyboard) { if (falling) fall->keyboard(q, v.bar == ViewSettings().bar ? -1 : v.bar & 0xFFFFFF); else if (flat) keysFlat(q); else keys(q); }
    if (falling) fall->high(q);
    q.rect(nx - 50, ny - 50, ncx + 100, 50, 0); q.rect(nx - 50, ny + h, ncx + 100, 50, 0); q.rect(nx - wcx - 50, ny - 50, wcx + 50, h + 100.f, 0); q.rect(nx + ncx, ny - 50, wcx + 50, h + 100.f, 0);
}
void Scene::globals(const ViewSettings &v, int64_t t) {
    now = t; clean = v.clean; lines = v.lines; flat = v.flat; neon = v.neon; ticks = v.ticks; falling = v.falling && Skin::of(file); slim = falling ? Falling::slim(file) : SHARP; span = std::max<int64_t>(1, (int64_t)(3.0 * v.noteSpeed * 1000000));
    startNote = std::min(v.firstKey, v.lastKey); endNote = std::max(v.firstKey, v.lastKey);
    if (v.keys == ViewSettings::ALL88) { startNote = 21; endNote = 108; } else if (v.keys == ViewSettings::SONG) { startNote = song->minNote; endNote = song->maxNote; } else if (v.keys == ViewSettings::ALL128) { startNote = 0; endNote = 127; }
    ncx = (float)w; const float buffer = (K.black[startNote] ? slim / 2 : 0) + (K.black[endNote] ? slim / 2 : 0);
    wcx = ncx / std::max(0.5f, K.whites[endNote + 1] - K.whites[startNote] + buffer);
    if (!v.keyboard) ncy = (float)h; else if (falling) ncy = std::floor(h - Falling::high(v.syn, neon, endNote - startNote + 1, (float)w, (float)h) + 0.5f); else { const float max = h * KB, ideal = ((wcx / RATIO) / 0.95f + 2 * u) / 0.93f; ncy = std::floor(h - std::min(ideal, max) + 0.5f); }
    int64_t per = std::max<int64_t>(1, (int64_t)((float)span / ncy + 0.5f)); if (clean) { per |= 1; span = per * std::max<int64_t>(1, (int64_t)ncy); }      // (a row is a whole, odd number of microseconds: then all notes go down row by row together, and short ones don't vanish behind each other for a moment)
    if (clean) rnd = (t >= 0 ? (t + per - 1) / per : t / per) * per; else rnd = (t - (t < 0 ? per : 0)) / per * per;
}
float Scene::noteX(int k) const {
    float x = ((K.black[startNote] ? 1 : 0) - (K.black[k] ? 1 : 0)) * slim / 2;
    if (K.black[k]) { const int p = k % 12; x += falling ? Falling::nudge(file, k) : p == 1 || p == 6 ? -SHARP / 5 : p == 3 || p == 10 ? SHARP / 5 : 0; }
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
        int64_t nt = from + ::beat(cur + 1, type, from, div) * div * 4 / type;
        while (ti + 1 < (int)s.tempo.size() && nt > s.tempoTick[ti + 1]) ti++;
        while (si + 1 < (int)s.sign.size() && nt > s.signTick[si + 1]) { si++; per = s.sign[si] >> 8; type = 1LL << (s.sign[si] & 31); from = s.signTick[si]; nt = from + ::beat(from + 1, type, from, div) * div * 4 / type; }
        const int64_t b = ::beat(nt, type, from, div), at = s.tempoUs[ti] + s.tempo[ti] * (nt - s.tempoTick[ti]) / div; if (at > until) return;
        const float y = near(ny + ncy * (1 - (float)((by ? by->at(at) : at) - rnd) / span));
        const bool first = per != 0 && std::llabs(b) % per == 0; if (falling) { if ((first || fall->beats()) && y >= ny && y < ny + ncy) fall->bar(q, behind, y, !first, by || ticks); }
        else if (first && y + u > ny) q.rect(nx, y - u, ncx, 3 * u, bkg.dark, bkg.dark, bkg.veryDark, bkg.veryDark);
        if (nt <= cur) return;
        cur = nt;
    }
}
/// Key k's notes, oldest first, only those owning a row of the picture; and what lights the key.
float Scene::wide(int k) const { return K.black[k] ? wcx * slim : wcx; }
void Scene::notes(Share &x, int k) {
    const size_t rows = (size_t)std::max(1.f, ncy) + (size_t)under + 2; if (x.found.size() < rows) { x.found.resize(rows); x.gap.resize(rows * 2); }
    int on = -1, n; if (!by) n = notes::flat(x.see, { now, rnd - span / (int64_t)std::max(1.f, ncy) * under, span + span / (int64_t)std::max(1.f, ncy) * under, ny, ncy + under, u, clean }, k, x.found.data(), x.gap.data(), on);
    else {
        const int t = (int)(now >= 0 ? now / song->unit : -((-now + song->unit - 1) / song->unit)); notes::Seen o[16]; int hard[16]; if (t >= 0 && notes::sounding(x.see, k, t, o, hard) > 0) on = o[0].color;
        n = notes::along(x.see, k, t, (int)std::min<int64_t>(INT_MAX - 1, until / song->unit), rowAt.data(), (int)std::max(1.f, ncy) + under, x.found.data(), x.gap.data());
    }
    if (on >= 0) lit[k] = &tint[(size_t)on]; if (n == 0 || (falling && !fall->shows() && !seen)) return;
    const int64_t U = song->unit; const auto &found = x.found;
    const float px = noteX(k), cx = K.black[k] ? wcx * slim : wcx, in = std::max(std::min(std::floor(wcx * 0.15f / 2 + 0.5f), 3 * u), u), lo = ny - (falling ? 2 * cx + 5 : 5), hi = ny + ncy + (falling ? 2 * cx + 5 : 5); Quads &q = x.q; const bool shorten = falling && fall->shortens(); const float least = falling ? fall->least() : 0;
    // (as if it were round: a shine along it, left of its middle)
    const auto glossy = [&](float a, float b, float w, float h, const Tint &c) { const int s = (int)(shade(0xFF000000u | (uint32_t)c.primary, (int)(150 * gloss)) & 0xFFFFFF); const float m = w * 0.35f; q.rect(a, b, m, h, c.primary, s, s, c.primary); q.rect(a + m, b, w - m, h, s, c.dark, c.dark, s); };
    const auto row = [&](int t) { return std::floor(ny + ncy * (1 - (float)(at(t) - rnd) / span) + 0.5f); };
    // (the Synthesia view: how a note looks goes by how far off the next one is in the song, above the picture as well. By how many are in the picture, notes would become thin, and thick again, whenever a full part comes in at the top)
    const int next = falling ? notes::after(x.see, k, found[0].start) : 0; const float above = next == INT_MAX ? -1e9f : falling ? row(next) : 0;
    while (n > 0) {
        const notes::Seen &o = found[(size_t)--n]; const int e = o.end, b = o.start; float y = row(b), cy; int crowd = 0;
        if (clean) cy = std::max(u, y - near(ny + ncy * (1 - (float)(at(e) - rnd) / span))); else cy = near(ncy * (by ? (float)(at(e) - at(b)) / span : (float)((int64_t)(e - b) * U) / span));
        if (falling) {
            // (to: where the next one begins that begins in a row above. Of those past the keys not all are in found: these are asked for)
            float to = above; if (y > ny + ncy + under) { int t = b; for (int i = 0; i < 8; i++) { t = notes::after(x.see, k, t); to = t == INT_MAX ? -1e9f : row(t); if (to < y) break; } }
            else for (int m = n - 1; m >= 0; m--) { const float r = row(found[(size_t)m].start); if (r < y) { to = r; break; } }
            to = std::min(to, y - 1); if (shorten) cy = fall->shorter(cy, y - to); crowd = (int)std::min(9999.f, ncy / (y - to));
            if (cy < least) cy = least; if (under > 0 && y - cy >= ny + ncy) continue;       // (all that is left of it is below the keys)
            if (seen) { x.keys.resize((size_t)x.seen + 1); x.hues.resize((size_t)x.seen + 1); x.ends.resize((size_t)x.seen * 2 + 2); x.keys[(size_t)x.seen] = k; x.hues[(size_t)x.seen] = tint[o.color].primary & 0xFFFFFF; x.ends[(size_t)x.seen * 2] = (ny + ncy - std::min(y, ny + ncy)) / wcx; x.ends[(size_t)x.seen++ * 2 + 1] = (ny + ncy - std::max(y - cy, ny - 0.2f * ncy)) / wcx; }
        }
        if (y > hi) { cy -= y - hi; y = hi; }
        if (y - cy < lo) { cy -= lo - (y - cy); y = lo + cy; }
        const Tint &c = tint[o.color]; if (falling) { if (cy > 0 && fall->shows()) fall->note(q, k, px, y - cy, cx, cy, &c, crowd); continue; }
        if (flat) { if (gloss > 0 && cx >= 6 * u) glossy(px, y - cy, cx, cy, c); else q.rect(px, y - cy, cx, cy, c.primary); continue; }
        q.rect(px, y - cy, cx, cy, c.veryDark);
        if (cy > in * 2 && cx > in * 2) { if (gloss > 0 && cx - in * 2 >= 6 * u) glossy(px + in, y - cy + in, cx - in * 2, cy - in * 2, c); else q.rect(px + in, y - cy + in, cx - in * 2, cy - in * 2, c.primary, c.dark, c.dark, c.primary); }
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

// ------------------------------------------------------------------ tick based note timing

std::shared_ptr<const Beat> Beat::of(const std::shared_ptr<Song> &s) {
    if ((s->division & 0x8000) || s->division <= 0) return nullptr;
    std::map<int, int64_t> all; const size_t n = s->tempo.size(); for (size_t i = 0; i < n; i++) { const int64_t len = (i + 1 < n ? s->tempoUs[i + 1] : std::max(s->totalUs, s->tempoUs[i] + 1)) - s->tempoUs[i]; if (len > 0) all[s->tempo[i]] += len; }
    if (all.size() < 2) return nullptr;
    int best = 0; int64_t most = 0; for (const auto &e : all) if (e.first > 0 && e.second > most) { most = e.second; best = e.first; }
    if (!best) return nullptr;
    auto b = std::make_shared<Beat>(); b->s = s.get(); b->base = (double)best / s->division; b->first = std::max(0, Song::last(s->tempoUs, 0)); return b;
}
int64_t Beat::at(int64_t us) const { const size_t i = (size_t)std::max(first, Song::last(s->tempoUs, us)); return (int64_t)std::floor((s->tempoTick[i] + (us - s->tempoUs[i]) * (double)s->division / std::max(1, s->tempo[i])) * base + 0.5); }
int64_t Beat::back(double v) const { const double tick = v / base; const size_t i = (size_t)std::max(first, Song::last(s->tempoTick, (int64_t)std::floor(std::max(-9e17, std::min(9e17, tick))))); return (int64_t)std::max(-9e17, std::min(9e17, std::floor(s->tempoUs[i] + (tick - s->tempoTick[i]) * s->tempo[i] / s->division))); }
