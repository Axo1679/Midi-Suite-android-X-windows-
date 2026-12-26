#include "Gpu.h"

std::function<Chip *()> chipMaker; std::atomic<bool> Gpu::full{false}, Gpu::rest{false}; std::atomic<double> Gpu::spent{0};
static std::mutex SAY; static std::string NAME, PROBLEM;
std::string Gpu::name() { std::lock_guard<std::mutex> l(SAY); return NAME; }
std::string Gpu::problem() { std::lock_guard<std::mutex> l(SAY); return PROBLEM; }
static void say(const std::string &n, const std::string &p) { std::lock_guard<std::mutex> l(SAY); NAME = n; PROBLEM = p; }

std::unique_ptr<Gpu> Gpu::open(int parts) {
    std::unique_ptr<Gpu> g(new Gpu); g->chip.reset(chipMaker ? chipMaker() : nullptr);
    std::string bad = g->chip ? g->chip->open() : "This version can't use it.";
    if (bad.empty()) { g->most = g->chip->most(); g->size = std::min<int64_t>(g->most, 32 << 20); bad = g->chip->room(g->size); }
    if (!bad.empty()) { say("", bad); return nullptr; }
    for (int i = 0; i < parts; i++) g->parts.emplace_back(new Part(*g, i, parts));
    say(g->chip->name, ""); full = false; return g;
}
int Gpu::Part::take(SoundBank::Sample *s, const Audio16 &a, int64_t frames) {
    if (g.off() || rows >= ROWS || (free_.empty() && index + next * of >= SLOTS)) return -1;
    const int64_t p = g.hold(s, a, frames); if (p < 0) return -1;
    base = (uint32_t)(p / 2); if (free_.empty()) return index + next++ * of;
    const int i = free_.back(); free_.pop_back(); return i;
}
void Gpu::Part::done() { for (auto &x : left) { free_.push_back(x.first); g.drop(x.second); } left.clear(); }

// ------------------------------------------------------------------ the samples there

/// Where the sample is, or will be before the next table is worked out (-1: there is no room); kept until it is dropped as often.
int64_t Gpu::hold(SoundBank::Sample *s, const Audio16 &a, int64_t frames) {
    std::lock_guard<std::mutex> l(m); auto f = places.find(s); Place *p = f == places.end() ? nullptr : f->second;
    if (!p) {
        const int64_t bytes = (frames * 2 + 3) / 4 * 4; int64_t at = find(bytes);
        while (at < 0) {
            Place *old = nullptr; for (auto &q : order) if (!q.second->users && (!old || q.second->used < old->used)) old = q.second.get();      // (the one not played for longest makes room)
            if (!old) { full = true; return -1; }
            leave(old); at = find(bytes);
        }
        p = new Place{ at, bytes, 0, 0, false, s, a, frames }; order[at].reset(p); places[s] = p; news.push_back(p); wants = std::max(wants, at + bytes);
    }
    p->users++; p->old = false; p->used = ++tick; return p->at;
}
int64_t Gpu::find(int64_t bytes) const { int64_t at = SINC_WORDS * 4; for (auto &p : order) { if (p.second->at - at >= bytes) return at; at = p.second->at + p.second->bytes; } return at + bytes <= most ? at : -1; }
void Gpu::leave(Place *p) { news.erase(std::remove(news.begin(), news.end(), p), news.end()); places.erase(p->of); order.erase(p->at); }
void Gpu::drop(SoundBank::Sample *s) { std::lock_guard<std::mutex> l(m); auto f = places.find(s); if (f != places.end() && --f->second->users == 0 && f->second->old) leave(f->second); }
void Gpu::forget() { std::lock_guard<std::mutex> l(m); std::vector<Place *> out; for (auto &p : order) { p.second->old = true; if (!p.second->users) out.push_back(p.second.get()); } for (Place *p : out) leave(p); }

// ------------------------------------------------------------------ the work

std::string Gpu::work(int rows, int frames, int points, const float *sinc) {
    std::string bad; const int blocks = frames / 64;
    if (wants > size) { size = std::min(most, std::max(wants, size * 2)); bad = chip->room(size); if (!bad.empty()) return bad; }
    std::vector<int16_t> end(2);
    for (Place *p : news) {
        const int64_t even = p->frames / 2 * 4; if (even) bad = chip->put(p->at, p->audio.d, even);
        if (bad.empty() && p->bytes > even) { end[0] = p->audio.d[p->frames - 1]; end[1] = 0; bad = chip->put(p->at + even, end.data(), 4); }
        p->audio = Audio16(); if (!bad.empty()) return bad;
    }
    news.clear();
    if (points > 1 && had != points) { had = points; bad = chip->put(0, sinc, 257 * points * 4); if (!bad.empty()) return bad; }
    const uint32_t head[HEAD_WORDS] = { (uint32_t)rows, (uint32_t)blocks, (uint32_t)points }; std::vector<std::pair<const void *, size_t>> t{ { head, sizeof head } };
    for (auto &p : parts) if (p->rows) t.push_back({ p->table.data(), (size_t)p->rows * blocks * VOICE_WORDS * 4 });
    got.resize(frames * 4); return chip->run(t, (rows + 63) / 64, frames * 4, got.data());
}
void Gpu::run(int frames, int points, const float *sinc, float *l, float *r, float *rv, float *cv) {
    int rows = 0; for (auto &p : parts) rows += p->rows;
    if (rows && !broken) {
        const double t0 = seconds(); const std::string bad = work(rows, frames, points, sinc); spent = spent + (seconds() - t0);
        if (bad.empty()) for (int i = 0; i < frames; i++) { const float *o = &got[i * 4]; l[i] += o[0]; r[i] += o[1]; rv[i] += o[2]; cv[i] += o[3]; }
        else if (!rest) { broken = true; say("", "It stopped working: " + bad); }
    }
    for (auto &p : parts) p->done();
}
