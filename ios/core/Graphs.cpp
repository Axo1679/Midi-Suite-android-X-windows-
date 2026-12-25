#include "Graphs.h"

const char *const Graphs::NAMES[3] = { "Notes per second", "Polyphony", "Tempo (BPM)" };
static const char *const SHORT[3] = { "NPS", "Polyphony", "BPM" };
static int in(int v, int lo, int hi) { return std::max(lo, std::min(hi, v)); }
void GraphSettings::fix() {
    int places = 0; for (int i = 0; i < 3; i++) { if (place[i] >= 0 && place[i] < 3) places |= 1 << place[i]; color[i] &= 0xFFFFFF; }
    if (places != 7) for (int i = 0; i < 3; i++) place[i] = i;
    corner &= 3; spanMs = in(spanMs, 1, 600000); cx = in(cx, 60, 3840); cy = in(cy, 30, 2160); fontPx = in(fontPx, 6, 200); growMs = in(growMs, 0, 10000); shrinkMs = in(shrinkMs, 0, 10000); maxColor &= 0xFFFFFF;
}
static int64_t rounded(double d) { return (int64_t)std::floor(d + 0.5); }
static int roundf_(float f) { return (int)std::floor((double)f + 0.5); }
int Graphs::yOf(int s, double x) const { return plot - (int)rounded(std::max(0.0, std::min(1.0, (x - bottom[s]) / (top[s] - bottom[s]))) * plot); }
static std::string value(double d, int decimals, int s) { if (s != Graphs::TEMPO) return count(rounded(d)); char b[48]; snprintf(b, sizeof b, "%.*f", decimals, d); return b; }
static int px(double v, double u) { return std::max(1, (int)rounded(v * u)); }

void Graphs::build(const GraphSettings &gs, const Song &song, int64_t now, int w, int h, float floor, float beside, float least, bool back) {
    rect.clear(); argb.clear(); texts.clear();
    int boxes = 0, shown[3]; for (int p = 0; p < 3; p++) for (int i = 0; i < 3; i++) if (gs.show[i] && gs.place[i] == p) shown[boxes++] = i;
    if (!gs.on || boxes == 0) return;
    const double u = h / 1080.0; const int font = std::max(px(gs.fontPx, u), roundf_(least)), pad = px(4, u), label = font + pad, thick = px(2, u);
    plot = std::min(px(gs.cy, u), h - label - pad); const int cols = std::min(px(gs.cx, u), w - pad * 2); if (cols < 2 || plot < 2) return;
    const int cy = label + plot + pad;
    // --- the values, one for each column of the plot
    const int64_t span = gs.spanMs * 1000LL, t0 = now - span; for (int s = 0; s < 3; s++) { v[s].resize(cols); most[s] = 0; least_[s] = 1e300; }
    for (int i = 0; i < cols; i++) {
        const int64_t a = t0 + span * i / cols, b = t0 + span * (i + 1) / cols;
        if (gs.show[NPS]) v[NPS][i] = b >= 0 ? song.nps(b) : 0;
        if (gs.show[POLYPHONY]) { int m = 0; const int64_t step = std::max<int64_t>(song.bin, (b - a) / 64); for (int64_t t = std::max<int64_t>(0, a); t < b; t += step) m = std::max(m, song.polyphony(t)); v[POLYPHONY][i] = m; }
        if (gs.show[TEMPO]) v[TEMPO][i] = 60000000.0 / song.tempoAt(b);
        for (int s = 0; s < 3; s++) if (gs.show[s]) { most[s] = std::max(most[s], v[s][i]); least_[s] = std::min(least_[s], v[s][i]); }
    }
    // --- the scales, eased (a jump, a first frame or a pause of over 2 s: straight there)
    const int64_t dt = last == INT64_MIN ? -1 : now - last; const bool snap = dt < 0 || dt > 2000000; const double fast = snap || gs.growMs <= 0 ? 1 : 1 - std::exp(-dt / (gs.growMs * 1000.0)), slow = snap || gs.shrinkMs <= 0 ? 1 : 1 - std::exp(-dt / (gs.shrinkMs * 1000.0)); last = now;
    for (int k = 0; k < boxes; k++) {
        const int s = shown[k]; const double room = std::max((most[s] - (gs.zero ? 0 : least_[s])) * 0.05, gs.zero ? 0 : 0.5), hi = std::max(most[s] + room, gs.zero ? 1 : least_[s] + 1), lo = gs.zero ? 0 : least_[s] - room;
        top[s] += (hi - top[s]) * (hi > top[s] ? fast : slow); bottom[s] += (lo - bottom[s]) * (lo < bottom[s] ? fast : slow); if (top[s] < bottom[s] + 1) top[s] = bottom[s] + 1;
        // (the highest value's line rises at once, and comes down once the values stayed under it for a second)
        if (snap || now < heldAt[s] || most[s] >= held[s] || now - heldAt[s] > 1000000) { held[s] = most[s]; heldAt[s] = now; }
    }
    // --- the round values beside each plot, first: the widest sets the room for them
    std::vector<Text> marks[3]; Text peak[3]; bool peaks[3] = {}; float widest = 0;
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
    const bool left = gs.corner & 1, low = gs.corner & 2, after = gs.scale && left; const int side = gs.scale ? (int)std::ceil(widest) + pad : 0, cx = std::min(w, cols + pad * 2 + side), x = left ? 0 : w - cx;
    int y = low ? roundf_(std::max((float)cy, std::min(floor, (float)std::max(cy, h))) - beside) - cy * boxes : roundf_(beside);
    for (int k = 0; k < boxes; k++, y += cy) {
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
        const std::string t = std::string(SHORT[s]) + " " + value(vs[cols - 1], 2, s); texts.push_back({ t, gs.right[s] ? x0 + cols - ruler(t, (float)font) : x0, (float)(y + pad / 2), (float)font, gs.color[s] });
        for (const Text &m : marks[k]) write(m, gs.scale, after, x0, y0, cols, pad, thick, font, y + cy);
        if (peaks[k]) write(peak[k], gs.scale, after, x0, y0, cols, pad, thick, font, y + cy);
    }
}
void Graphs::write(const Text &m, bool scale, bool after, int x0, int y0, int cols, int pad, int thick, int font, int end) {
    const float wide = ruler(m.s, (float)font), high = font + 2.f, at = y0 + m.y;
    if (scale) texts.push_back({ m.s, after ? (float)(x0 + cols + pad) : x0 - pad - wide, std::max((float)(y0 - pad), std::min(end - high, at - high / 2)), (float)font, m.rgb });
    else texts.push_back({ m.s, (float)(x0 + pad), at - thick - high >= y0 ? at - thick - high : at + thick, (float)font, m.rgb });
}
