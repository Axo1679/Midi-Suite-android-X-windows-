// PFAviz++'s graphs: the port of the Android app's player/Graphs.java.
#pragma once
#include "Song.h"

struct GraphSettings {
    bool on = false, zero = true, scale = false, maxLine = false, show[3] = { true, true, true }, line[3] = {}, right[3] = {};
    /// place[i]: where series i goes, from the top. corner: 1 left, 2 bottom. Sizes in pixels as at 1080p.
    int place[3] = { 0, 1, 2 }, color[3] = { 0x50A0FF, 0xFFB040, 0x60E080 }, corner = 1, spanMs = 1000, cx = 800, cy = 200, fontPx = 18, growMs = 60, shrinkMs = 60, maxColor = 0xFFFF00;
    template <class F> void each(F f) {
        f("on", on); f("zero", zero); f("scale", scale); f("maxLine", maxLine);
        for (int i = 0; i < 3; i++) { const std::string n = std::to_string(i); f(("show" + n).c_str(), show[i]); f(("line" + n).c_str(), line[i]); f(("right" + n).c_str(), right[i]); f(("place" + n).c_str(), place[i]); f(("color" + n).c_str(), color[i]); }
        f("corner", corner); f("span", spanMs); f("cx", cx); f("cy", cy); f("font", fontPx); f("grow", growMs); f("shrink", shrinkMs); f("maxColor", maxColor);
    }
    /// Damaged values back to ones that work.
    void fix();
};
class Graphs {
public:
    enum { NPS, POLYPHONY, TEMPO, SERIES };
    static const char *const NAMES[3];
    typedef std::function<float(const std::string &s, float px)> Ruler;
    struct Text { std::string s; float x = 0, y = 0, px = 0; int rgb = 0; };      // (y: its line's top)
    explicit Graphs(Ruler r) : ruler(std::move(r)) {}
    /// The graphs at a time in a w x h picture whose keyboard begins at floor; beside: the height of the stats box in the same corner, or 0; least: the smallest letters; back: a dark box behind each.
    void build(const GraphSettings &gs, const Song &song, int64_t now, int w, int h, float floor, float beside, float least, bool back);
    /// The rects, four numbers each, and their colours, 0xAARRGGBB.
    std::vector<float> rect; std::vector<uint32_t> argb; std::vector<Text> texts;
private:
    void box(float x, float y, float w, float h, uint32_t c) { rect.insert(rect.end(), { x, y, w, h }); argb.push_back(c); }
    int yOf(int s, double v) const; void write(const Text &m, bool scale, bool after, int x0, int y0, int cols, int pad, int thick, int font, int end);
    Ruler ruler; double top[3] = {}, bottom[3] = {}, held[3] = {}, most[3], least_[3]; int64_t heldAt[3] = {}, last = INT64_MIN; std::vector<double> v[3]; int plot = 0;
};
