// Draws a frame with OpenGL ES 2, on one thread with its context: the port of the Android app's Painter.java.
// With SSAA the PFA or 3D view is drawn n times as wide and high off the screen, and each pixel is the mean of its n x n.
#pragma once
#include "Early.h"
#include "Soft.h"

class Painter {
public:
    static const int MOST = 4;
    /// aura: the glow's picture, 64 x 64 bytes. For a context that is current.
    Painter(const u8 *aura, Graphs::Ruler r);
    ~Painter();
    /// One frame into the frame buffer target. Without a song: black. density: pixels to a point.
    void frame(unsigned target, int w, int h, Scene *s, Trail *t, const Song *song, int64_t time, float density, const Settings &set, int ssaa, Early::Shot *early = nullptr);        // (early: what the processor has to do for this picture, done already)
    /// What was used for the last frame: less than asked for where the graphics chip can't.
    /// What a picture for the anti-aliasing may take at most, in bytes.
    int64_t band = 128LL << 20;
    int used = 1, flatUsed = 1;      // (flatUsed: in the flat view)
    /// Where both views are shown, each has the anti-aliasing that it is set to, up to what is asked for; else both have that.
    bool own = true;
    /// For devices that can't keep up. 0: all as it is set; 1: without the effects; 2 to 4: also drawn smaller than it is shown.
    int lean = 0;
    /// How many pixels across there really are for one: used, or less where the graphics chip has no room for that many.
    double finer = 1; int most = 0;       // (most: a limit of our own to a picture's size, for tests)
    /// The same picture as frame, but off the screen: to have all ready, and for more pictures than the screen can show.
    void unseen(int w, int h, Scene *s, Trail *t, const Song *song, int64_t time, float density, const Settings &set, int ssaa);
    Graphs graphs;
    /// When the graphics chip was first given something of the last frame to draw.
    double began = 0;
    /// The processor draws (Soft), and the graphics chip only shows what came of it.
    bool soft = false;
    /// The user's picture behind the 3D view, red, green, blue, opacity, the top row first; none: w 0.
    void picture(int w, int h, const u8 *rgba);
    /// A picture off the screen into memory, blue, green, red, opacity, the top row first, stride bytes a row, as a video wants it.
    bool grab(u8 *to, size_t stride, int w, int h, Scene *s, Trail *t, const Song *song, int64_t time, float density, const Settings &set, int ssaa);
    bool grab(u8 *to, size_t stride, int w, int h, Early::Shot &e, const Song *song, int64_t time, float density, const Settings &set, int ssaa) { early = &e; const bool ok = grab(to, stride, w, h, &e.scene, &e.trail, song, time, density, set, ssaa); early = nullptr; return ok; }
    /// For videos that stay with the graphics chip: a picture off the screen; then the same, turned as videos have it (the top row first), into the frame buffer target, with what is to lie over it.
    bool hidden(int w, int h, Early::Shot &e, const Song *song, int64_t time, float density, const Settings &set, int ssaa);
    struct Lay { unsigned texture; int x, y, w, h; };       // (its colours times their opacity, the top row first)
    void send(unsigned target, int w, int h, const std::vector<Lay> &over);
private:
    unsigned laid = 0; Early::Shot *early = nullptr;
    // --- the effects (Shine.cpp)
    std::unique_ptr<Sparks> flying[2]; Sparks &sparks(int i, const std::shared_ptr<Song> &s); unsigned dotProg = 0; void dots(const Mesh &d, const float *m);
    struct Shine; std::shared_ptr<Shine> shine; void rays(Trail &t, const Settings &set, int w, int h); void blend(unsigned texture); void after(unsigned target, unsigned texture, int x, int y, int w, int h, const LookSettings &s);
    Soft hand; unsigned shown = 0, showProg = 0;
    unsigned photo = 0, photoProg = 0, free_ = 0; std::vector<u8> row; int photoW = 0, photoH = 0; void behind(int w, int h, float light); void through(unsigned texture, float light); void sheet(unsigned p, unsigned texture, float x, float y0, float y1);
    struct Buf { int w = 0, h = 0; bool deep = false; unsigned id = 0, texture = 0, depth = 0; bool make(int w, int h, bool deep = true); void free(); } spare, under, low, bigs[2], plains[2];      // (of each view; plain: the picture before what is done with the whole of it)
    bool skin(const Skin &s); unsigned skinProg = 0, skinTexture = 0; const Skin *skinOf = nullptr;      // (the Synthesia view's pictures)
    void quads(int w, int h, const Quads &q); void quads(int w, int h, const Quads &q, int from, int end, bool pictures); void plots(int w, int h); void view(int me, unsigned target, int X, int Y, int w, int h, bool space, bool part, Scene *s, Trail *t, const Song *song, int64_t time, const Settings &set, int ssaa, Early::Shot *early); void mean(int n, const Buf &big); void shrink(double f, const Buf &big); int room = 0, away = 0; void trail(Trail &t, const Settings &set); void glow(Trail &t, float strength); void mesh(const Mesh &m, const float *camera, float strength, float fade = 0);
    unsigned program(const char *vertex, const char *fragment); std::vector<unsigned> programs;
    Quads q; std::vector<float> xy; std::vector<uint32_t> col; std::vector<uint16_t> idx; std::vector<float> uv; int limW = 0, limH = 0, lim = 0; unsigned prog, boxes[MOST + 1] = {}, solid, lit, ring;
};
