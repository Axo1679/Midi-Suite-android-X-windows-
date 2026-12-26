// The 3D view, MIDITrail++'s as a Zenith plugin draws it: the port of the Android app's player/Trail.java.
#pragma once
#include "Scene.h"

/// Render.cs's settings; angles in degrees.
struct TrailSettings {
    bool on = false; double fov = 60, offsetX = 0.4, offsetY = 0.5, offsetZ = 0, angle = 32.08, turn = 0, spin = 0, distance = 14, back = 0.2;
    bool vertical = false, box = false, lightShade = false, tilt = true, velocity = false, clip = false, sameWidth = true, changeSize = false, changeTint = true, aura = true; double down = 0.6, up = 0.2, noteWidth = 1, auraStrength = 2, auraRadius = 1, picLight = 70;
    static const char *const PRESETS[6]; void preset(int i);
    template <class F> void each(F f) { f("on", on); f("fov", fov); f("x", offsetX); f("y", offsetY); f("z", offsetZ); f("angle", angle); f("turn", turn); f("spin", spin); f("distance", distance); f("back", back); f("vertical", vertical); f("box", box); f("lightShade", lightShade);
        f("tilt", tilt); f("velocity", velocity); f("clip", clip); f("sameWidth", sameWidth); f("changeSize", changeSize); f("changeTint", changeTint); f("aura", aura); f("down", down); f("up", up); f("noteWidth", noteWidth); f("auraStrength", auraStrength); f("auraRadius", auraRadius); f("picLight", picLight); }
};
/// Four-cornered faces in space, each corner's colour as the graphics chip takes it (ABGR).
struct Mesh { std::vector<float> xyz; std::vector<uint32_t> abgr; int n = 0; void room() { if ((size_t)(n * 4 + 4) > abgr.size()) { abgr.resize(std::max<size_t>(8192, abgr.size() * 2)); xyz.resize(abgr.size() * 3); } } void corner(int c, float x, float y, float z, uint32_t col) { float *p = &xyz[(n * 4 + c) * 3]; p[0] = x; p[1] = y; p[2] = z; abgr[n * 4 + c] = col; } };

class Trail {
public:
    Trail(std::shared_ptr<Song> s, Scene *c);
    void build(const TrailSettings &s, const ViewSettings &v, int w, int h, int64_t now);
    /// The notes, in parts to be drawn one after another.
    Mesh notes[PARTS], aura, keys;
    /// The camera; for OpenGL as it is.
    float camera[16];
    /// The glow goes behind the keys, or over them.
    bool auraFirst = false;
private:
    struct Lane { std::vector<int> next; std::vector<float> bins; NoteView see; int root(int i) { while (next[i] != i) { next[i] = next[next[i]]; i = next[i]; } return i; } };
    void places(bool same); int row(double z) const { return (int)std::floor(rowK * std::atan((z + rowS) / rowH)); }
    void playing(int k, int64_t now, int steps, const TrailSettings &s, const std::vector<Tint> &t); void cull(Lane &l, int k, int from, int to); void glows(const TrailSettings &s); void keyboard(const TrailSettings &s);
    void lane(int part, int k, int64_t now, double unit, double zBack, double zFar, const TrailSettings &s, const std::vector<Tint> &t, float camX, bool sides); void face(Mesh &m, const float *p, uint32_t col) const;
    std::shared_ptr<Song> song; Scene *scene; NoteView see; Lane lanes[PARTS];
    int first = 0, last = 128; float x0[257], wd[257], radius = 0; double press[257] = {}, glow[257] = {}; float left[257 * 3] = {}, right[257 * 3] = {}; bool lit[257] = {}, vertical = false; int64_t before = INT64_MIN; double owed = 0;
    int kept[257]; std::vector<int64_t> keep[257], who[257]; std::vector<float> cover[257];      // (by key: the notes to draw; of the far rows the note on top, and how much of the row is notes)
    double rowK = 1, rowH = 1, rowS = 0; int row0 = 0, rows = 0; std::vector<int64_t> rowAt;
    /// From this row on a pixel is as deep as notes are long, and drawing single notes would flicker as they move past the pixels. There the rows are parts of
    /// the song's time instead, the same ones in every frame: 4 to a bin that is about as deep as a pixel, and a bin's colour is the mean of its rows'. -1: none.
    int far_ = -1; double zEdge = 0;
    double deep(double z, double unit) const { const double a = (z + rowS) / rowH; return unit / song->unit * rowH * (1 + a * a) / rowK; }      // (how much of the song one row is at z)
    void distance(int k, Lane &l, Mesh &m, int64_t now, double unit, double zFar, const TrailSettings &s, const std::vector<Tint> &t, float camX, bool sides, float xa, float xb);
};
