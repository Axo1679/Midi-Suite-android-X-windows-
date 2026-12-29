// The 3D view, MIDITrail++'s as a Zenith plugin draws it: the port of the Android app's player/Trail.java.
#pragma once
#include "Scene.h"

/// Render.cs's settings; angles in degrees.
struct TrailSettings {
    bool on = false; double fov = 60, offsetX = 0.4, offsetY = 0.5, offsetZ = 0, angle = 32.08, turn = 0, spin = 0, distance = 14, back = 0.2;
    bool vertical = false, box = false, lightShade = false, tilt = true, velocity = false, clip = false, sameWidth = true, changeSize = false, changeTint = true, aura = true; double down = 0.6, up = 0.2, noteWidth = 1, auraStrength = 2, auraRadius = 1, picLight = 70, pfaLight = 45;
    static const char *const PRESETS[6]; void preset(int i);
    template <class F> void each(F f) { f("on", on); f("fov", fov); f("x", offsetX); f("y", offsetY); f("z", offsetZ); f("angle", angle); f("turn", turn); f("spin", spin); f("distance", distance); f("back", back); f("vertical", vertical); f("box", box); f("lightShade", lightShade);
        f("tilt", tilt); f("velocity", velocity); f("clip", clip); f("sameWidth", sameWidth); f("changeSize", changeSize); f("changeTint", changeTint); f("aura", aura); f("down", down); f("up", up); f("noteWidth", noteWidth); f("auraStrength", auraStrength); f("auraRadius", auraRadius); f("picLight", picLight); f("pfaLight", pfaLight); }
};
/// Four-cornered faces in space, each corner's colour as the graphics chip takes it (ABGR).
struct Mesh { std::vector<float> xyz; std::vector<uint32_t> abgr; int n = 0; void room() { if ((size_t)(n * 4 + 4) > abgr.size()) { abgr.resize(std::max<size_t>(8192, abgr.size() * 2)); xyz.resize(abgr.size() * 3); } } void corner(int c, float x, float y, float z, uint32_t col) { float *p = &xyz[(n * 4 + c) * 3]; p[0] = x; p[1] = y; p[2] = z; abgr[n * 4 + c] = col; } };

class Trail {
public:
    /// How glossy the notes look, 0 to 1.
    float gloss = 0;
    const std::shared_ptr<Song> &from() const { return song; }
    // (for Sparks, as they were in the last picture)
    int firstKey() const { return first; } int lastKey() const { return last; } float start(int k) const { return x0[k] - 0.5f; } float wide(int k) const { return wd[k]; }
    Trail(std::shared_ptr<Song> s, Scene *c);
    void build(const TrailSettings &s, const ViewSettings &v, int w, int h, int64_t now);
    /// Another draws this frame: only the keys move on, as they would have.
    void follow(const TrailSettings &s, const ViewSettings &v, int64_t now);
    /// The notes, in parts to be drawn one after another.
    Mesh notes[PARTS], aura, keys;
    /// The camera; for OpenGL as it is.
    float camera[16];
    /// For the effects: where the camera is, as (across, over the notes' plane, along the song); how far notes are shown, before and behind the keys; how thick they are.
    float eye[3] = {}, reach = 1, behind = 0, thick = 0; bool vertical = false;
    /// The light of the sounding keys, 32 colours from the first key to the last. False: there is none.
    bool lights(u8 *rgba) const;
    /// The glow goes behind the keys, or over them.
    bool auraFirst = false;
    /// A note that sounds: it is brighter, over its whole length (up to z).
    struct Glow { int start, color; float shade; double z; };
private:
    struct Lane { std::vector<Glow> glow; std::vector<int> gap; std::vector<uint32_t> bins; notes::Sight see; };
    void shown(const ViewSettings &v); int steps(int64_t now);
    /// With tick based timing the song's beats, or null; and where this frame is in them. pos: how far away a time of the song is, in keyboards' widths; when: what is so far away.
    const Beat *beat = nullptr; double vis = 0, each = 1; double pos(int64_t t, int64_t now) const { return beat ? (beat->at(t * song->unit) - vis) / each : (t * (double)song->unit - now) / each; } double when(double z, int64_t now) const { return beat ? (double)beat->back(vis + z * each) : now + z * each; }
    double most = 0;       // (how long a gap between notes that all but touch may be to be closed: a part of the picture's height, or a finer screen would show more black lines)
    double pixel(double z) const { const double a = (z + rowS) / rowH; return rowH * (1 + a * a) / rowK; }
    void places(bool same); int row(double z) const { return (int)std::floor(rowK * std::atan((z + rowS) / rowH)); }
    void playing(int k, int64_t now, int steps, const TrailSettings &s, const std::vector<Tint> &t); void cull(Lane &l, int k, int from, int to, const TrailSettings &s, const std::vector<Tint> &t); void glows(const TrailSettings &s); void keyboard(const TrailSettings &s);
    void lane(int part, int k, int64_t now, double unit, double zBack, double zFar, const TrailSettings &s, const std::vector<Tint> &t, float camX, bool sides); void face(Mesh &m, const float *p, uint32_t col) const;
    std::shared_ptr<Song> song; Scene *scene; notes::Sight see; Lane lanes[PARTS];
    int first = 0, last = 128; float x0[257], wd[257], radius = 0; double press[257] = {}, glow[257] = {}; float left[257 * 3] = {}, right[257 * 3] = {}; bool lit[257] = {}; int64_t before = INT64_MIN; double owed = 0;
    typedef notes::Row Row;
    /// The far rows stay what they are from frame to frame, so each is worked out once, 32 at a time, and kept until others need its place. By key and by how long a row is (1 << level).
    /// (bin: what 4 rows look like together, as the strips show them: 8 tops and 8 sides for each 32 rows; the part of it that is notes, and colours times that)
    struct Shelf { int level = -1; std::vector<int64_t> tag; std::vector<Row> row; std::vector<uint32_t> bin; };
public:
    /// Gives back what it has ready for its next picture. (while none is made)
    void less() { for (auto &l : shelf) for (Shelf &x : l) x = Shelf(); for (auto &l : close_) for (auto &x : l) x.reset(); for (int k = 0; k < 257; k++) { more[k].clear(); std::vector<notes::Seen>().swap(keep[k]); std::vector<Seg>().swap(far[k]); kept[k] = 0; } }
private:
    Shelf shelf[257][40]; std::map<int, Shelf> more[257]; struct Run { int at, count, level; int64_t first; }; std::vector<Run> runs;       // (runs: the far rows of this frame, by length; more: by run, for a length that comes again after another one, as where the tempo changes)
    int lighter = 0, darker = 0, deeper = 0; void round(uint32_t *c, bool side) const;
    bool full(uint32_t c, int i) const; void close(uint32_t *B, int n, int k, int64_t now);
    struct Close { std::vector<int64_t> tag; std::vector<Row> row; }; std::unique_ptr<Close> close_[257][40]; void between(int k, Lane &l, Mesh &m, int64_t now, int n, const TrailSettings &s, const std::vector<Tint> &t, float camX, bool sides, float xa, float xb);       // (by key and level, for the rows of the single notes)
    int kept[257]; std::vector<notes::Seen> keep[257]; struct Seg { const Row *row; const uint32_t *bin; int at, n; }; std::vector<Seg> far[257];      // (by key: the notes to draw; the far bins, n of them from number at on, where they lie on the shelf)
    int tintsAt = -1; bool lightAt = false; std::vector<float> mid, faint_;     // (what the bins' colours were made with; where the middle of each bin is, and how much of it is left at the far end)
    double rowK = 1, rowH = 1, rowS = 0; int row0 = 0, rows = 0; std::vector<int64_t> rowAt;
    /// Single notes would be rough and flicker as they move past the pixels, wherever a pixel is not much smaller than they are. So from just behind the keys on (this row) the rows are parts of
    /// the song's time instead, the same ones in every frame: 4 to a bin that is about as deep as a pixel, and a bin's colour is the mean of its rows'. -1: none.
    int far_ = -1; double zEdge = 0;
    double deep(double z, double unit) const { const double a = (z + rowS) / rowH; return unit / song->unit * rowH * (1 + a * a) / rowK; }      // (how much of the song one row is at z)
    void distance(int k, Lane &l, Mesh &m, int64_t now, double unit, double zFar, const TrailSettings &s, const std::vector<Tint> &t, float camX, bool sides, float xa, float xb);
};
