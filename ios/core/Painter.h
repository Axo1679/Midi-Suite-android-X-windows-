// Draws a frame with OpenGL ES 2, on one thread with its context: the port of the Android app's Painter.java.
// With SSAA the PFA or 3D view is drawn n times as wide and high off the screen, and each pixel is the mean of its n x n.
#pragma once
#include "Settings.h"

class Painter {
public:
    static const int MOST = 4;
    /// aura: the glow's picture, 64 x 64 bytes. For a context that is current.
    Painter(const u8 *aura, Graphs::Ruler r);
    ~Painter();
    /// One frame into the frame buffer target. Without a song: black. density: pixels to a point.
    void frame(unsigned target, int w, int h, Scene *s, Trail *t, const Song *song, int64_t time, float density, const Settings &set, int ssaa);
    /// What was used for the last frame: less than asked for where the graphics chip can't.
    int used = 1;
    /// How many pixels across there really are for one: used, or less where the graphics chip has no room for that many.
    double finer = 1; int most = 0;       // (most: a limit of our own to a picture's size, for tests)
    /// The same picture as frame, but off the screen: to have all ready, and for more pictures than the screen can show.
    void unseen(int w, int h, Scene *s, Trail *t, const Song *song, int64_t time, float density, const Settings &set, int ssaa);
    Graphs graphs;
    /// The user's picture behind the 3D view, red, green, blue, opacity, the top row first; none: w 0.
    void picture(int w, int h, const u8 *rgba);
    /// A picture off the screen into memory, blue, green, red, opacity, the top row first, stride bytes a row, as a video wants it.
    bool grab(u8 *to, size_t stride, int w, int h, Scene *s, Trail *t, const Song *song, int64_t time, float density, const Settings &set, int ssaa);
private:
    unsigned photo = 0, photoProg = 0, free_ = 0; std::vector<u8> row; int photoW = 0, photoH = 0; void behind(int w, int h, float light); void sheet(unsigned p, unsigned texture, float x, float y0, float y1);
    struct Buf { int w = 0, h = 0; unsigned id = 0, texture = 0, depth = 0; bool make(int w, int h); void free(); } big, spare;
    void quads(int w, int h); void plots(int w, int h); void mean(int n); void shrink(double f); int room = 0; void trail(Trail &t, const Settings &set, int w, int h, int64_t time); void glow(Trail &t, float strength); void mesh(const Mesh &m, const float *camera, float strength);
    unsigned program(const char *vertex, const char *fragment); std::vector<unsigned> programs;
    Quads q; std::vector<float> xy; std::vector<uint32_t> col; std::vector<uint16_t> idx; std::vector<float> uv; int limW = 0, limH = 0, lim = 0; unsigned prog, boxes[MOST + 1] = {}, solid, lit, ring;
};
