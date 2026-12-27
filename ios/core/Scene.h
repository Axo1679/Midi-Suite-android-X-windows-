// PFAviz++'s picture as four-cornered shapes: the port of the Android app's player/Scene.java, Tint.java and Quads.java.
#pragma once
#include "Song.h"

/// One colour in the three shades Piano From Above draws it in (0xRRGGBB).
struct Tint {
    int primary, dark, veryDark;
    Tint(int rgb = 0, double d = 0.5, double vd = 0.2);
    static int rgb(int h, int s, int v);
    /// Piano From Above's 16 track colours, and more for longer palettes.
    static std::vector<int> palette(int n);
};
/// Shapes with a colour at each corner as the graphics chip takes it (ABGR), collected for one frame.
struct Quads {
    std::vector<float> xy; std::vector<uint32_t> abgr; int n = 0;
    void clear() { n = 0; }
    void add(const Quads &o);
    static uint32_t chip(int c) { return 0xFF000000u | (uint32_t)(c & 255) << 16 | (uint32_t)(c & 0xFF00) | (uint32_t)(c >> 16 & 255); }
    void quad(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, int c1, int c2, int c3, int c4) {
        if ((size_t)(n * 4 + 4) > abgr.size()) { abgr.resize(std::max<size_t>(16384, abgr.size() * 2)); xy.resize(abgr.size() * 2); }
        float *p = &xy[n * 8]; p[0] = x1; p[1] = y1; p[2] = x2; p[3] = y2; p[4] = x3; p[5] = y3; p[6] = x4; p[7] = y4;
        uint32_t *c = &abgr[n * 4]; c[0] = chip(c1); c[1] = chip(c2); c[2] = chip(c3); c[3] = chip(c4); n++;
    }
    /// Colours: top left, top right, bottom right, bottom left.
    void rect(float x, float y, float cx, float cy, int c1, int c2, int c3, int c4) { quad(x, y, x + cx, y, x + cx, y + cy, x, y + cy, c1, c2, c3, c4); }
    void rect(float x, float y, float cx, float cy, int c) { rect(x, y, cx, cy, c, c, c, c); }
};
struct ViewSettings {
    enum { ALL88, SONG, CUSTOM, ALL128 };
    int keys = ALL128, firstKey = 21, lastKey = 108; bool clean = true, lines = true, keyboard = true, flat = false, loopColors = false;
    int background = 0x303030, bar = 0x980A0D; std::vector<int> colors = Tint::palette(16); double noteSpeed = 0.06;
    template <class F> void each(F f) { f("keys", keys); f("firstKey", firstKey); f("lastKey", lastKey); f("clean", clean); f("lines", lines); f("keyboard", keyboard); f("flat", flat); f("loop", loopColors); f("bkg", background); f("bar", bar); f("colors", colors); f("noteSpeed", noteSpeed); }
};
/// A colour (its opacity in the highest bits, the rest times that) lighter by f 256ths, or darker below 0.
inline uint32_t shade(uint32_t c, int f) { const int a = (int)(c >> 24); uint32_t o = c & 0xFF000000u; for (int s = 0; s < 24; s += 8) { const int v = (int)(c >> s & 255); o |= (uint32_t)(f > 0 ? v + ((a - v) * f >> 8) : v * (256 + f) >> 8) << s; } return o; }
/// Threads that share out a frame's work, and into how many parts it is cut (some keys have more notes than others).
Crew &drawers();
const int PARTS = 12;

class Scene {
public:
    explicit Scene(std::shared_ptr<Song> s);
    /// unit: how many pixels lines and outlines count as one (SSAA's, drawn larger than it is shown).
    void build(Quads &q, const ViewSettings &v, int width, int height, int unit, int64_t timeUs);
    /// A colour for each of the notes'.
    const std::vector<Tint> &tints(const ViewSettings &v);
    /// Counts how often those have changed.
    int painted = 0;
    /// How glossy the notes look, 0 to 1.
    float gloss = 0;
    const std::shared_ptr<Song> &from() const { return song; }
    // (for Sparks, as they were in the last picture)
    int firstKey() const { return startNote; } int lastKey() const { return endNote; } float whiteWidth() const { return wcx; } float keyLine() const { return ny + ncy; } float above() const { return ncy; } float left(int k) const { return noteX(k); } float wide(int k) const; const Tint *sounding(int k) const { return lit[k]; }
private:
    struct Share { Quads q; std::vector<int> gap; std::vector<notes::Seen> found; notes::Sight see; };
    void globals(const ViewSettings &v, int64_t t); void background(Quads &q); void measures(Quads &q); void notes(Share &x, int k); void keys(Quads &q); void keysFlat(Quads &q); float noteX(int k) const;
    std::shared_ptr<Song> song; std::vector<Tint> tint; std::vector<int> tintsFor; bool tintsLoop = false; Tint bkg, red; int bkgFor = -1, redFor = -1;
    int w, h, startNote, endNote; float nx = 0, ny = 0, ncx, ncy, wcx, u = 1; int64_t now, span, rnd; bool clean, lines, flat; Share shares[PARTS]; const Tint *lit[129];
};
