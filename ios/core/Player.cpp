#include "Player.h"

Player::Player(std::shared_ptr<Song> s, const SynthSettings &set, std::shared_ptr<FontList> f, double ahead) : song(s), synth(set, f), rate(set.rate),
    ring((size_t)std::max(4.0, std::min(ahead, 60.0) * set.rate / N)), nextUs(startUs()), shown(startUs()) {
    maker = std::thread([this] { if (Crew::begin) Crew::begin(true); make(); });
}
Player::~Player() {
    if (!paused_) { stopOutput(); paused_ = true; }
    { std::lock_guard<std::mutex> l(m); closed = true; } go.notify_all(); maker.join();
}
double Player::bufferedSecs() const { const uint64_t a = made, b = std::max(taken.load(), dead.load()); return a > b ? (double)(a - b) * N / rate : 0; }

bool Player::setPaused(bool p) {
    if (p == paused_) return true;
    if (p) {
        const int64_t t = time(); stopOutput();
        std::lock_guard<std::mutex> l(m); shown = t; paused_ = true; stopped = true; go.notify_all(); return true;
    }
    if (time() >= endUs()) seek(startUs());
    {   // (what was heard before the pause says nothing about now; the blocks already made go on under a new number)
        std::lock_guard<std::mutex> l(m); stopped = false; epoch++; for (uint64_t i = std::max(taken.load(), dead.load()); i < made; i++) ring[i % ring.size()].epoch = epoch; now = 0; waiting = false; paused_ = false; }
    if (startOutput()) return true;
    std::lock_guard<std::mutex> l(m); paused_ = true; stopped = true; return false;
}
void Player::jump(int64_t us) { epoch++; dead = made.load(); restart = true; soft = false; nextUs = shown = us; go.notify_all(); }
void Player::refresh() {
    std::lock_guard<std::mutex> l(m); const uint64_t stay = (uint64_t)std::ceil(0.5 * rate / N), from = std::max(taken.load(), dead.load()), n = made;
    if (closed || n <= from + stay + 1) return;
    const Block &x = ring[(from + stay) % ring.size()], &e = ring[(from + stay - 1) % ring.size()]; oldL.assign(x.l, x.l + N); oldR.assign(x.r, x.r + N);
    nextUs = e.us + (int64_t)std::llround(N * 1e6 / rate * e.speed); made = from + stay; restart = soft = true; go.notify_all();     // (the output is far from what is taken back)
}
void Player::seek(int64_t us) { std::lock_guard<std::mutex> l(m); jump(std::max(startUs(), std::min(us, endUs()))); }
void Player::setSpeed(double s) { const int64_t t = time(); std::lock_guard<std::mutex> l(m); if (s == speed) return; speed = s; jump(t); }

int64_t Player::time() {
    std::lock_guard<std::mutex> l(m); if (paused_) return shown;
    const double t = seconds(); const uint32_t e = epoch; const uint64_t n = heards.load(std::memory_order_acquire);
    for (uint64_t i = n; i-- > 0 && n - i < 100; ) {
        const Heard &h = heard[i % 128]; const double a = h.at, sp = h.speed; const int64_t us = h.us; if (h.epoch != e) break;
        if (heards.load(std::memory_order_acquire) - i >= 127) break;       // (written over meanwhile)
        if (a > t) continue;
        const int64_t v = us + (int64_t)((t - a) * 1e6 * sp); return shown = v > shown || shown - v > 100000 ? v : shown;       // (never a little back)
    }
    return shown;
}

// ------------------------------------------------------------------ the sound output's side: no locks, no waiting

void Player::say(double at, int64_t us, double sp, uint32_t e) {
    const uint64_t n = heards.load(std::memory_order_relaxed); Heard &h = heard[n % 128]; h.at = at; h.us = us; h.speed = sp; h.epoch = e; heards.store(n + 1, std::memory_order_release);
}
void Player::pull(float *l, float *r, int frames, double when) {
    for (int done = 0; done < frames; ) {
        uint64_t k = taken.load(std::memory_order_relaxed); const uint64_t d = dead; const uint32_t e = epoch;
        if (k < d) {        // (a jump: the rest of what was made for before it is dropped, after a short fade)
            const int n = std::min(frames - done, inBlock > 0 ? std::min(64, N - inBlock) : 0);
            if (n > 0 && now != 0) { const Block &b = ring[k % ring.size()]; const float step = now / n; for (int i = 0; i < n; i++) { now -= step; l[done + i] = b.l[inBlock + i] * now; r[done + i] = b.r[inBlock + i] * now; } done += n; }
            now = 0; inBlock = 0; taken.store(d, std::memory_order_release); continue;
        }
        if (k >= made.load(std::memory_order_acquire)) {
            if (!waiting) { waiting = true; if (heards > 0) { const Heard &h = heard[(heards - 1) % 128]; if (h.epoch == e) { gaps_++; const double at = when + (double)done / rate; say(at, h.us + (int64_t)((at - h.at) * 1e6 * h.speed), 0, e); } } }
            memset(l + done, 0, (frames - done) * sizeof(float)); memset(r + done, 0, (frames - done) * sizeof(float)); now = 0; return;
        }
        const Block &b = ring[k % ring.size()];
        say(when + (double)done / rate, b.us + (int64_t)(inBlock * 1e6 / rate * b.speed), b.speed, b.epoch); waiting = false;
        const int n = std::min(frames - done, N - inBlock); const float step = std::max(-1.f / 256, std::min(1.f / 256, (gain - now) / n)); const float to = gain;
        for (int i = 0; i < n; i++) { now += step; if ((step > 0 && now > to) || (step < 0 && now < to)) now = to; l[done + i] = b.l[inBlock + i] * now; r[done + i] = b.r[inBlock + i] * now; }
        done += n; inBlock += n; if (inBlock == N) { inBlock = 0; taken.store(k + 1, std::memory_order_release); }
    }
}

// ------------------------------------------------------------------ making the sound

void Player::make() {
    Events ev(song); std::vector<int> last(16 * 128, -1); std::vector<float> l(N), r(N); int64_t us = 0, to0 = 0; double frac = 0, sp = 1; int lead = 0; std::vector<float> fl, fr;       // (lead: blocks made only for the notes that sound on from before)
    while (true) {
        bool fresh = false;
        {
            std::unique_lock<std::mutex> k(m);
            while (true) {
                if (closed) return;
                if (stopped && taken < dead) { taken = dead.load(); inBlock = 0; }      // (nobody else is at the ring)
                if (made - taken < ring.size() && (restart || us <= endUs() + 4000000)) break;
                go.wait_for(k, std::chrono::milliseconds(stopped ? 500 : 5));
            }
            if (restart) {
                restart = false; fresh = true; us = nextUs; frac = 0; sp = speed; lead = 0; fl.clear();
                if (soft) { soft = false; to0 = us; lead = (int)(std::min(3.0, 0.25 / std::max(0.02, synth.load())) * rate / N); us = std::max(startUs(), us - (int64_t)(lead * N * 1e6 / rate * sp)); fl.swap(oldL); fr.swap(oldR); }
            }
        }
        at.clear(); msg.clear();
        if (fresh) { ev.seek(us); chase(ev); std::fill(last.begin(), last.end(), -1); }
        ease();
        const double len = N * 1e6 / rate * sp; const int64_t to = lead == 1 ? to0 : us + (int64_t)(len + frac); const int unit = song->unit;
        const int cut = std::max(minVelocity.load(), (int)((degraded - 0.5) * 60)); const bool col = collapse || degraded > 0.3;       // (voices go first, notes only when that is not enough)
        for (; ev.more(); ev.next()) {
            const int64_t t = ev.time * (int64_t)unit; if (t >= to) break;
            const int x = (int)ev.msg;
            if ((x & 0xF0) == 0x90 && (x >> 16) > 0) {
                if ((x >> 16) < cut) continue;
                const int k = (x & 15) << 7 | (x >> 8 & 127); if (col && last[k] == ev.time) continue;      // (stacked: one voice for the same key and channel at the same moment)
                last[k] = ev.time;
            }
            add((int)std::max(0.0, std::min(N - 1.0, (t - us) * 1e-6 * rate / sp)), x);
        }
        synth.render(at.data(), msg.data(), (int)at.size(), l.data(), r.data(), N);
        if (lead > 0) { lead--; frac = lead == 0 ? 0 : us + len + frac - to; us = to; continue; }
        if (!fl.empty()) { for (int i = 0; i < N; i++) { const float w = (i + 1.f) / N; l[i] = fl[i] + (l[i] - fl[i]) * w; r[i] = fr[i] + (r[i] - fr[i]) * w; } fl.clear(); }
        {
            std::lock_guard<std::mutex> k(m); if (closed) return;
            if (!restart) {
                Block &b = ring[made % ring.size()]; memcpy(b.l, l.data(), sizeof b.l); memcpy(b.r, r.data(), sizeof b.r); b.us = us; b.speed = sp; b.epoch = epoch; made.store(made + 1, std::memory_order_release);
            }
        }
        frac = us + len + frac - to; us = to;
    }
}
/// The synth as the song has set it by here: every channel's last program, bend, pressure and controllers.
void Player::chase(Events &e) {
    synth.silence(); for (int c = 0; c < 16; c++) add(0, 0xB0 | c | 120 << 8);
    add(0, Synth::RESET_GM);
    for (int c = 0; c < 16; c++) {
        const int32_t *v = &e.set[c * 131]; for (int x : { 101, 100, 6, 38 }) if (v[x] >= 0) add(0, v[x]);        // (RPNs: bend range as last set needs its parameter number first)
        for (int x = 0; x < 131; x++) if (v[x] >= 0 && (x >= 128 || (x < 120 && x != 101 && x != 100 && x != 6 && x != 38))) add(0, v[x]);
    }
}
/// Lighter when the ring runs low: fewer voices first, then without the quietest notes. Back slowly, or it would pump.
void Player::ease() {
    double want = 0; const double d = degraded; const int cpu = maxCpu;
    if (degradeOn && !paused_) { const double have = bufferedSecs(), low = std::min(1.5, ringSecs() * 0.5); if (have < low && synth.load() > 0.6) want = 1 - have / low; }
    if (cpu > 0 && synth.load() * 100 > cpu) want = std::max(want, std::min(1.0, (synth.load() * 100 / cpu - 1) * 0.5 + d));
    double x = want > d ? std::min(want, d + 0.03) : std::max(want, d - 0.001); degraded = x = x < 0.005 ? 0 : x; synth.degrade(1 - x * 0.85);
}
