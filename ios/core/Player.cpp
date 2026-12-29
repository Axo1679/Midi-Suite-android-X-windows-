#include "Player.h"
#include <sys/mman.h>
#include <sys/statvfs.h>
#include <fcntl.h>
#include <unistd.h>

Player::Ring::Ring(double ahead, int rate, int64_t us, const std::string &all) {
    n = (size_t)std::max(4.0, std::min(all.empty() ? ahead : 60.0, 60.0) * rate / N);
    if (!all.empty()) {
        const size_t many = (size_t)(us * 1e-6 * rate / N) + 4; const uint64_t bytes = (uint64_t)many * sizeof(Block); struct statvfs s;
        const int f = statvfs(all.substr(0, all.rfind('/') + 1).c_str(), &s) == 0 && (uint64_t)s.f_bavail * s.f_frsize > bytes + (200u << 20) ? open(all.c_str(), O_RDWR | O_CREAT | O_TRUNC, 0600) : -1;
        if (f >= 0) { unlink(all.c_str()); if (ftruncate(f, (off_t)bytes) == 0) { void *a = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, f, 0); if (a != MAP_FAILED) { close(f); p = (Block *)a; n = many; file = true; return; } } close(f); }
    }
    void *a = mmap(nullptr, n * sizeof(Block), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0); if (a == MAP_FAILED) throw std::bad_alloc(); p = (Block *)a;
}
Player::Ring::~Ring() { munmap(p, n * sizeof(Block)); }

Player::Player(std::shared_ptr<Song> s, const SynthSettings &set, std::shared_ptr<FontList> f, double ahead, const std::string &all) : arts(s), song(s), synth(set, f), rate(set.rate),
    ring(ahead, set.rate, s->totalUs - s->firstNoteUs + 7500000, all), heads(ring.size()), whole(ring.file), nextUs(startUs()), shown(startUs()) {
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
        std::lock_guard<std::mutex> l(m); stopped = false; epoch++; for (uint64_t i = std::max(taken.load(), dead.load()); i < made; i++) headAt(i).epoch = epoch; now = 0; waiting = false; paused_ = false; }
    if (startOutput()) return true;
    std::lock_guard<std::mutex> l(m); paused_ = true; stopped = true; return false;
}
void Player::jump(int64_t us) { epoch++; base = dead = made.load(); finished = false; upTo = us; restart = true; soft = false; nextUs = shown = us; go.notify_all(); }
void Player::refresh() {
    std::lock_guard<std::mutex> l(m); const uint64_t stay = (uint64_t)std::ceil(0.5 * rate / N), from = std::max(taken.load(), dead.load()), n = made;
    if (closed || n <= from + stay + 1) return;
    const Block &x = ring[(from + stay) % ring.size()]; const Head &e = headAt(from + stay - 1); base = from; finished = false; oldL.assign(x.l, x.l + N); oldR.assign(x.r, x.r + N);
    nextUs = e.us + (int64_t)std::llround(N * 1e6 / rate * e.speed); made = from + stay; restart = soft = true; go.notify_all();     // (the output is far from what is taken back)
}
/// The block that us is in, where its sound is still there.
uint64_t Player::find(int64_t us) {
    if (!whole || restart) return UINT64_MAX;
    const uint64_t n = made; uint64_t a = std::max(base, n > ring.size() ? n - ring.size() : 0), b = n; if (a >= b) return UINT64_MAX; b--;
    if (us < headAt(a).us || us > headAt(b).us + (int64_t)(N * 1e6 / rate * headAt(b).speed)) return UINT64_MAX;
    while (a < b) { const uint64_t c = (a + b + 1) / 2; if (headAt(c).us <= us) a = c; else b = c - 1; } return a;
}
void Player::seek(int64_t us) {
    us = std::max(startUs(), std::min(us, endUs())); uint64_t k; { std::lock_guard<std::mutex> l(m); k = find(us); if (k == UINT64_MAX) { jump(us); return; } }
    const bool on = !paused_; if (on) setPaused(true);        // (the output must not be at the ring now)
    { std::lock_guard<std::mutex> l(m); k = find(us); if (k == UINT64_MAX) jump(us); else { epoch++; dead = taken = k; inBlock = 0; now = lastL = lastR = 0; shown = us; go.notify_all(); } }
    if (on) setPaused(false);
}
void Player::setSpeed(double s) { const int64_t t = time(); std::lock_guard<std::mutex> l(m); if (s == speed) return; speed = s; jump(t); }

int64_t Player::time() {
    std::lock_guard<std::mutex> l(m); if (paused_) return shown;
    if (whole) { const uint64_t k = taken, n = std::min(made.load(), k + 200); if (warmed < k || warmed > n) warmed = k; for (volatile float x = 0; warmed < n; warmed++) { x = ring[warmed % ring.size()].l[0]; x = ring[warmed % ring.size()].r[N - 1]; (void)x; } }       // (read from the file before the output needs it)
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
            // (nothing was made in time: a short fade, then silence. The song goes on meanwhile, and the synth takes it up where it is by then)
            if (heards > 0) { const Heard &h = heard[(heards - 1) % 128]; if (h.epoch == e) { if (!waiting) { gaps_++; waiting = true; } late = h.us + (int64_t)((when + (double)frames / rate - h.at) * 1e6 * h.speed); lateOf = e; } }
            float a = lastL, b = lastR; for (int i = done; i < frames; i++) { l[i] = a; r[i] = b; a *= 0.97f; b *= 0.97f; if (std::fabs(a) + std::fabs(b) < 1e-6f) a = b = 0; } lastL = a; lastR = b; now = 0; return;
        }
        const Block &b = ring[k % ring.size()]; const Head &hd = headAt(k);
        if (waiting && inBlock == 0) {
            const Heard &h = heard[(heards - 1) % 128];
            if (h.epoch == e && hd.epoch == e) {
                const double off = hd.us - (h.us + (when + (double)done / rate - h.at) * 1e6 * h.speed), len = N * 1e6 / rate * hd.speed;        // (how long until it is due, in the song's time)
                if (off < -len / 2) { taken.store(k + 1, std::memory_order_release); continue; }       // (too late)
                if (off > len / 2) { const int n = std::min(frames - done, std::max(1, (int)(off / hd.speed * 1e-6 * rate))); for (int i = 0; i < n; i++) { l[done + i] = lastL; r[done + i] = lastR; lastL *= 0.97f; lastR *= 0.97f; } done += n; continue; }
            }
        }
        say(when + (double)done / rate, hd.us + (int64_t)(inBlock * 1e6 / rate * hd.speed), hd.speed, hd.epoch); waiting = false;
        const int n = std::min(frames - done, N - inBlock); const float step = std::max(-1.f / 256, std::min(1.f / 256, (gain - now) / n)); const float to = gain;
        for (int i = 0; i < n; i++) { now += step; if ((step > 0 && now > to) || (step < 0 && now < to)) now = to; l[done + i] = b.l[inBlock + i] * now; r[done + i] = b.r[inBlock + i] * now; }
        lastL = l[done + n - 1]; lastR = r[done + n - 1]; done += n; inBlock += n; if (inBlock == N) { inBlock = 0; taken.store(k + 1, std::memory_order_release); }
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
                if (!restart && us > endUs() + 4000000) finished = true;
                go.wait_for(k, std::chrono::milliseconds(stopped ? 500 : 5));
            }
            if (restart) {
                restart = false; fresh = true; us = nextUs; frac = 0; sp = speed; lead = 0; fl.clear();
                if (soft) { soft = false; to0 = us; lead = (int)(std::min(3.0, 0.25 / std::max(0.02, synth.load())) * rate / N); us = std::max(startUs(), us - (int64_t)(lead * N * 1e6 / rate * sp)); fl.swap(oldL); fr.swap(oldR); }
            }
        }
        at.clear(); msg.clear();
        if (fresh) { ev.seek(us); chase(ev); std::fill(last.begin(), last.end(), -1); arts.reset(); behind = 0; }
        const int unit = song->unit; const int64_t due = lateOf == epoch ? late.load() : INT64_MIN;
        if (!fresh && lead == 0 && due > us) {      // (behind: over what should have been heard already, but for what the notes' ends and the controllers in it change; with some time in hand)
            behind = std::min(behind + 1, 8); us = due + (int64_t)((0.02 + 0.03 * behind) * 1e6 * sp); frac = 0; degraded = std::max(degraded.load(), std::min(1.0, 0.25 * behind));
            for (; ev.more(); ev.next()) { const int64_t t = ev.time * (int64_t)unit; if (t >= us) break; const int x = (int)ev.msg; if ((x & 0xF0) == 0x90 && (x >> 16) > 0) continue; if (arts.takes(ev.track, ev.msg, t / 1000)) add(0, x); if (at.size() >= 1u << 18) { at.clear(); msg.clear(); ev.seek(us); chase(ev); std::fill(last.begin(), last.end(), -1); break; } }       // (very many: as after a jump)
        } else if (behind > 0 && bufferedSecs() > 0.3) behind = 0;
        ease(); const bool every = synth.every = arts.how == Arts::OFF;
        const double len = N * 1e6 / rate * sp; const int64_t to = lead == 1 ? to0 : us + (int64_t)(len + frac);
        const int cut = every ? minVelocity.load() : std::max(minVelocity.load(), (int)((degraded - 0.5) * 60)); const bool col = collapse || (degraded > 0.3 && !every);       // (voices go first, notes only when that is not enough, and never where nothing is to be left out)
        for (; ev.more(); ev.next()) {
            const int64_t t = ev.time * (int64_t)unit; if (t >= to) break;
            const int x = (int)ev.msg;
            if ((x & 0xF0) == 0x90 && (x >> 16) > 0) {
                if ((x >> 16) < cut) continue;
                const int k = (x & 15) << 7 | (x >> 8 & 127); if (col && last[k] == ev.time) continue;      // (stacked: one voice for the same key and channel at the same moment)
                last[k] = ev.time;
            }
            if (!arts.takes(ev.track, ev.msg, t / 1000)) continue;
            add((int)std::max(0.0, std::min(N - 1.0, (t - us) * 1e-6 * rate / sp)), x);
        }
        if (at.size() >= 1u << 21) for (size_t i = 0, a = at.size() - 16; i < 16; i++) { at[a + i] = N - 1; msg[a + i] = (int)(0xB0 | i | 123 << 8); }       // (the ends of notes may be among what was left out)
        synth.render(at.data(), msg.data(), (int)at.size(), l.data(), r.data(), N); if (at.capacity() > 1u << 17 && at.size() < 1u << 14) { std::vector<int>().swap(at); std::vector<int>().swap(msg); }
        if (lead > 0) { lead--; frac = lead == 0 ? 0 : us + len + frac - to; us = to; continue; }
        if (!fl.empty()) { for (int i = 0; i < N; i++) { const float w = (i + 1.f) / N; l[i] = fl[i] + (l[i] - fl[i]) * w; r[i] = fr[i] + (r[i] - fr[i]) * w; } fl.clear(); }
        {
            std::lock_guard<std::mutex> k(m); if (closed) return;
            if (!restart) {
                Block &b = ring[made % ring.size()]; memcpy(b.l, l.data(), sizeof b.l); memcpy(b.r, r.data(), sizeof b.r); headAt(made) = { us, sp, epoch }; upTo = us; made.store(made + 1, std::memory_order_release);
            }
        }
        frac = us + len + frac - to; us = to;
        // (with plenty in hand it takes turns with the picture and all else)
        if (!whole && !paused_ && synth.load() < 0.5 && bufferedSecs() > 8) std::this_thread::sleep_for(std::chrono::microseconds((int)(synth.load() * N * 1e6 / rate)));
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
/// All of it is played as long as the sound is made in time or there is enough in hand, as in a video. Lighter only when it is about to run out: fewer voices first, then without the quietest notes. Back slowly, or it would pump.
void Player::ease() {
    double want = 0; const double d = degraded; const int cpu = maxCpu;
    if (degradeOn && !paused_) { const double have = bufferedSecs(), low = std::min(3.0, ringSecs() * 0.5); if (have < low && synth.load() > 0.92) want = 1 - have / low; }
    if (cpu > 0 && synth.load() * 100 > cpu) want = std::max(want, std::min(1.0, (synth.load() * 100 / cpu - 1) * 0.5 + d));
    double x = want > d ? std::min(want, d + 0.03) : std::max(want, d - (bufferedSecs() > 3 ? 0.005 : 0.001)); degraded = x = x < 0.005 ? 0 : x; 
    // (and no more voices than it can make in time, by what the present ones take)
    if ((degradeOn || behind > 0) && !paused_) {
        const double have = bufferedSecs(), low = std::min(3.0, ringSecs() * 0.5), load = synth.load();
        if (rest > 0) rest--; else if (have < low && load > 0.95) { rest = 12; fit = std::max(0.002, std::min(fit, (double)synth.voices() / std::max(1, synth.settings().voices) / load * (have < low / 3 ? 0.6 : 0.85))); }      // (its effect on the load takes a moment)
        else if (load < 0.75 || have > low * 3) fit = std::min(1.0, fit * 1.003 + 0.0002);
    } else fit = 1;
    lighter = fit < 0.995 ? 1 - fit : 0; synth.degrade(std::min(fit, 1 - x * 0.85));
}
