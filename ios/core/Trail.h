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
    /// For the effects: where the camera is, as (across, over the notes' plane, along the song); how far notes are shown, before and behind the keys; how thick they are.
    float eye[3] = {}, reach = 1, behind = 0, thick = 0; bool vertical = false;
    /// The light of the sounding keys, 32 colours from the first key to the last. False: there is none.
    bool lights(u8 *rgba) const;
    /// The glow goes behind the keys, or over them.
    bool auraFirst = false;
private:
    /// A note that sounds: it is brighter, over its whole length.
    struct Glow { int start, color; float shade; };
    struct Lane { std::vector<Glow> glow; std::vector<int> next; std::vector<float> bins; NoteView see; int root(int i) { while (next[i] != i) { next[i] = next[next[i]]; i = next[i]; } return i; } };
    void places(bool same); int row(double z) const { return (int)std::floor(rowK * std::atan((z + rowS) / rowH)); }
    void playing(int k, int64_t now, int steps, const TrailSettings &s, const std::vector<Tint> &t); void cull(Lane &l, int k, int from, int to); void glows(const TrailSettings &s); void keyboard(const TrailSettings &s);
    void lane(int part, int k, int64_t now, double unit, double zBack, double zFar, const TrailSettings &s, const std::vector<Tint> &t, float camX, bool sides); void face(Mesh &m, const float *p, uint32_t col) const;
    std::shared_ptr<Song> song; Scene *scene; NoteView see; Lane lanes[PARTS];
    int first = 0, last = 128; float x0[257], wd[257], radius = 0; double press[257] = {}, glow[257] = {}; float left[257 * 3] = {}, right[257 * 3] = {}; bool lit[257] = {}; int64_t before = INT64_MIN; double owed = 0;
    /// What a part of the song's time looks like on one key: how much of it is notes, and the one on top (its start, its colour).
    struct Row { float cover; int32_t start; int color; };
    /// The far rows stay what they are from frame to frame, so each is worked out once, 32 at a time, and kept until others need its place. By key and by how long a row is (1 << level).
    struct Shelf { std::vector<int64_t> tag; std::vector<Row> row; };
    Shelf shelf[257][40]; struct Run { int at, count, level; int64_t first; }; std::vector<Run> runs;       // (runs: the far rows of this frame, by length)
    int kept[257]; std::vector<Note> keep[257]; std::vector<Row> far[257];      // (by key: the notes to draw; the far rows)
    void fill(Lane &l, int k, int level, int64_t tile, Row *to);
    double rowK = 1, rowH = 1, rowS = 0; int row0 = 0, rows = 0; std::vector<int64_t> rowAt;
    /// Single notes would be rough and flicker as they move past the pixels, wherever a pixel is not much smaller than they are. So from just behind the keys on (this row) the rows are parts of
    /// the song's time instead, the same ones in every frame: 4 to a bin that is about as deep as a pixel, and a bin's colour is the mean of its rows'. -1: none.
    int far_ = -1; double zEdge = 0;
    double deep(double z, double unit) const { const double a = (z + rowS) / rowH; return unit / song->unit * rowH * (1 + a * a) / rowK; }      // (how much of the song one row is at z)
    void distance(int k, Lane &l, Mesh &m, int64_t now, double unit, double zFar, const TrailSettings &s, const std::vector<Tint> &t, float camX, bool sides, float xa, float xb);
};
