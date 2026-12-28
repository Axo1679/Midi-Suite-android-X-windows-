#include "Graphs.h"

const char *const Graphs::NAMES[SERIES] = { "Notes per second", "Polyphony", "Tempo (BPM)", "Notes passed", "Max NPS (so far)", "Max Poly (so far)", "CC events passed", "Frame rate", "Audio buffer", "Degraded", "Synth voices", "Synth load", "GPU load", "", "", "Device heat" };
static const char *const SHORT[Graphs::SERIES] = { "NPS", "Polyphony", "BPM", "Notes", "Max NPS", "Max Poly", "CC events", "FPS", "Audio buffer", "Degraded", "Voices", "Synth load", "GPU load", "", "", "Heat" };
static const char *const UNIT[Graphs::SERIES] = { "", "", "", "", "", "", "", "", " s", "%", "", "%", "%", "", "", "" };
void Graphs::Live::add(double now, const double *values) {
    std::lock_guard<std::mutex> l(lock); if (at.empty()) { at.resize(MANY); for (auto &a : v) a.resize(MANY); }
    if (was != 0) clock += std::min(0.5, now - was);
    was = now; for (int i = 0; i < SERIES - FPS; i++) v[i][end] = (float)values[i];
    at[end] = clock; end = (end + 1) % MANY; n = std::min(+MANY, n + 1);
}
bool Graphs::Live::read(int series, double span, std::vector<double> &to) {
    std::lock_guard<std::mutex> l(lock); if (n == 0) { std::fill(to.begin(), to.end(), 0); return false; }
    const auto &a = v[series - FPS]; const double last = at[(end - 1 + MANY) % MANY]; int k = 0, i = (end - n + MANY) % MANY; const int cols = (int)to.size();
    for (int c = 0; c < cols; c++) { const double t = last - span + span * (c + 1) / cols + 1e-9; while (k < n && at[i] <= t) { i = (i + 1) % MANY; k++; } const float x = k == 0 ? 0 : a[(i - 1 + MANY) % MANY]; to[c] = std::isfinite(x) ? x : 0; }
    return std::isfinite(a[(end - 1 + MANY) % MANY]);
}
static int in(int v, int lo, int hi) { return std::max(lo, std::min(hi, v)); }
void GraphSettings::fix() {
    int places = 0; for (int i = 0; i < MANY; i++) { if (place[i] >= 0 && place[i] < MANY) places |= 1 << place[i]; color[i] &= 0xFFFFFF; }
    if (places != (1 << MANY) - 1) for (int i = 0; i < MANY; i++) place[i] = i;
    corner &= 3; spanMs = in(spanMs, 1, 600000); cx = in(cx, 60, 3840); cy = in(cy, 30, 2160); fontPx = in(fontPx, 6, 200); growMs = in(growMs, 0, 10000); shrinkMs = in(shrinkMs, 0, 10000); maxColor &= 0xFFFFFF;
}
static int64_t rounded(double d) { return (int64_t)std::floor(d + 0.5); }
static int roundf_(float f) { return (int)std::floor((double)f + 0.5); }
int Graphs::yOf(int s, double x) const { return plot - (int)rounded(std::max(0.0, std::min(1.0, (x - bottom[s]) / (top[s] - bottom[s]))) * plot); }
static std::string value(double d, int decimals, int s) {
    if (s == Graphs::HEAT) { static const char *const H[] = { "Normal", "Warm", "Hot", "Very hot" }; const int64_t i = rounded(d); return i >= 0 && i < 4 ? H[i] : ""; }
    if ((s == Graphs::FPS || s == Graphs::BUFFER || s == Graphs::LOAD) && decimals == 2) { char b[48]; snprintf(b, sizeof b, "%.1f", d); return std::string(b) + UNIT[s]; }        // (2: the value itself, not a mark)
    if (s != Graphs::TEMPO) return count(rounded(d)) + UNIT[s];
    char b[48]; snprintf(b, sizeof b, "%.*f", decimals, d); return b; }
static int px(double v, double u) { return std::max(1, (int)rounded(v * u)); }

void Graphs::build(const GraphSettings &gs, const Song &song, int64_t now, int w, int h, float floor, float beside, float least, bool back) {
    rect.clear(); argb.clear(); texts.clear();
    int boxes = 0, shown[SERIES]; for (int p = 0; p < SERIES; p++) for (int i = 0; i < SERIES; i++) if (gs.show[i] && gs.place[i] == p && *NAMES[i] && (i < FPS || live)) shown[boxes++] = i;
    if (!gs.on || boxes == 0) return;
    const double u = h / 1080.0; const int font = std::max(px(gs.fontPx, u), roundf_(least)), pad = px(4, u), label = font + pad, thick = px(2, u);
    plot = std::min(px(gs.cy, u), h - label - pad); int wide = std::min(px(gs.cx, u), w - pad * 2), rows = boxes; const int space = (int)(std::min(floor, (float)h) - beside);
    if ((label + plot + pad) * boxes > space) {       // (more than there is room for: lower ones, and then beside each other)
        const int want = std::min(plot, px(90, u)), room = gs.scale ? font * 5 : 0; int best = -1;
        for (int c = 1; c <= boxes; c++) {
            const int r = (boxes + c - 1) / c, high = space / r - label - pad, across = std::min(px(gs.cx, u), w / c - pad * 2 - room); if (c > 1 && across < px(100, u)) break;
            if (high > best) { best = high; rows = r; wide = across; }
            if (high >= want) break;
        }
        plot = std::min(plot, best);
    }
    const int cols = wide; if (cols < 2 || plot < 2) return;
    const int cy = label + plot + pad;
    // --- the values, one for each column of the plot
    const int64_t span = gs.spanMs * 1000LL, t0 = now - span; for (int s = 0; s < SERIES; s++) { v[s].resize(cols); most[s] = 0; least_[s] = 1e300; }
    for (int i = 0; i < cols; i++) {
        const int64_t a = t0 + span * i / cols, b = t0 + span * (i + 1) / cols;
        if (gs.show[NPS]) v[NPS][i] = b >= 0 ? song.nps(b) : 0;
        if (gs.show[POLYPHONY]) { int m = 0; const int64_t step = std::max<int64_t>(song.bin, (b - a) / 64); for (int64_t t = std::max<int64_t>(0, a); t < b; t += step) m = std::max(m, song.polyphony(t)); v[POLYPHONY][i] = m; }
        if (gs.show[TEMPO]) v[TEMPO][i] = 60000000.0 / song.tempoAt(b);
        if (gs.show[PASSED]) v[PASSED][i] = b >= 0 ? song.passed(b) : 0;
        if (gs.show[MAX_NPS]) v[MAX_NPS][i] = b >= 0 ? song.maxNps(b) : 0;
        if (gs.show[MAX_POLY]) v[MAX_POLY][i] = b >= 0 ? song.maxPoly(b) : 0;
        if (gs.show[CC]) v[CC][i] = b >= 0 ? song.ccPassed(b) : 0;
        for (int s = 0; s < FPS; s++) if (gs.show[s]) { most[s] = std::max(most[s], v[s][i]); least_[s] = std::min(least_[s], v[s][i]); }
    }
    int told = 0; if (live) for (int s = FPS; s < SERIES; s++) if (gs.show[s]) { if (live->read(s, gs.spanMs / 1000.0, v[s])) told |= 1 << s; for (double x : v[s]) { most[s] = std::max(most[s], x); least_[s] = std::min(least_[s], x); } }
    // --- the scales, eased (a jump, a first frame or a pause of over 2 s: straight there)
    const int64_t dt = last == INT64_MIN ? -1 : now - last; const bool snap = dt < 0 || dt > 2000000; const double fast = snap || gs.growMs <= 0 ? 1 : 1 - std::exp(-dt / (gs.growMs * 1000.0)), slow = snap || gs.shrinkMs <= 0 ? 1 : 1 - std::exp(-dt / (gs.shrinkMs * 1000.0)); last = now;
    for (int k = 0; k < boxes; k++) {
        const int s = shown[k]; const double room = std::max((most[s] - (gs.zero ? 0 : least_[s])) * 0.05, gs.zero ? 0 : 0.5), hi = std::max(most[s] + room, gs.zero ? 1 : least_[s] + 1), lo = gs.zero ? 0 : least_[s] - room;
        top[s] += (hi - top[s]) * (hi > top[s] ? fast : slow); bottom[s] += (lo - bottom[s]) * (lo < bottom[s] ? fast : slow); if (top[s] < bottom[s] + 1) top[s] = bottom[s] + 1;
        // (the highest value's line rises at once, and comes down once the values stayed under it for a second)
        if (snap || now < heldAt[s] || most[s] >= held[s] || now - heldAt[s] > 1000000) { held[s] = most[s]; heldAt[s] = now; }
    }
    // --- the round values beside each plot, first: the widest sets the room for them
    std::vector<Text> marks[SERIES]; Text peak[SERIES]; bool peaks[SERIES] = {}; float widest = 0;
    for (int k = 0; k < boxes; k++) {
        const int s = shown[k];
        if (gs.maxLine && held[s] > 0) { peaks[k] = true; Text &t = peak[k]; t.y = (float)(std::min(yOf(s, held[s]), plot - thick) + thick / 2); t.s = value(held[s], 2, s); t.rgb = gs.maxColor; }
        if (!gs.scale) continue;
        const double want = (top[s] - bottom[s]) * font * 2.5 / plot, pw = std::pow(10, std::floor(std::log10(std::max(want, 1e-9)))); double step = pw * 10;
        for (double f : { 1.0, 2.0, 2.5, 5.0 }) { if (s != TEMPO && f == 2.5 && pw < 10) continue; if (pw * f >= want) { step = pw * f; break; } }
        if (s != TEMPO) step = std::max(step, 1.0);
        int dec = 0; while (dec < 6 && std::fabs(step * std::pow(10, dec) - std::rint(step * std::pow(10, dec))) > 1e-6) dec++;
        for (double x = std::ceil(bottom[s] / step - 1e-9) * step; x <= top[s] + 1e-9; x += step) {
            const int yv = yOf(s, x); if (peaks[k] && std::fabs(peak[k].y - yv) < font) continue;
            Text t; t.y = (float)yv; t.s = value(std::fabs(x) < step * 1e-6 ? 0 : x, dec, s); t.rgb = 0xA0A0A0; widest = std::max(widest, ruler(t.s, (float)font)); marks[k].push_back(t);
        }
        if (peaks[k]) widest = std::max(widest, ruler(peak[k].s, (float)font));
    }
    // --- the boxes from the corner, next to the stats box when that is there too
    const bool left = gs.corner & 1, low = gs.corner & 2, after = gs.scale && left; const int side = gs.scale ? (int)std::ceil(widest) + pad : 0, cx = std::min(w, cols + pad * 2 + side);
    const int foot = roundf_(std::max((float)cy, std::min(floor, (float)std::max(cy, h))) - beside);
    for (int k = 0; k < boxes; k++) {
        const int across = k / rows, x = left ? across * cx : w - cx * (across + 1), y = low ? foot - cy * (std::min(rows, boxes - across * rows) - k % rows) : roundf_(beside) + cy * (k % rows);
        const int s = shown[k], x0 = x + pad + (after ? 0 : side), y0 = y + label, y1 = y0 + plot; const uint32_t c = (uint32_t)gs.color[s], full = 0xFF000000u;
        if (back) box((float)x, (float)y, (float)cx, (float)cy, 0x80000000u);
        for (const Text &m : marks[k]) box((float)x0, y0 + m.y, (float)cols, 1, 0x3FFFFFFF);
        const auto &vs = v[s];
        if (!gs.line[s]) for (int i = 0, j; i < cols; i = j) { const int yt = y0 + yOf(s, vs[i]); for (j = i + 1; j < cols && y0 + yOf(s, vs[j]) == yt; j++) { } if (yt < y1) box((float)(x0 + i), (float)yt, (float)(j - i), (float)(y1 - yt), 0xAF000000u | c); }
        else for (int i = 0, j, was = INT_MIN; i < cols; i = j) {
            const int yv = yOf(s, vs[i]), yl = std::min(y0 + yv, y1 - thick); for (j = i + 1; j < cols && yOf(s, vs[j]) == yv; j++) { }
            box((float)(x0 + i), (float)yl, (float)(j - i), (float)thick, full | c); if (was != INT_MIN && was != yl) box((float)(x0 + i), (float)std::min(was, yl), (float)thick, (float)(std::abs(was - yl) + thick), full | c); was = yl;
        }
        if (peaks[k]) box((float)x0, y0 + peak[k].y - thick / 2, (float)cols, (float)thick, full | (uint32_t)gs.maxColor);
        const std::string t = std::string(SHORT[s]) + " " + (s >= FPS && !(told >> s & 1) ? std::string("not told") : value(vs[cols - 1], 2, s)); texts.push_back({ t, gs.right[s] ? x0 + cols - ruler(t, (float)font) : x0, (float)(y + pad / 2), (float)font, gs.color[s] });
        for (const Text &m : marks[k]) write(m, gs.scale, after, x0, y0, cols, pad, thick, font, y + cy);
        if (peaks[k]) write(peak[k], gs.scale, after, x0, y0, cols, pad, thick, font, y + cy);
    }
}
void Graphs::write(const Text &m, bool scale, bool after, int x0, int y0, int cols, int pad, int thick, int font, int end) {
    const float wide = ruler(m.s, (float)font), high = font + 2.f, at = y0 + m.y;
    if (scale) texts.push_back({ m.s, after ? (float)(x0 + cols + pad) : x0 - pad - wide, std::max((float)(y0 - pad), std::min(end - high, at - high / 2)), (float)font, m.rgb });
    else texts.push_back({ m.s, (float)(x0 + pad), at - thick - high >= y0 ? at - thick - high : at + thick, (float)font, m.rgb });
}
