#include "Synth.h"
#include "Kernel.h"
#include <cfloat>

// ------------------------------------------------------------------ unit conversions and interpolation kernels

namespace {
struct Tables {
    float CONCAVE[128], CONVEX[128], CB[1441], CENT[1200]; std::vector<float> SINC[65]; std::mutex m; std::atomic<bool> have[65];
    Tables() {
        for (auto &h : have) h = false;
        for (int i = 0; i < 128; i++) { const double x = i == 127 ? 1 : std::min(1.0, -20.0 / 96 * 2 * std::log10((127 - i) / 127.0)); CONCAVE[i] = (float)x; CONVEX[127 - i] = (float)(1 - x); }
        for (int i = 0; i < 1441; i++) CB[i] = (float)std::pow(10, -i / 200.0);
        for (int i = 0; i < 1200; i++) CENT[i] = (float)std::pow(2, i / 1200.0);
    }
    static double i0(double x) { double s = 1, t = 1; for (int k = 1; k < 40; k++) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; }
    /// 257 rows of n taps, Kaiser windowed, each summing to 1.
    const float *sinc(int n) {
        if (have[n].load(std::memory_order_acquire)) return SINC[n].data();
        std::lock_guard<std::mutex> l(m); if (have[n]) return SINC[n].data();
        std::vector<float> t(257 * n); const double beta = n == 8 ? 6 : 8, b0 = i0(beta); std::vector<double> w(n);
        for (int p = 0; p <= 256; p++) {
            double sum = 0;
            for (int k = 0; k < n; k++) {
                const double d = (double)p / 256 - (k - n / 2 + 1), r = d / (n / 2), win = std::fabs(r) >= 1 ? 0 : i0(beta * std::sqrt(1 - r * r)) / b0;
                sum += w[k] = (std::fabs(d) < 1e-9 ? 1 : std::sin(M_PI * d) / (M_PI * d)) * win;
            }
            for (int k = 0; k < n; k++) t[p * n + k] = (float)(w[k] / sum);
        }
        SINC[n] = std::move(t); have[n].store(true, std::memory_order_release); return SINC[n].data();
    }
} T;
/// Centibels of attenuation to a gain.
inline float gain(float cb) {
    if (cb <= 0) return cb < -1 ? (float)std::pow(10.0, (double)(-cb / 200)) : 1;
    if (cb >= 1440) return 0;
    const int i = (int)cb; const float f = cb - i; return T.CB[i] + (T.CB[i + 1] - T.CB[i]) * f;
}
/// 2^(cents/1200)
inline float ratio(float cents) {
    const int c = (int)std::floor((double)std::max(-1e8f, std::min(1e8f, cents))), o = c >= 0 ? c / 1200 : -((1199 - c) / 1200), r = c - o * 1200;
    const float a = T.CENT[r], b = r == 1199 ? 2 : T.CENT[r + 1], v = a + (b - a) * (cents - c);
    return o >= -30 && o <= 30 ? v * (o >= 0 ? (float)(1 << o) : 1.f / (1 << -o)) : o < 0 ? 0 : 1e9f;
}
inline float seconds(float tc) { return tc <= -12000 ? 0 : ratio(tc); }
inline float clip(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
inline float triangle(float p) { return p < 0.25f ? 4 * p : p < 0.75f ? 2 - 4 * p : 4 * p - 4; }
const int BLOCK = 64;
const int64_t NEVER = INT64_MAX;

struct Channel {
    int cc[128], keyPressure[128], program = 0, bank = 0, lsb = 0, bend = 8192, pressure = 0, changes = 0, rpnM = 127, rpnL = 127, dataM = 0, dataL = 0;
    float bendRange = 2, tune = 0, fine = 0, coarse = 0; bool drum = false, stale = true, kit = false; int index = 0; FontList::Hit hit;
    void reset(bool all) {
        changes++; memset(keyPressure, 0, sizeof keyPressure);
        cc[1] = 0; cc[11] = 127; cc[64] = cc[65] = cc[66] = cc[67] = 0; bend = 8192; pressure = 0; rpnM = rpnL = 127;
        if (!all) return;
        memset(cc, 0, sizeof cc); cc[7] = 100; cc[10] = 64; cc[11] = 127; cc[91] = 40; for (int i = 70; i < 80; i++) cc[i] = 64;
        program = bank = lsb = 0; bendRange = 2; tune = fine = coarse = 0; drum = index == 9; stale = true;
    }
};

// ------------------------------------------------------------------ one sounding sample

struct Voice {
    enum { DELAY, ATTACK, HOLD, DECAY, SUSTAIN, RELEASE, DONE };
    const SoundBank::Region *region = nullptr; Channel *ch = nullptr; int key, note, vel, exclusive; Voice *before, *after_; int64_t serial;      // (before, after_: of the same channel and key)
    bool held, sustained, killed; int64_t offAt = NEVER; int delay = 0; float level; int modGen;
    Audio16 audio; int64_t frames, pos, loopStart, loopEnd, end; bool looping, loopUntilRelease; float g[GENS], basePitch, bendMod, gl, gr, rev, cho; bool first;
    int vs, ms; float vt, mt, vAtt, mVal, vRel, mRel, killGain, modPhase, vibPhase, time, z1, z2; int shift;       // (shift: by how many keys it was begun higher than its note)
    float modDelay, modRate, vibDelay, vibRate, fixedGain, tDelay, tAttack, tHold, tDecay, tRelease, sDelay, sAttack, sHold, sDecay, sRelease; double res, drop;     // (from the generators, by modulate)
    float wasCents, wasPan, panL, panR, wasFc, wasQ, b0, b1, a1, a2; int64_t wasInc; bool filterOn;

    bool start(SoundBank &bank, const SoundBank::Region &r, Channel &c, int k, int play, int v, const SynthSettings &set) {
        audio = bank.audio(*r.sample); if (!audio.d) return false;
        const SoundBank::Sample &s = *r.sample; region = &r; ch = &c; note = k;
        key = r.gen[KEYNUM] >= 0 && r.gen[KEYNUM] < 128 ? r.gen[KEYNUM] : play; shift = play - k; vel = r.gen[VELOCITY] >= 0 && r.gen[VELOCITY] < 128 ? r.gen[VELOCITY] : v; exclusive = r.gen[EXCLUSIVE];
        const int64_t n = frames = s.frames; auto in = [n](int64_t x) { return x < 0 ? 0 : x > n ? n : x; };
        const int64_t a = in(r.gen[START] + 32768LL * r.gen[START_COARSE]), e = in(n + r.gen[END] + 32768LL * r.gen[END_COARSE]);
        const int64_t ls = in(s.loopStart + r.gen[LOOP_START] + 32768LL * r.gen[LOOP_START_COARSE]), le = in(s.loopEnd + r.gen[LOOP_END] + 32768LL * r.gen[LOOP_END_COARSE]);
        const int mode = r.gen[MODES] & 3; looping = (mode == 1 || mode == 3) && le - ls > 1; loopUntilRelease = mode == 3;
        pos = a << 32; end = e << 32; loopStart = ls << 32; loopEnd = le << 32;
        const int root = r.gen[ROOT_KEY] >= 0 && r.gen[ROOT_KEY] < 128 ? r.gen[ROOT_KEY] : s.pitch < 128 ? s.pitch : 60;
        basePitch = (key - root) * r.gen[SCALE_TUNE] + s.correction + (float)(1200 * std::log(std::max<int64_t>(1, s.rate) / (double)set.rate) / std::log(2.0));
        vs = ms = DELAY; vt = mt = time = modPhase = vibPhase = 0; vAtt = 0; mVal = 0; killed = false; killGain = 1; held = true; sustained = false; offAt = NEVER;
        z1 = z2 = 0; filterOn = false; wasCents = wasPan = wasFc = wasQ = NAN; b0 = b1 = a1 = a2 = 0; first = true; level = 1; modulate(set); return true;
    }
    float source(int src) const {
        if (src == 0) return 1;
        const int i = src & 127; int v;
        if (src & 0x80) v = ch->cc[i];
        else switch (i) {
            case 0: return 1;
            case 2: v = vel; break;
            case 3: v = key; break;
            case 10: v = ch->keyPressure[key & 127]; break;
            case 13: v = ch->pressure; break;
            case 14: v = ch->bend >> 7; break;
            case 16: v = std::min(127, (int)ch->bendRange); break;
            default: return 0;
        }
        const bool neg = src & 0x100, bi = src & 0x200; const int type = src >> 10;
        if (neg) v = 127 - v;
        if (!bi) return type == 0 ? v / 128.f : type == 1 ? T.CONCAVE[v] : type == 2 ? T.CONVEX[v] : v >= 64 ? 1 : 0;
        if (type == 0) return neg ? (v - 63) / 64.f : (v - 64) / 64.f;
        const int m = v - 64; if (type == 3) return m >= 0 ? 1 : -1;
        const float *t = type == 1 ? T.CONCAVE : T.CONVEX; return m >= 0 ? t[std::min(127, m * 2)] : -t[std::min(127, -m * 2)];
    }
    /// The generators with every modulator at its present value.
    void modulate(const SynthSettings &set) {
        for (int i = 0; i < GENS; i++) g[i] = (float)region->gen[i];
        bendMod = 0;
        for (const Mod &m : region->mods) {
            float v = source(m.src); if (v == 0) continue;
            if (m.amtSrc != 0) v *= source(m.amtSrc);
            v *= m.amount; if (m.trans == 2) v = std::fabs(v);
            if (m.dest == 0x3B) bendMod += v; else g[m.dest] += v;
        }
        if (!set.noGenLimits) {
            g[FC] = clip(g[FC], 1500, 13500); g[Q] = clip(g[Q], 0, 960); g[REVERB] = clip(g[REVERB], 0, 1000); g[CHORUS] = clip(g[CHORUS], 0, 1000);
            g[VIBLFO_FREQ] = clip(g[VIBLFO_FREQ], -16000, 4500); g[MODLFO_FREQ] = clip(g[MODLFO_FREQ], -16000, 4500);
        }
        g[PAN] = clip(g[PAN], -500, 500); g[ATTENUATION] = clip(g[ATTENUATION], 0, 1440); modGen = ch->changes;
        // (what the generators come to, worked out once for as long as they stay)
        fixedGain = gain(g[ATTENUATION]); tDelay = seconds(g[VE_DELAY]); tAttack = seconds(g[VE_ATTACK]); tHold = seconds(g[VE_HOLD] + (60 - key) * g[KEY_VE_HOLD]); tDecay = seconds(g[VE_DECAY] + (60 - key) * g[KEY_VE_DECAY]); tRelease = std::max(0.001f, seconds(g[VE_RELEASE]));
        if (g[MODLFO_PITCH] != 0 || g[MODLFO_FC] != 0 || g[MODLFO_VOL] != 0) { modDelay = seconds(g[MODLFO_DELAY]); modRate = 8.176f * ratio(g[MODLFO_FREQ]); }
        if (g[VIBLFO_PITCH] != 0) { vibDelay = seconds(g[VIBLFO_DELAY]); vibRate = 8.176f * ratio(g[VIBLFO_FREQ]); }
        if (g[MODENV_PITCH] != 0 || g[MODENV_FC] != 0) { sDelay = seconds(g[ME_DELAY]); sAttack = seconds(g[ME_ATTACK]); sHold = seconds(g[ME_HOLD] + (60 - key) * g[KEY_ME_HOLD]); sDecay = seconds(g[ME_DECAY] + (60 - key) * g[KEY_ME_DECAY]); sRelease = seconds(g[ME_RELEASE]); }
    }
    void release() {
        held = sustained = false; if (vs >= RELEASE) return;
        if (vs == ATTACK || vs == DELAY) { const float a = vs == DELAY ? 0 : vAtt; vAtt = a <= 0.0001f ? 1000 : (float)(-200 * std::log10((double)a)); }     // (from the attack's gain to the decibels it is at)
        vRel = vAtt; vs = RELEASE; vt = 0; mRel = mVal; ms = RELEASE; mt = 0; if (loopUntilRelease) looping = false;
    }
    void kill(bool now) { killed = true; if (now) killGain = 0; }
    /// Gone in one block, but down to nothing over it: cut off at once, it would pop.
    void hurry() { killed = true; killGain = first ? 0 : std::min(killGain, 1e-6f); }
    bool releasing() const { return vs >= RELEASE; }

    /// The volume envelope's gain after dt more seconds.
    float volume(float dt, const SynthSettings &set) {
        vt += dt;
        while (true) switch (vs) {
            case DELAY: { const float d = tDelay; if (vt < d) return 0; vt -= d; vs = ATTACK; break; }
            case ATTACK: { const float d = tAttack; if (vt < d) return vAtt = vt / d; vt -= d; vs = HOLD; vAtt = 0; break; }
            case HOLD: { const float d = tHold; if (vt < d) { vAtt = 0; return 1; } vt -= d; vs = DECAY; break; }
            case DECAY: {
                const float d = tDecay, sus = clip(g[VE_SUSTAIN], 0, 1440);
                if (set.linDecVol) {
                    const float gs = gain(sus), t = d * std::min(1.f, sus / 1000);
                    if (vt < t) { const float a = 1 + (gs - 1) * vt / t; vAtt = (float)(-200 * std::log10(std::max(1e-7, (double)a))); return a; }
                } else if (d > 0 && (vAtt = 1000 * vt / d) < sus) return gain(vAtt);
                vAtt = sus; vs = SUSTAIN; break;
            }
            case SUSTAIN: vAtt = clip(g[VE_SUSTAIN], 0, 1440); if (vAtt >= 1000) { vs = DONE; return 0; } return gain(vAtt);
            case RELEASE: {
                const float d = tRelease;
                if (set.linDecVol) { const float t = d * std::max(0.01f, 1 - vRel / 1000); if (vt < t) return gain(vRel) * (1 - vt / t); vs = DONE; return 0; }
                vAtt = vRel + 1000 * vt / d; if (vAtt >= 1000) { vs = DONE; return 0; } return gain(vAtt);
            }
            default: return 0;
        }
    }
    float modulation(float dt, const SynthSettings &set) {
        mt += dt;
        while (true) switch (ms) {
            case DELAY: { const float d = sDelay; if (mt < d) return mVal = 0; mt -= d; ms = ATTACK; break; }
            case ATTACK: { const float d = sAttack; if (mt < d) { const float x = mt / d; return mVal = set.linAttMod ? x : T.CONVEX[(int)(x * 127)]; } mt -= d; ms = HOLD; break; }
            case HOLD: { const float d = sHold; if (mt < d) return mVal = 1; mt -= d; ms = DECAY; break; }
            case DECAY: { const float d = sDecay, s = 1 - clip(g[ME_SUSTAIN], 0, 1000) / 1000; if (d > 0 && (mVal = 1 - mt / d) > s) return mVal; ms = SUSTAIN; break; }
            case SUSTAIN: return mVal = 1 - clip(g[ME_SUSTAIN], 0, 1000) / 1000;
            default: { const float d = sRelease; return mVal = d > 0 ? std::max(0.f, mRel - mt / d) : 0; }
        }
    }
    /// Sets the next BLOCK frames up for the kernel. False once the voice has ended.
    bool prepare(KVoice &k, const SynthSettings &set) {
        const float dt = (float)(BLOCK - delay) / set.rate;
        if (modGen != ch->changes) modulate(set);
        float modLfo = 0, vibLfo = 0; time += dt;
        if ((g[MODLFO_PITCH] != 0 || g[MODLFO_FC] != 0 || g[MODLFO_VOL] != 0) && time > modDelay) { modPhase += dt * modRate; modPhase -= (int)modPhase; modLfo = triangle(modPhase); }
        if (g[VIBLFO_PITCH] != 0 && time > vibDelay) { vibPhase += dt * vibRate; vibPhase -= (int)vibPhase; vibLfo = triangle(vibPhase); }
        const float me = g[MODENV_PITCH] != 0 || g[MODENV_FC] != 0 ? modulation(dt, set) : 0, env = volume(dt, set);
        const float cents = basePitch + g[COARSE_TUNE] * 100 + g[FINE_TUNE] + ch->tune + (ch->bend - 8192) / 8192.f * ch->bendRange * 100 + bendMod
            + modLfo * g[MODLFO_PITCH] + vibLfo * g[VIBLFO_PITCH] + me * g[MODENV_PITCH] + (ch->kit ? 0 : (float)((set.transpose - shift) * 100 + set.cents));
        if (cents != wasCents) { wasCents = cents; wasInc = std::max<int64_t>(1, (int64_t)std::min(1125899906842624.0, ratio(cents) * 4294967296.0)); }
        float gn = env * (modLfo != 0 ? gain(g[ATTENUATION] - modLfo * g[MODLFO_VOL]) : fixedGain);
        if (killed) { if (killGain <= 0) return false; killGain = std::max(0.f, killGain - dt / 0.006f); gn *= killGain; }
        level = gn; float ngl, ngr;
        if (set.mono) ngl = ngr = gn * 0.7071f;
        else {
            if (g[PAN] != wasPan) { wasPan = g[PAN]; const double p = (wasPan + 500) / 1000 * (M_PI / 2); panL = (float)std::cos(p); panR = (float)std::sin(p); }
            ngl = gn * panL; ngr = gn * panR;
        }
        float nrev = set.effects ? gn * g[REVERB] / 1000 : 0, ncho = set.effects ? gn * g[CHORUS] / 1000 : 0;
        if (set.effects) { if (set.moreReverb > 0) nrev += gn * set.moreReverb; if (set.moreChorus > 0) ncho += gn * set.moreChorus; }
        if (first) { first = false; if (!set.rampIn) { gl = ngl; gr = ngr; rev = nrev; cho = ncho; } else gl = gr = rev = cho = 0; }
        const float fc = g[FC] + modLfo * g[MODLFO_FC] + me * g[MODENV_FC];
        if (fc < 13400 || g[Q] > 0 || filterOn) {
            filterOn = true;
            if (fc != wasFc || g[Q] != wasQ) {
                wasFc = fc; const float hz = std::min(8.176f * ratio(std::min(fc, 13500.f)), set.rate * 0.45f);
                if (g[Q] != wasQ) { wasQ = g[Q]; res = std::max(0.5, std::pow(10, (wasQ / 10 - 3.01) / 20)); drop = std::pow(10.0, (double)(-wasQ / 400)); }        // (the specification's: half the resonance's gain is taken off the whole)
                const double w = 2 * M_PI * std::max(20.f, hz) / set.rate, cs = std::cos(w), al = std::sin(w) / (2 * res), a0 = 1 + al;
                b1 = (float)((1 - cs) / a0 * drop); b0 = b1 / 2; a1 = (float)(-2 * cs / a0); a2 = (float)((1 - al) / a0);
            }
        }
        k.data = audio.d; k.frames = frames; k.pos = pos; k.inc = wasInc; k.end = end; k.loopStart = loopStart; k.loopEnd = loopEnd; k.looping = looping; k.from = delay; k.filter = filterOn; k.b0 = b0; k.b1 = b1; k.a1 = a1; k.a2 = a2; k.z1 = z1; k.z2 = z2;
        const float inv = 1.f / (BLOCK - delay); const int skip = delay - 1; delay = 0;
        k.dl = (ngl - gl) * inv; k.l = gl - k.dl * skip; k.dr = (ngr - gr) * inv; k.r = gr - k.dr * skip; k.dv = (nrev - rev) * inv; k.v = rev - k.dv * skip; k.dc = (ncho - cho) * inv; k.c = cho - k.dc * skip;
        gl = ngl; gr = ngr; rev = nrev; cho = ncho; return true;
    }
    /// Its place on the graphics chip, or -1: the processor makes its sound. at: its number there in this block.
    int slot = -1, at = -1, row, to; uint32_t base; bool fresh; int64_t batch;
    void place(Gpu::Part &gpu) { slot = gpu.take(region->sample, audio, frames); base = gpu.base; fresh = true; batch = 0; }
    /// Block b's line in the chip's table, from what the kernel would be given. Where the voice then is, is worked out here: nothing has to come back but the sound.
    void line(Gpu::Part &gpu, int b, const KVoice &k) {
        if (batch != gpu.batch) { batch = gpu.batch; row = gpu.row(); }
        uint32_t *t = &gpu.table[(size_t)(row * gpu.blocks + b) * VOICE_WORDS]; const uint32_t w[] = { 1u | (k.looping ? 2u : 0u) | (k.filter ? 4u : 0u) | (fresh ? 8u : 0u) | (uint32_t)k.from << 8, (uint32_t)slot, base, (uint32_t)frames,
            (uint32_t)(k.pos >> 32), (uint32_t)k.pos, (uint32_t)(k.inc >> 32), (uint32_t)k.inc, (uint32_t)(k.end >> 32), (uint32_t)(k.loopStart >> 32), (uint32_t)(k.loopEnd >> 32) };
        const float f[] = { k.b0, k.b1, k.a1, k.a2, k.l, k.dl, k.r, k.dr, k.v, k.dv, k.c, k.dc }; memcpy(t, w, sizeof w); memcpy(t + 11, f, sizeof f); fresh = false; at = -1;
        int n = k.from; int64_t p = k.pos;
        while (n < BLOCK) {
            const int64_t stop = k.looping ? k.loopEnd : k.end;
            if (p >= stop) { if (!k.looping) break; p = k.loopStart + (p - k.loopStart) % (k.loopEnd - k.loopStart); }
            const int m = (int)std::min<int64_t>(BLOCK - n, (stop - p + k.inc - 1) / k.inc); p += k.inc * m; n += m;
        }
        pos = p; to = n;
    }
    bool goes(int end) const { return end == BLOCK && vs != DONE && !(killed && killGain <= 0) && !(vs == RELEASE && level < 1e-5f); }
    /// After the kernel. False once the voice has ended.
    bool after(const std::vector<KVoice> &list) { if (at < 0) return goes(to); const KVoice &k = list[at]; pos = k.pos; z1 = k.z1; z2 = k.z2; return goes(k.to); }
};
}

// ------------------------------------------------------------------ one of the synth's parts: it plays the keys that fall to it

struct SynthPart {
    Channel ch[16]; std::vector<Voice *> active, pool; std::vector<std::unique_ptr<Voice>> all; Voice *byKey[16 * 128] = {}; int exclusives = 0; int sounding = 0, limit, mode = -1; int64_t serial = 0, clock = 0; const int index, of;
    std::shared_ptr<FontList> fonts; std::vector<std::shared_ptr<FontList>> older;      // (older: voices may still play from them)
    Gpu::Part *gpu = nullptr;      // (where the graphics chip makes the sound)
    std::vector<KVoice> list; std::vector<std::pair<float, Voice *>> queue;      // (queue: who goes next, the last first)
    float l[Synth::MAX_FRAMES], r[Synth::MAX_FRAMES], rv[Synth::MAX_FRAMES], cv[Synth::MAX_FRAMES];

    SynthPart(int index, int of, int limit) : limit(limit), index(index), of(of) { for (int i = 0; i < 16; i++) { ch[i].index = i; ch[i].reset(true); } }
    void change(const std::shared_ptr<FontList> &f) { if (fonts) older.push_back(fonts); fonts = f; for (Channel &c : ch) c.stale = true; }
    void render(const int *at, const int *msg, int n, int frames, const SynthSettings &set) {
        for (float *b : { l, r, rv, cv }) memset(b, 0, frames * sizeof(float));
        int e = 0; if (gpu) gpu->begin(frames / BLOCK);
        for (int o = 0; o < frames; o += BLOCK) {
            while (e < n && at[e] < o + BLOCK) { event(msg[e], std::max(0, at[e] - o), set); e++; }
            list.resize(active.size()); size_t n2 = 0; queue.clear();
            for (size_t i = 0; i < active.size(); ) {
                Voice &v = *active[i];
                if (clock >= v.offAt && !v.releasing()) let(v);
                if (v.slot >= 0 && gpu->g.off()) { gpu->gone(v.slot, v.region->sample); v.slot = -1; }      // (the processor goes on with it)
                if (!v.prepare(list[n2], set)) { gone(i); continue; }
                if (v.slot >= 0) v.line(*gpu, o / BLOCK, list[n2]); else v.at = (int)n2++;
                i++;
            }
            kvoices(list.data(), (int)n2, l + o, r + o, rv + o, cv + o, set.points > 1 ? T.sinc(set.points) : nullptr, set.points);
            for (size_t i = active.size(); i-- > 0; ) if (!active[i]->after(list)) gone(i);
            clock += BLOCK;
        }
        if (active.empty()) older.clear();
    }
    // (which voices a channel's key has, so that a note's end need not look through them all)
    Voice *&first(const Voice &v) { return byKey[v.ch->index << 7 | v.note]; }
    void enter(Voice &v) { Voice *&f = first(v); v.before = nullptr; v.after_ = f; if (f) f->before = &v; f = &v; if (v.exclusive) exclusives++; }
    void leave(Voice &v) { if (v.before) v.before->after_ = v.after_; else first(v) = v.after_; if (v.after_) v.after_->before = v.before; if (v.exclusive) exclusives--; }
    void gone(size_t i) { Voice &v = *active[i]; leave(v); if (!v.killed) sounding--; if (v.slot >= 0) { gpu->gone(v.slot, v.region->sample); v.slot = -1; } v.audio.own.reset(); pool.push_back(&v); active[i] = active.back(); active.pop_back(); }
    void let(Voice &v) { if (v.ch->cc[64] >= 64) { v.held = false; v.sustained = true; v.offAt = NEVER; } else v.release(); }
    void event(int m, int delay, const SynthSettings &set) {
        if (m == Synth::RESET_GM || m == Synth::RESET_GS || m == Synth::RESET_XG) { if (set.keepMode && mode == m) return; mode = m; for (Channel &c : ch) c.reset(true); silence(false); return; }
        const int a = m >> 8 & 0x7F, b = m >> 16 & 0x7F; Channel &c = ch[m & 15];
        switch (m & 0xF0) {
            case 0x90: if (b > 0) { on(c, a, b, delay, set); break; }     // (velocity 0: a note-off)
                // fall through
            case 0x80: if (a % of == index) off(c, a, set); break;
            case 0xA0: c.keyPressure[a] = b; c.changes++; break;
            case 0xB0: control(c, a, b); break;
            case 0xC0: c.program = a; c.stale = true; break;
            case 0xD0: if (c.pressure != a) { c.pressure = a; c.changes++; } break;
            case 0xE0: c.bend = b << 7 | a; break;
            default: break;
        }
    }
    void on(Channel &c, int key, int vel, int delay, const SynthSettings &set) {
        if (!fonts) return;
        if (c.stale) {
            const bool x = mode == Synth::RESET_XG, xg = x || fonts->xgDrums(), drum = c.drum || (xg && (c.bank == 127 || c.bank == 126 || c.bank == 120));
            c.hit = drum ? fonts->find(128, 0, c.program, true) : fonts->find(x ? c.lsb : c.bank, x ? 0 : c.lsb, c.program, false); c.stale = false; c.kit = drum;
        }
        if (!c.hit.preset) return;
        const auto &regs = c.hit.bank->regions(*c.hit.preset); const bool mine = key % of == index;
        if (!mine && !c.hit.preset->exclusive) return;
        const int64_t id = ++serial;
        // (semitones play the samples of the key that is meant, where the instrument has it; a drum kit's keys are all different instruments)
        int play = c.kit ? key : std::max(0, std::min(127, key + set.transpose));
        if (play != key) { bool has = false; for (const auto &q : regs) if (play >= q.loKey && play <= q.hiKey) { has = true; break; } if (!has) play = key; }
        for (const auto &q : regs) {
            if (play < q.loKey || play > q.hiKey || vel < q.loVel || vel > q.hiVel) continue;
            const int x = q.gen[EXCLUSIVE];
            if (x != 0 && exclusives) for (Voice *v : active) if (v->ch == &c && v->exclusive == x && v->serial != id && !v->killed) cut(*v, false);
            if (!mine) continue;
            if (sounding >= limit) steal(set);
            if (pool.empty()) { all.emplace_back(new Voice); pool.push_back(all.back().get()); }
            Voice &v = *pool.back(); if (!v.start(*c.hit.bank, q, c, key, play, vel, set)) continue;
            pool.pop_back(); v.serial = id; v.delay = delay; if (gpu) v.place(*gpu); if (set.overrideLength) v.offAt = clock + (int64_t)(set.length * set.rate);
            active.push_back(&v); enter(v); sounding++;
        }
    }
    void cut(Voice &v, bool now) { if (!v.killed) { v.kill(now); sounding--; } }
    void hurry(Voice &v) { if (!v.killed) { v.hurry(); sounding--; } }
    /// Makes room: the quietest voice that is let go, or else the quietest of all; never the newest note's. (looked for some at a
    /// time: in a dense song nearly every note needs one)
    void steal(const SynthSettings &set) {
        while (sounding >= limit) {
            while (!queue.empty() && (queue.back().second->killed || queue.back().second->serial == serial)) queue.pop_back();
            if (queue.empty()) {
                for (Voice *v : active) {
                    if (v->killed || v->serial == serial) continue;
                    if (v->releasing() && v->level < 0.0005f) { hurry(*v); continue; }      // (too quiet to miss)
                    queue.push_back({ v->level + (v->releasing() ? 0 : 0.05f) + (serial - v->serial < 8 ? 0.5f : 0), v });
                }
                if (queue.empty()) return;
                auto low = [](const std::pair<float, Voice *> &a, const std::pair<float, Voice *> &b) { return a.first != b.first ? a.first < b.first : a.second->serial < b.second->serial; };
                const size_t some = std::min(queue.size(), (size_t)std::max(1, std::min(64, limit / 16))); std::nth_element(queue.begin(), queue.begin() + some - 1, queue.end(), low); queue.resize(some); std::sort(queue.begin(), queue.end(), low); std::reverse(queue.begin(), queue.end());
                if (sounding < limit) return;
            }
            Voice &v = *queue.back().second; queue.pop_back(); if (set.noFade) cut(v, true); else if ((int)active.size() > limit + limit / 2 + 64) hurry(v); else cut(v, false);
        }
    }
    void setLimit(int n, const SynthSettings &set) { limit = std::max(1, n); if (sounding > limit) { queue.clear(); steal(set); } }
    void off(Channel &c, int key, const SynthSettings &set) {
        if (set.overrideLength) return;
        Voice *const f = byKey[c.index << 7 | key]; if (!f) return;
        int64_t oldest = NEVER;
        if (set.oldestOff) for (Voice *v = f; v; v = v->after_) if (v->held && v->offAt == NEVER) oldest = std::min(oldest, v->serial);
        for (Voice *v = f; v; v = v->after_) { if (!v->held || v->offAt != NEVER || (set.oldestOff && v->serial != oldest)) continue; if (set.delayOff) v->offAt = clock + (int64_t)(set.offDelay * set.rate); else let(*v); }
    }
    void silence(bool now) { for (Voice *v : active) cut(*v, now); }
    void unsustain(Channel &c) { for (Voice *v : active) if (v->ch == &c && v->sustained) v->release(); }
    void control(Channel &c, int n, int v) {
        switch (n) {
            case 0: c.bank = v; c.cc[0] = v; c.stale = true; return;
            case 32: c.lsb = v; c.cc[32] = v; c.stale = true; return;
            case 64: c.cc[64] = v; if (v < 64) unsustain(c); break;
            case 6: c.dataM = v; c.dataL = 0; rpn(c); return;
            case 38: c.dataL = v; rpn(c); return;
            case 98: case 99: c.rpnM = c.rpnL = 127; return;
            case 100: c.rpnL = v; return;
            case 101: c.rpnM = v; return;
            case 120: for (Voice *x : active) if (x->ch == &c) cut(*x, false); return;
            case 121: c.reset(false); unsustain(c); return;
            case 123: case 124: case 125: case 126: case 127: for (Voice *x : active) if (x->ch == &c && x->held) let(*x); return;
            default: break;
        }
        if (c.cc[n] != v || n == 64) { c.cc[n] = v; c.changes++; }
    }
    static void rpn(Channel &c) {
        if (c.rpnM != 0) return;
        if (c.rpnL == 0) c.bendRange = c.dataM + c.dataL / 100.f;
        else if (c.rpnL == 1) c.fine = ((c.dataM << 7 | c.dataL) - 8192) / 8192.f * 100;
        else if (c.rpnL == 2) c.coarse = (c.dataM - 64) * 100;
        c.tune = c.fine + c.coarse;
    }
};

// ------------------------------------------------------------------ the shared reverb (Schroeder-Moorer) and chorus, and the limiter

class Effects {
    enum { AHEAD = 4 };
    std::vector<float> combs[16], alls[8], line; int ci[16] = {}, ai[8] = {}, w = 0; float store[16] = {}, env = 1, need[AHEAD + 1], heldL[AHEAD * 64] = {}, heldR[AHEAD * 64] = {}; double phase = 0; const int rate; bool tail = false;
    float tap(double p, int len) const { if (p < 0) p += len; const int i = (int)p; const float f = (float)(p - i), a = line[i], b = line[i + 1 == len ? 0 : i + 1]; return a + (b - a) * f; }
public:
    explicit Effects(int rate) : rate(rate) {
        const int COMB[] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 }, ALL[] = { 556, 441, 341, 225 };
        for (int s = 0; s < 2; s++) { for (int i = 0; i < 8; i++) combs[s * 8 + i].assign(std::max(1, (int)((COMB[i] + s * 23LL) * rate / 44100)), 0); for (int i = 0; i < 4; i++) alls[s * 4 + i].assign(std::max(1, (int)((ALL[i] + s * 23LL) * rate / 44100)), 0); }
        line.assign(std::max(64, rate / 20), 0); for (float &x : need) x = 1;
    }
    void reverb(const float *in, float *l, float *r, int n, float gain) {
        float peak = 0; for (int i = 0; i < n; i++) peak = std::max(peak, std::fabs(in[i]));
        if (peak < 1e-7f && !tail) return;
        const float fb = 0.84f, damp = 0.2f; float out = 0;
        for (int s = 0; s < 2; s++) {
            float *o = s == 0 ? l : r, wet[Synth::MAX_FRAMES] = {};
            for (int c = s * 8; c < s * 8 + 8; c++) {
                float *b = combs[c].data(); const int len = (int)combs[c].size(); int k = ci[c]; float st = store[c];
                for (int i = 0; i < n; i++) { const float y = b[k]; st = y * (1 - damp) + st * damp; b[k] = in[i] * 0.03f + st * fb; if (++k == len) k = 0; wet[i] += y; }
                ci[c] = k; store[c] = std::fabs(st) < 1e-15f ? 0 : st;
            }
            for (int c = s * 4; c < s * 4 + 4; c++) {
                float *b = alls[c].data(); const int len = (int)alls[c].size(); int k = ai[c];
                for (int i = 0; i < n; i++) { const float y = b[k], x = wet[i]; b[k] = x + y * 0.5f; wet[i] = y - x; if (++k == len) k = 0; }
                ai[c] = k;
            }
            for (int i = 0; i < n; i++) { o[i] += wet[i] * gain; out = std::max(out, std::fabs(wet[i])); }
        }
        tail = out > 1e-6f || peak > 0;
    }
    void chorus(const float *in, float *l, float *r, int n, float gain) {
        const int len = (int)line.size(); const double step = 0.4 / rate, base = 0.012 * rate, depth = 0.004 * rate;
        for (int i = 0; i < n; i++) {
            line[w] = in[i]; if ((i & 15) == 0) { phase += step * 16; if (phase >= 1) phase -= 1; }
            const double s = std::fabs(2 * phase - 1); l[i] += tap(w - base - depth * s, len) * gain; r[i] += tap(w - base - depth * (1 - s), len) * gain; if (++w == len) w = 0;
        }
    }
    /// Turns the whole down where it would pass full scale, and back up over about a third of a second. It hears the sound 256 frames before anyone else does, and goes down smoothly in that time: at once, it would pop.
    void limit(float *l, float *r, int n) {
        const int S = 64, H = AHEAD * S; const float up = S / (0.35f * rate);
        for (int o = 0; o + S <= n; o += S) {
            float p = 0; for (int i = o; i < o + S; i++) p = std::max(p, std::max(std::fabs(l[i]), std::fabs(r[i])));
            for (int k = 0; k < AHEAD; k++) need[k] = need[k + 1];
            need[AHEAD] = p > 0.98f ? 0.98f / p : 1;
            // (need[0]: what the frames that go out now may be at most, the others: the ones after them)
            float to = std::min(1.f, env + (1 - env) * up + 1e-5f); for (int k = 0; k <= AHEAD; k++) if (need[k] < env) to = std::min(to, k < 2 ? need[k] : env + (need[k] - env) / k); else to = std::min(to, need[k]);
            const float d = (to - env) / S; float g = env, L[S], R[S];
            for (int i = 0; i < S; i++) { g += d; L[i] = heldL[i] * g; R[i] = heldR[i] * g; }
            memmove(heldL, heldL + S, (H - S) * sizeof(float)); memmove(heldR, heldR + S, (H - S) * sizeof(float)); memcpy(heldL + H - S, l + o, S * sizeof(float)); memcpy(heldR + H - S, r + o, S * sizeof(float));
            memcpy(l + o, L, sizeof L); memcpy(r + o, R, sizeof R); env = to;
        }
    }
};

// ------------------------------------------------------------------ the synth

Synth::Synth(const SynthSettings &s, std::shared_ptr<FontList> f) : rate(s.rate), set(s), next(s) {
    const int n = std::max(1, std::min(s.threads, 16)); limitNow = std::max(n, s.voices);
    set.ready(); next.ready(); took.resize(n); ons.assign(n, 0); over.assign(n, 0); rest.assign(n, 0); loud.assign(n * 128, 0); missed.assign(16 * 128, 0);
    for (int i = 0; i < n; i++) { parts.emplace_back(new SynthPart(i, n, std::max(1, limitNow / n))); parts[i]->fonts = f; }
    if (n > 1) crew.reset(new Crew(n, true));
    fx.reset(new Effects(rate));
    if (s.gpu && (gpu = Gpu::open(n))) for (int i = 0; i < n; i++) parts[i]->gpu = gpu->parts[i].get();
}
Synth::~Synth() {}
void Synth::settings(const SynthSettings &s) { std::lock_guard<std::mutex> l(m); next = s; next.ready(); changed = true; }
void Synth::fonts(std::shared_ptr<FontList> f) { std::lock_guard<std::mutex> l(m); newFonts = std::move(f); changed = true; }
void Synth::take() {
    if (!changed) return;
    std::lock_guard<std::mutex> l(m); changed = false; const int r = set.rate; set = next; set.rate = r;
    if (newFonts) { for (auto &p : parts) p->change(newFonts); newFonts.reset(); if (gpu) gpu->forget(); }
}
void Synth::silence() { for (auto &p : parts) p->silence(false); }
void Synth::degrade(double share) {
    take(); const int want = std::max((int)parts.size() * 4, (int)(set.voices * share));
    if (want != limitNow) { limitNow = want; for (auto &p : parts) p->setLimit(std::max(1, want / (int)parts.size()), set); }
}
/// 0: this note is not to be played (velocity or key range settings).
static int filter(int m, const SynthSettings &s) {
    const int st = m & 0xF0; if (s.ignoreAll) return 0; if (st != 0x90 && st != 0x80) return m;
    const int k = m >> 8 & 0x7F, v = m >> 16 & 0x7F;
    if (st == 0x90 && v > 0) {
        if (s.ignoreNotes && v >= std::min(s.ignoreLo, s.ignoreHi) && v <= std::max(s.ignoreLo, s.ignoreHi)) return 0;
        if (s.limit88 && (m & 15) != 9 && (k < 21 || k > 108)) return 0;
        if (s.fullVelocity) return (m & 0xFFFF) | 127 << 16;
    }
    return m;
}
/// Whether a note's start or end goes in. As OmniMIDI and PFAviz++ do it, a note of velocity v is taken while its part has taken fewer than v / 127 of the
/// limit in the last second, or in this millisecond at a second's rate; so the thousands of silent notes a picture is drawn with cost nothing, and the
/// melody stays. (a chord's worth in one millisecond never counts as a rush; a note's echoes are soft, but they are what makes some songs
/// reverberate, so they are taken as loud ones are)
bool Synth::takes(int m, int64_t at, int limit) {
    const int slot = (m & 15) << 7 | (m >> 8 & 127), v = m >> 16 & 127;
    if ((m & 0xF0) != 0x90 || v == 0) { if (missed[slot] == 0) return true; missed[slot]--; return false; }
    if (limit <= 0 || every) return true;
    Taken &t = took[(size_t)(m >> 8 & 127) % took.size()]; const int64_t ms = at * 1000 / rate;
    if (t.at < 0 || ms - t.at >= 1000) { memset(t.ms, 0, sizeof t.ms); t.all = 0; t.at = ms; }
    while (t.at < ms) { t.at++; int &c = t.ms[t.at % 1000]; t.all -= c; c = 0; }
    int &c = t.ms[t.at % 1000];
    const int64_t many = std::max<int64_t>(t.all, (c - 16) * (int64_t)4000 / 3); const int key = m >> 8 & 127;
    if ((int64_t)v * limit / 127 > many) echo.heard(key, v, ms); else if (limit <= many || !echo.is(key, v, ms)) { missed[slot]++; return false; }
    c++; t.all++; return true;
}
/// Where more notes begin in one block (64 frames) than there may be voices, all but the loudest of them would lose their voice again before it makes a sound: those are left out before that work is done. Those of one key and
/// channel become one voice first, as loud as they are together (by their power, up to half as loud again as the loudest), so that all keys go on sounding. Gives how many events are left.
int Synth::thin(int n) {
    enum { GONE = 1 << 24 }; if (power.empty()) { power.assign(2048, 0); firsts.assign(2048, 0); top.assign(2048, 0); }
    const int p = (int)parts.size(), most = std::max(1, limitNow / p); int o = 0;
    for (int i = 0, j; i < n; i = j) {
        const int b = at_[i] / BLOCK; bool full = false; for (j = i; j < n && at_[j] / BLOCK == b; j++) if ((msg_[j] & 0xF0) == 0x90 && msg_[j] >> 16 > 0 && ++ons[(msg_[j] >> 8 & 127) % p] > most) full = true;
        if (full) {
            const auto on = [this](int k) { return (msg_[k] & 0xF0) == 0x90 && msg_[k] >> 16 > 0; }; const auto slotAt = [this](int k) { return (msg_[k] & 15) << 7 | (msg_[k] >> 8 & 127); };
            for (int k = i; k < j; k++) if (on(k)) { const int slot = slotAt(k), v = msg_[k] >> 16 & 127; if (power[slot] == 0) firsts[slot] = k; power[slot] += v * v; top[slot] = std::max(top[slot], v); }
            for (int k = i; k < j; k++) if (on(k)) {
                const int slot = slotAt(k); if (firsts[slot] != k) { msg_[k] = GONE | slot; ons[(slot & 127) % p]--; continue; }
                msg_[k] = (msg_[k] & 0xFFFF) | (int)std::min(std::min(127.0, top[slot] * 1.5), std::sqrt((double)power[slot])) << 16; power[slot] = 0; top[slot] = 0;
            }
            std::fill(loud.begin(), loud.end(), 0); for (int k = i; k < j; k++) if ((msg_[k] & 0xF0) == 0x90) loud[(msg_[k] >> 8 & 127) % p * 128 + (msg_[k] >> 16 & 127)]++;
            for (int q = 0; q < p; q++) { over[q] = 0; if (ons[q] <= most) continue; int v = 127, left = most; while (v > 0 && loud[q * 128 + v] <= left) left -= loud[q * 128 + v--]; over[q] = v; rest[q] = left; }      // (over: softer ones stay out, and of those as loud as this only so many go in)
        }
        for (int k = i; k < j; k++) {
            const int m = msg_[k], st = m & 0xF0, v = m >> 16 & 127, slot = (m & 15) << 7 | (m >> 8 & 127); if ((m & GONE) == GONE) { missed[m & 2047]++; continue; }
            if (st == 0x90 && v > 0) { const int q = (m >> 8 & 127) % p; if (full && (v < over[q] || (v == over[q] && rest[q]-- <= 0))) { missed[slot]++; continue; } }
            else if ((st == 0x90 || st == 0x80) && missed[slot] > 0) { missed[slot]--; continue; }
            at_[o] = at_[k]; msg_[o++] = m;
        }
        std::fill(ons.begin(), ons.end(), 0);
    }
    return o;
}
void Synth::forget() { echo.clear(); std::fill(missed.begin(), missed.end(), 0); for (Taken &t : took) t.at = -1; }
void Synth::render(const int *times, const int *msgs, int n, float *l, float *r, int frames) {
    const double t0 = ::seconds(); take();
    if ((int)at_.size() < n) { at_.resize(n * 2); msg_.resize(n * 2); }
    int c = 0;
    for (int i = 0; i < n; i++) if (const int x = filter(msgs[i], set)) {
        const int st = x & 0xF0;
        if (st == 0x90 || st == 0x80) { if (!takes(x, frame + times[i], set.nps)) continue; } else if (x == RESET_GM || x == RESET_GS || x == RESET_XG) forget();
        at_[c] = times[i]; msg_[c++] = x;
    }
    frame += frames; if (every || set.nps <= 0) c = thin(c);
    auto job = [&](int i) { parts[i]->render(at_.data(), msg_.data(), c, frames, set); };
    if (crew) crew->run((int)parts.size(), job); else job(0);
    int v = parts[0]->sounding; SynthPart &f = *parts[0];
    for (size_t k = 1; k < parts.size(); k++) { SynthPart &p = *parts[k]; v += p.sounding; for (int i = 0; i < frames; i++) { f.l[i] += p.l[i]; f.r[i] += p.r[i]; f.rv[i] += p.rv[i]; f.cv[i] += p.cv[i]; } }
    sounding = v;
    if (gpu) gpu->run(frames, set.points, set.points > 1 ? T.sinc(set.points) : nullptr, f.l, f.r, f.rv, f.cv);
    if (set.effects) { fx->chorus(f.cv, f.l, f.r, frames, (float)set.chorus); fx->reverb(f.rv, f.l, f.r, frames, (float)set.reverb); }
    const float g = (float)(set.volume * 1.5 / 32768); for (int i = 0; i < frames; i++) { l[i] = f.l[i] * g; r[i] = f.r[i] * g; }
    if (set.limiter) fx->limit(l, r, frames);
    const double was = load_; load_ = was + ((::seconds() - t0) * rate / frames - was) * 0.1;
}
