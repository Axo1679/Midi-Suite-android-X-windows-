#include "Settings.h"

Settings::Settings() { synthDefaults(); }
void Settings::synthDefaults() {
    const int cores = (int)std::thread::hardware_concurrency(); const bool gpu = synth.gpu; synth = SynthSettings(); synth.gpu = gpu; synth.voices = cores >= 6 ? 1000 : 500; synth.threads = cores >= 6 ? 4 : cores >= 3 ? 2 : 1; sinc = preload = false; autoLoad = true; sincPoints = 8; knob = 1;
}
void Settings::playerDefaults() {
    Settings d; d.synth = synth; d.synth.gpu = false; d.sinc = sinc; d.preload = preload; d.autoLoad = autoLoad; d.sincPoints = sincPoints; d.knob = knob; d.volume = volume; d.mute = mute; d.trail.on = trail.on; d.both = both; d.two = two; d.graphs.on = graphs.on; d.view.keyboard = view.keyboard; d.view.noteSpeed = view.noteSpeed; *this = d;
}
namespace {
struct Save {
    std::string &o; std::string at;
    void operator()(const char *n, bool &v) { o += at + n + "=" + (v ? "1" : "0") + "\n"; }
    void operator()(const char *n, int &v) { o += at + n + "=" + std::to_string(v) + "\n"; }
    void operator()(const char *n, double &v) { char b[40]; snprintf(b, sizeof b, "%.17g", v); o += at + n + "=" + b + "\n"; }
    void operator()(const char *n, std::vector<int> &v) { o += at + n + "="; for (int x : v) o += std::to_string(x) + ","; o += "\n"; }
    void operator()(const char *n, Syn &v) { o += at + n + "=" + v.save() + "\n"; }
};
struct Load {
    const std::map<std::string, std::string> &m; std::string at;
    const char *get(const char *n) { auto i = m.find(at + n); return i == m.end() || i->second.empty() ? nullptr : i->second.c_str(); }
    void operator()(const char *n, bool &v) { if (const char *s = get(n)) v = s[0] == '1'; }
    void operator()(const char *n, int &v) { if (const char *s = get(n)) { char *e; const long x = strtol(s, &e, 10); if (!*e && x >= INT_MIN && x <= INT_MAX) v = (int)x; } }
    void operator()(const char *n, double &v) { if (const char *s = get(n)) { char *e; const double x = strtod(s, &e); if (!*e && std::isfinite(x)) v = x; } }
    void operator()(const char *n, Syn &v) { if (m.count(at + n)) v.load(m.find(at + n)->second); }
    void operator()(const char *n, std::vector<int> &v) { if (const char *s = get(n)) { std::vector<int> r; char *e; while (*s) { r.push_back((int)strtol(s, &e, 10) & 0xFFFFFF); if (*e != ',') return; s = e + 1; } if (!r.empty() && r.size() <= 128) v = r; } }
};
template <class F> void all(Settings &s, F f) { s.own(f); f.at = "view."; s.view.each(f); f.at = "trail."; s.trail.each(f); f.at = "graphs."; s.graphs.each(f); f.at = "look."; s.look.each(f); }
int in(int v, int lo, int hi) { return std::max(lo, std::min(hi, v)); }
}
std::string Settings::save() { std::string o; all(*this, Save{ o, "" }); return o; }
void Settings::load(const std::string &text) {
    std::map<std::string, std::string> m; for (size_t a = 0, e; a < text.size(); a = e + 1) { e = text.find('\n', a); if (e == std::string::npos) e = text.size(); const size_t q = text.find('=', a); if (q < e) m[text.substr(a, q - a)] = text.substr(q + 1, e - q - 1); }
    all(*this, Load{ m, "" }); { bool told = false, was = false; for (const auto &k : m) { if (k.first == "whole") told = true; if (k.first == "ahead") was = true; } if (was && !told && ahead == 10) ahead = 30; } fix();        // (10 was the usual before)
}
void Settings::fix() {
    graphs.fix(); look.quality = in(look.quality, 0, 2); view.keys = in(view.keys, 0, 3); view.firstKey = in(view.firstKey, 0, 127); view.lastKey = in(view.lastKey, 0, 127); view.noteSpeed = std::max(0.0005, std::min(1000.0, view.noteSpeed)); if (view.colors.empty()) view.colors = Tint::palette(16);
    ssPfa = in(ssPfa, 1, 4); ssTrail = in(ssTrail, 1, 4); fpsMode = in(fpsMode, 0, 2); paging = in(paging, 0, 2); fpsLimit = in(fpsLimit, 10, FPS_MOST); statCorner &= 3; statPx = in(statPx, 6, 40); ahead = in(ahead, 1, 60); minVel = in(minVel, 1, 127); arts = in(arts, 0, 2); volume = std::max(0.0, std::min(1.0, volume)); skipSecs = std::max(0.1, std::min(600.0, skipSecs));
    SynthSettings &s = synth; if (s.rate != 22050 && s.rate != 32000 && s.rate != 44100 && s.rate != 96000) s.rate = 48000;
    s.voices = in(s.voices, 1, 100000); s.threads = in(s.threads, 1, 16); s.maxCpu = in(s.maxCpu, 0, 100); s.nps = in(s.nps, 0, 1000000); vidW = in(vidW, 128, 4096) & ~1; vidH = in(vidH, 128, 4096) & ~1; vidFps = in(vidFps, 1, 120); vidRate = in(vidRate, 1, 200); vidSsaa = in(vidSsaa, 0, 4); if (sincPoints != 16 && sincPoints != 32 && sincPoints != 64) sincPoints = 8; s.transpose = in(s.transpose, -127, 127);
}
std::string decimal(double v, int most) { char b[64]; snprintf(b, sizeof b, "%.*f", most, v); std::string s = b; if (most > 0) { while (s.back() == '0') s.pop_back(); if (s.back() == '.') s.pop_back(); } return s == "-0" ? "0" : s; }

const char *const Stats::LABELS[LINES] = { "Time:", "FPS:", "Tempo:", "Notes:", "NPS:", "Max NPS:", "Polyphony:", "Max Poly:", "CC events:", "Audio buffer:", "Degraded:", "Voices:", "Synth load:", "GPU load:", "Device heat:", "", "", "CPU:", "GPU:", "Device:" };
std::string Stats::cpu = "not told", Stats::gpu = "not told", Stats::device = "not told";
const char *const Stats::NAMES[LINES] = { "Time", "Frame rate", "Tempo (BPM)", "Notes passed", "NPS", "Max NPS (so far)", "Polyphony", "Max Poly (so far)", "CC events passed", "Audio buffer", "Degraded", "Synth voices", "Synth load", "GPU load", "Device heat", "", "", "CPU name", "GPU name", "Device name" };
std::string Stats::clock(int64_t us) { char b[48]; const bool less = us < 0; us = std::llabs(us); snprintf(b, sizeof b, "%s%lld:%04.1f", less ? "-" : "", (long long)(us / 60000000), (double)(us % 60000000 / 100000) / 10.0); return b; }
void Stats::values(std::string *v, const Song &s, int64_t t, double fps) {
    char b[48]; v[0] = clock(t) + " / " + clock(s.totalUs); snprintf(b, sizeof b, "%.1f", fps); v[1] = b; snprintf(b, sizeof b, "%.2f BPM", 60000000.0 / s.tempoAt(t)); v[2] = b;
    v[3] = count(s.passed(t)); v[4] = count(s.nps(t)); v[5] = count(s.maxNps(t)); v[6] = count(s.polyphony(t)); v[7] = count(s.maxPoly(t)); v[8] = count(s.ccPassed(t)); v[17] = cpu; v[18] = gpu; v[19] = device;
}
void Stats::graphs(Graphs &g, const Settings &s, const Song &song, int64_t time, int w, int h, float density) {
    // (after the statistics box in the same corner, or in the other one where they would meet)
    const bool by = s.graphs.corner == s.statCorner || ((s.graphs.corner & 2) == (s.statCorner & 2) && s.graphs.cx * h / 1080.f + 15 * s.statPx * density > w);
    g.build(s.graphs, song, time, w, h, h * (1 - std::max(Both::keys(s, true), Both::keys(s, false))), by ? high(s, density) : 0, 9 * density, s.statBack);
}
static const double S = 160.0 / 90, MID = 0.06, SLOW = MID * std::pow(10 / MID, S), FAST = MID * std::pow(0.005 / MID, S);
double Speeds::speed(int p) { const double t = p / 500.0; return (t <= 1 ? 5 + 95 * t : 100 + 169 * (t - 1)) / 100; }
int Speeds::toSlider(double d) { const double p = std::max(5.0, std::min(269.0, d * 100)); return (int)std::lround((p <= 100 ? (p - 5) / 95 : 1 + (p - 100) / 169) * 500); }
double Speeds::note(int p) { const double t = p / 1000.0; return t <= 0.5 ? SLOW * std::pow(MID / SLOW, t / 0.5) : MID * std::pow(FAST / MID, (t - 0.5) / 0.5); }
int Speeds::noteSlider(double d) { d = std::max(FAST, std::min(SLOW, d)); return (int)std::lround((d >= MID ? 0.5 * std::log(d / SLOW) / std::log(MID / SLOW) : 0.5 + 0.5 * std::log(d / MID) / std::log(FAST / MID)) * 1000); }
