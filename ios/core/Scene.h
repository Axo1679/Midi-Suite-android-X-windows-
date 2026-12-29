// PFAviz++'s picture as four-cornered shapes: the port of the Android app's player/Scene.java, Tint.java and Quads.java.
#pragma once
#include "Skin.h"
#include "Song.h"
#include "Syn.h"
class Falling;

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
    std::vector<float> xy; std::vector<uint32_t> abgr; int n = 0, idle = 0;
    /// With a skin the shapes have pictures: where each corner lies in it.
    const Skin *skin = nullptr; std::vector<float> uv; float whiteU = 0, whiteV = 0; int plain = 0;       // (plain: how many of the first ones have no picture)
    void clear() { n = 0; } void clear(const Skin *s) {
        // (what one full moment needed is given back when little of it has been used for a while)
        if ((size_t)n * 8 * 8 > xy.size() || xy.size() <= 8 * 16384) idle = 0; else if (++idle >= 240) { idle = 0; const size_t k = xy.size() / 8 / 8; std::vector<float>(k * 8).swap(xy); std::vector<uint32_t>(k * 4).swap(abgr); std::vector<float>().swap(uv); }
        n = 0; skin = s; if (!s && uv.capacity()) std::vector<float>().swap(uv); if (s) { uv.resize(xy.size()); whiteU = (s->at[0] + s->at[2] / 2) / (float)s->w; whiteV = (s->at[1] + s->at[3] / 2) / (float)s->h; } }
    void add(const Quads &o);
    /// A corner's colour as the chip takes it. Its opacity says how a picture is coloured and how solid it is: 255 to 192 times the colour, 128 as light, 0 to 63 by Skin::HARD (see falling::clear).
    static uint32_t chip(int c) { const uint32_t how = (uint32_t)c >> 24 & 3, t = (uint32_t)c >> 26; return (how == 1 ? t : how == 2 ? 128u : 255u - t) << 24 | (uint32_t)(c & 255) << 16 | (uint32_t)(c & 0xFF00) | (uint32_t)(c >> 16 & 255); }
    void quad(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, int c1, int c2, int c3, int c4) {
        if ((size_t)(n * 4 + 4) > abgr.size()) { abgr.resize(std::max<size_t>(16384, abgr.size() * 2)); xy.resize(abgr.size() * 2); if (skin) uv.resize(xy.size()); }
        float *p = &xy[n * 8]; p[0] = x1; p[1] = y1; p[2] = x2; p[3] = y2; p[4] = x3; p[5] = y3; p[6] = x4; p[7] = y4;
        uint32_t *c = &abgr[n * 4]; c[0] = chip(c1); c[1] = chip(c2); c[2] = chip(c3); c[3] = chip(c4);
        if (skin) { float *o = &uv[n * 8]; for (int k = 0; k < 8; k += 2) { o[k] = whiteU; o[k + 1] = whiteV; } }
        n++;
    }
    /// Picture k of the skin, upright, in the size that comes closest to px pixels of its width (or height: tall); flip: upside down.
    void picture(int k, float x, float y, float cx, float cy, int c, float px, bool tall, bool flip) { cut(k, x, y, cx, cy, c, c, px, tall, 0, flip ? 1.f : 0.f, 1, flip ? 0.f : 1.f); }
    /// Of picture k what lies from u0, v0 to u1, v1 (0 to 1 is all of it); l, r: its colours at the left and right.
    void cut(int k, float x, float y, float cx, float cy, int l, int r, float px, bool tall, float u0, float v0, float u1, float v1) { rect(x, y, cx, cy, l, r, r, l); from(k, px, tall, u0, v0, u1, v1); }
    /// All of picture k around x, y: a is half its width and b half its height, in any direction.
    void turned(int k, float x, float y, float ax, float ay, float bx, float by, int c, float px) { quad(x - ax - bx, y - ay - by, x + ax - bx, y + ay - by, x + ax + bx, y + ay + by, x - ax + bx, y - ay + by, c, c, c, c); from(k, px, false, 0, 0, 1, 1); }
    void from(int k, float px, bool tall, float u0, float v0, float u1, float v1) {
        const int16_t *o = &skin->at[(size_t)k * skin->sizes * 4]; for (int i = 1; i < skin->sizes && o[4 + (tall ? 3 : 2)] >= px; i++) o += 4;
        const float x = o[0], y = o[1], w = o[2], h = o[3], a = (x + w * u0) / skin->w, b = (x + w * u1) / skin->w, d = (y + h * v0) / skin->h, f = (y + h * v1) / skin->h, at[] = { a, d, b, d, b, f, a, f }; memcpy(&uv[(size_t)(n - 1) * 8], at, sizeof at);
    }
    /// Colours: top left, top right, bottom right, bottom left.
    void rect(float x, float y, float cx, float cy, int c1, int c2, int c3, int c4) { quad(x, y, x + cx, y, x + cx, y + cy, x, y + cy, c1, c2, c3, c4); }
    void rect(float x, float y, float cx, float cy, int c) { rect(x, y, cx, cy, c, c, c, c); }
};
struct ViewSettings {
    enum { ALL88, SONG, CUSTOM, ALL128 };
    int keys = ALL128, firstKey = 21, lastKey = 108; bool clean = true, lines = true, keyboard = true, flat = false, falling = false, neon = false, loopColors = false, ticks = false;       // (ticks: notes move with the song's beats and not with its time)
    int background = 0x303030, bar = 0x980A0D; std::vector<int> colors = Tint::palette(16); double noteSpeed = 0.06; Syn syn;       // (falling: as MidiX's Synthesia renderers, neon: its neon one; both as syn says)
    template <class F> void each(F f) { f("keys", keys); f("firstKey", firstKey); f("lastKey", lastKey); f("clean", clean); f("lines", lines); f("keyboard", keyboard); f("flat", flat); f("falling", falling); f("neon", neon); f("loop", loopColors); f("ticks", ticks); f("bkg", background); f("bar", bar); f("colors", colors); f("noteSpeed", noteSpeed); f("syn", syn); }
};
/// A colour (its opacity in the highest bits, the rest times that) lighter by f 256ths, or darker below 0.
inline uint32_t shade(uint32_t c, int f) { const int a = (int)(c >> 24); uint32_t o = c & 0xFF000000u; for (int s = 0; s < 24; s += 8) { const int v = (int)(c >> s & 255); o |= (uint32_t)(f > 0 ? v + ((a - v) * f >> 8) : v * (256 + f) >> 8) << s; } return o; }
/// Tick based note timing: a song's time measured by its beats, so that a beat is always as long on the screen and the notes go faster where the tempo does. It is given in microseconds too, such that both
/// are the same at the tempo the song is in for longest.
struct Beat {
    /// Null where it comes to the same as the time itself: one tempo, or none.
    static std::shared_ptr<const Beat> of(const std::shared_ptr<Song> &s);
    /// Where that time of the song is, measured in beats; and the time that lies there.
    int64_t at(int64_t us) const; int64_t back(double v) const;
    const Song *s = nullptr; double base = 1; int first = 0;
};
/// Threads that share out a frame's work, and into how many parts it is cut (some keys have more notes than others).
Crew &drawers();
const int PARTS = 12;

class Scene {
public:
    explicit Scene(std::shared_ptr<Song> s); ~Scene();
    /// For the particle systems, whose steps follow on one another: a picture that is not drawn by this one.
    void follow(const ViewSettings &v, int width, int height, int64_t timeUs);
    /// unit: how many pixels lines and outlines count as one (SSAA's, drawn larger than it is shown).
    void build(Quads &q, const ViewSettings &v, int width, int height, int unit, int64_t timeUs);
    /// A colour for each of the notes'.
    const std::vector<Tint> &tints(const ViewSettings &v);
    /// The song's beats where the notes are to move by them, or null.
    const Beat *beat(const ViewSettings &v) { if (!v.ticks) return nullptr; if (!asked) { beats = Beat::of(song); asked = true; } return beats.get(); }
    /// Counts how often those have changed.
    int painted = 0;
    /// How glossy the notes look, 0 to 1.
    float gloss = 0;
    const std::shared_ptr<Song> &from() const { return song; }
    // (for Sparks, as they were in the last picture)
    int firstKey() const { return startNote; } int lastKey() const { return endNote; } float whiteWidth() const { return wcx; } float keyLine() const { return ny + ncy; } float above() const { return ncy; } float left(int k) const { return noteX(k); } float wide(int k) const; const Tint *sounding(int k) const { return lit[k]; }
private:
    int under = 0;      // (how many rows below the keys notes are looked for as well: those that are drawn shorter let others be seen that begin there)
    std::shared_ptr<const Beat> beats; bool asked = false; const Beat *by = nullptr; std::vector<int64_t> rowAt; int64_t until = 0;      // (by: with tick based timing. rowAt: when each row of the picture begins then; until: when the picture's upper end is)
    int64_t at(int t) const { const int64_t us = t * (int64_t)song->unit; return by ? by->at(us) : us; }        // (where a note's start or end lies, in microseconds of time or of beats)
    struct Share { Quads q; int seen = 0; std::vector<float> ends; std::vector<int> keys, hues; std::vector<int> gap; std::vector<notes::Seen> found; notes::Sight see; };
    void globals(const ViewSettings &v, int64_t t); void background(Quads &q); void measures(Quads &q); void notes(Share &x, int k); void keys(Quads &q); void keysFlat(Quads &q); float noteX(int k) const;
    std::shared_ptr<Song> song; std::vector<Tint> tint; std::vector<int> tintsFor; bool tintsLoop = false; Tint bkg, red; int bkgFor = -1, redFor = -1;
    int w, h, startNote, endNote; float nx = 0, ny = 0, ncx, ncy, wcx, u = 1; int64_t now, span, rnd; bool clean, lines, flat, falling, neon, ticks = false, seen = false; std::unique_ptr<Falling> fall; float slim = 0.65f; int file = 0, behind = 0; std::unique_ptr<Quads> passing;      // (slim: a black key's width; file: which of the Synthesia view's keyboards)
    Share shares[PARTS]; const Tint *lit[129];
};
