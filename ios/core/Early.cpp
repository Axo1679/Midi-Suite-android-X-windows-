#include "Early.h"

void Early::Shot::make(const Settings &s, int W, int H, int N, int64_t t) {
    const Both b(Both::way(s), W, H); made = false; w = b.w; h = b.h; n = N; time = t; space = s.trail.on; plane = Both::flat(s); const float gloss = s.look.shine();
    if (plane) { scene.gloss = gloss; scene.build(q, s.view, w * n, h * n, n, time); if (s.look.sparks || s.look.keys) flat.flat(scene, s.view, s.look, time); }
    if (space) { trail.gloss = gloss; trail.build(s.trail, s.view, w, h, time); if (s.look.sparks) sparks.deep(trail, scene.tints(s.view), s.look, time); }
    made = true;
}
Early::Early(std::shared_ptr<Song> song, const Settings &s, int w, int h, int n, int64_t frames, std::function<int64_t(int64_t)> at) : n(n), set(s), w(w), h(h), frames(frames), at(std::move(at)) {
    const size_t many = (size_t)std::max(2, std::min(6, (int)std::thread::hardware_concurrency() - 2)); ready.assign(many, -1); for (size_t i = 0; i < many; i++) shots.emplace_back(new Shot(song));
    for (size_t i = 0; i < many; i++) threads.emplace_back([this, i] { work(i); });
}
Early::~Early() { { std::lock_guard<std::mutex> l(m); over = true; } go.notify_all(); for (std::thread &t : threads) t.join(); }
void Early::work(size_t me) {
    Crew::alone() = true; if (Crew::begin) Crew::begin(false); Shot &s = *shots[me]; int64_t passed = 0, moved = 0; const int64_t many = (int64_t)shots.size();
    try {
        for (int64_t f = (int64_t)me; f < frames; f += many) {
            { std::unique_lock<std::mutex> l(m); go.wait(l, [&] { return over || gone > f - many; }); if (over) return; }
            // (the keys of the 3D view move from picture to picture: those that others make are followed)
            if (set.trail.on) for (; passed < f; passed++) s.trail.follow(set.trail, set.view, at(passed));
            if (Both::flat(set) && set.view.falling && !set.view.neon) { const Both b(Both::way(set), w, h); for (; moved < f; moved++) s.scene.follow(set.view, b.w, b.h, at(moved)); } moved = f + 1;
            passed = f + 1; s.make(set, w, h, n, at(f)); { std::lock_guard<std::mutex> l(m); ready[me] = f; } go.notify_all();
        }
    } catch (...) { { std::lock_guard<std::mutex> l(m); bad = std::current_exception(); } go.notify_all(); }
}
Early::Shot &Early::take(int64_t f) { const size_t i = (size_t)f % shots.size(); std::unique_lock<std::mutex> l(m); go.wait(l, [&] { return ready[i] == f || bad; }); if (bad) std::rethrow_exception(bad); return *shots[i]; }
void Early::done(int64_t f) { { std::lock_guard<std::mutex> l(m); gone = f + 1; } go.notify_all(); }
