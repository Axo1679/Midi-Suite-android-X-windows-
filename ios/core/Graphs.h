// PFAviz++'s graphs: the port of the Android app's player/Graphs.java.
#pragma once
#include "Song.h"

struct GraphSettings {
    enum { MANY = 16 };
    bool on = false, zero = true, scale = false, maxLine = false, show[MANY] = { true, true, true }, line[MANY] = {}, right[MANY] = {};
    /// place[i]: where series i goes, from the top. corner: 1 left, 2 bottom. Sizes in pixels as at 1080p.
    int place[MANY] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 }, color[MANY] = { 0x50A0FF, 0xFFB040, 0x60E080, 0xB080FF, 0x3060E0, 0xE07020, 0xA0A0C0, 0xF0F060, 0x40D0D0, 0xFF5050, 0xFF70C0, 0x90E030, 0xD060FF, 0xFF8060, 0xFFC0A0, 0xE0A080 }, corner = 1, spanMs = 1000, cx = 800, cy = 200, fontPx = 18, growMs = 60, shrinkMs = 60, maxColor = 0xFFFF00;
    template <class F> void each(F f) {
        f("on", on); f("zero", zero); f("scale", scale); f("maxLine", maxLine);
        for (int i = 0; i < MANY; i++) { const std::string n = std::to_string(i); f(("show" + n).c_str(), show[i]); f(("line" + n).c_str(), line[i]); f(("right" + n).c_str(), right[i]); f(("place" + n).c_str(), place[i]); f(("color" + n).c_str(), color[i]); }
        f("corner", corner); f("span", spanMs); f("cx", cx); f("cy", cy); f("font", fontPx); f("grow", growMs); f("shrink", shrinkMs); f("maxColor", maxColor);
    }
    /// Damaged values back to ones that work.
    void fix();
};
class Graphs {
public:
    enum { NPS, POLYPHONY, TEMPO, PASSED, MAX_NPS, MAX_POLY, CC, FPS, BUFFER, DEGRADED, VOICES, LOAD, GPU, CPU_HEAT, GPU_HEAT, HEAT, SERIES };       // (CPU_HEAT and GPU_HEAT are Android's and Windows'; HEAT is 0 to 3 here)
    static const char *const NAMES[SERIES];
    /// The last moments of what is only known while playing: a value of each series from FPS on, NAN where nobody tells it. Its time stands still in a pause.
    class Live {
        enum { MANY = 1 << 14 }; std::vector<float> v[SERIES - FPS]; std::vector<double> at; int n = 0, end = 0; double clock = 0, was = 0; std::mutex lock;
    public:
        void clear() { std::lock_guard<std::mutex> l(lock); n = end = 0; clock = was = 0; }
        void add(double now, const double *values);
        /// The pause between the last value and the next one doesn't count.
        void pause() { std::lock_guard<std::mutex> l(lock); was = 0; }
        /// A series over the last span seconds, one value for each of to's places. Gives whether the last one is known.
        bool read(int series, double span, std::vector<double> &to);
    };
    /// Null: those series are left out, as in a video.
    Live *live = nullptr;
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
    Ruler ruler; double top[SERIES] = {}, bottom[SERIES] = {}, held[SERIES] = {}, most[SERIES], least_[SERIES]; int64_t heldAt[SERIES] = {}, last = INT64_MIN; std::vector<double> v[SERIES]; int plot = 0;
};
