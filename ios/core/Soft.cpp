#include "Soft.h"
#pragma clang diagnostic ignored "-Wunused-function"
#include "Raster.h"

void Soft::frame(int w, int h, Scene *s, Trail *t, const Song *song, int64_t time, float density, const Settings &set, int ssaa, Graphs &graphs, bool own) {
    const bool plots = song && set.graphs.on; const int way = song && s && t ? Both::way(set) : +Both::OFF; used = 1;
    if (plots) {
        Stats::graphs(graphs, set, *song, time, w, h, density); const size_t all = graphs.argb.size(); xy.resize(all * 8); col.resize(all * 4);
        for (size_t i = 0; i < all; i++) {
            const float *r = &graphs.rect[i * 4], a = r[0], b = r[1], c = a + r[2], d = b + r[3], p[] = { a, b, c, b, c, d, a, d }; memcpy(&xy[i * 8], p, sizeof p);
            const uint32_t k = graphs.argb[i]; for (int j = 0; j < 4; j++) col[i * 4 + j] = (k & 0xFF00FF00u) | (k & 255) << 16 | (k >> 16 & 255);
        }
    }
    if (way != Both::FRONT) under.clear();
    if (way == Both::OFF) { view(w, h, song && set.trail.on && t, s, t, song, time, set, ssaa, plots ? &graphs : nullptr); return; }
    if (way == Both::FRONT) { view(w, h, false, s, t, song, time, set, own ? Both::samples(set, false, ssaa) : ssaa, nullptr); under.swap(pix); view(w, h, true, s, t, song, time, set, own ? Both::samples(set, true, ssaa) : ssaa, plots ? &graphs : nullptr); return; }
    const Both b(way, w, h); whole.assign((size_t)w * h, 0xFF000000u);
    for (int i = 0; i < 2; i++) { view(b.w, b.h, i == 1, s, t, song, time, set, own ? Both::samples(set, i == 1, ssaa) : ssaa, nullptr); const int X = i ? b.deepX : b.flatX, Y = i ? b.deepY : b.flatY; for (int y = 0; y < b.h; y++) memcpy(&whole[(size_t)(Y + y) * w + X], &pix[(size_t)y * b.w], (size_t)b.w * 4); }
    pix.swap(whole); if (plots) { RTo o = { pix.data(), nullptr, w, h, 0, h }; rquads(&o, xy.data(), col.data(), (int)graphs.argb.size(), R_TIMES); }
}
/// One of the two views, into pix.
void Soft::view(int w, int h, bool space, Scene *s, Trail *t, const Song *song, int64_t time, const Settings &set, int ssaa, const Graphs *plots) {
    const int n = song ? std::max(1, std::min(4, ssaa)) : 1; used = std::max(used, n); pix.resize((size_t)w * h); const bool flat = song && !space && s;
    if (space) { t->gloss = 0; t->build(set.trail, set.view, w, h, time); } else if (flat) { s->gloss = 0; s->build(q, set.view, w * n, h * n, n, time); }
    skin = flat && q.skin ? q.skin->pixels(true) : nullptr; if (skin && skin->empty()) skin = nullptr;
    const int bands = std::max(drawers().size * 3, (int)((int64_t)w * h * n * n * 8 >> 24) + 1); drawers().run(bands, [&](int i) { band(i, bands, w, h, n, space ? t : nullptr, flat, set, plots); });
}
/// Some of the frame's rows, from the background to the graphs.
void Soft::band(int i, int bands, int w, int h, int n, Trail *t, bool flat, const Settings &set, const Graphs *plots) {
    RTo o = { pix.data(), nullptr, w, h, (int)((int64_t)h * i / bands), (int)((int64_t)h * (i + 1) / bands) }; if (o.a >= o.b) return;
    static thread_local std::vector<uint32_t> own; static thread_local std::vector<float> depth; const int W = w * n; const size_t room = (size_t)(o.b - o.a) * n * W, before = (size_t)o.a * n * W;
    RTo b = { pix.data(), nullptr, W, h * n, o.a * n, o.b * n };        // (its own rows only: as if they were part of the whole)
    if (n > 1) { if (own.size() < room) own.resize(room); b.pix = own.data() - before; }
    if (t) { if (depth.size() < room) depth.resize(room); b.z = depth.data() - before; }
    rclear(&b, t != nullptr);
    if (t) {
        if (!under.empty()) rphoto(&b, under.data(), w, h, (float)set.trail.pfaLight / 100, n); else if (!photo.empty()) rphoto(&b, photo.data(), photoW, photoH, (float)set.trail.picLight / 100, n);
        const float strength = std::max(0.01f, (float)set.trail.auraStrength); auto glow = [&](int how) { rmesh(&b, t->aura.xyz.data(), t->aura.abgr.data(), t->aura.n, t->camera, how, ring.data(), strength); };
        for (const Mesh &m : t->notes) rmesh(&b, m.xyz.data(), m.abgr.data(), m.n, t->camera, R_OVER | R_DEPTH, nullptr, 0);
        if (t->auraFirst) glow(R_GLOW);
        rmesh(&b, t->keys.xyz.data(), t->keys.abgr.data(), t->keys.n, t->camera, R_LESS, nullptr, 0);
        if (!t->auraFirst) glow(R_GLOW);
    } else if (flat && skin) rpictures(&b, q.xy.data(), q.abgr.data(), q.uv.data(), q.n, skin->data(), q.skin->w, q.skin->h); else if (flat) rquads(&b, q.xy.data(), q.abgr.data(), q.n, R_SOLID);
    if (n > 1) rmean(&o, b.pix, n);
    if (plots) rquads(&o, xy.data(), col.data(), (int)plots->argb.size(), R_TIMES);
}
