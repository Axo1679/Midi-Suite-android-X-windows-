// Draws a frame with the processor alone, the same picture as Painter's: the port of the Android app's Soft.java. The drawing itself is in Raster.h.
#pragma once
#include "Settings.h"

class Soft {
public:
    explicit Soft(const u8 *aura) : ring(aura, aura + 64 * 64) {}
    /// As Painter's frame; into pix, red, green, blue, opacity, the top row first. used: how many pixels across there were for one.
    void frame(int w, int h, Scene *s, Trail *t, const Song *song, int64_t time, float density, const Settings &set, int ssaa, Graphs &graphs, bool own = true);
    void picture(int w, int h, const u8 *rgba) { photo.assign((const uint32_t *)rgba, (const uint32_t *)rgba + (size_t)w * h); photoW = w; photoH = h; }
    std::vector<uint32_t> pix; int used = 1;
private:
    void view(int w, int h, bool space, Scene *s, Trail *t, const Song *song, int64_t time, const Settings &set, int ssaa, const Graphs *plots); std::vector<uint32_t> whole;
    void band(int i, int bands, int w, int h, int n, Trail *t, bool flat, const Settings &set, const Graphs *plots);
    std::vector<u8> ring; std::vector<uint32_t> photo, under; int photoW = 0, photoH = 0; Quads q; std::shared_ptr<const std::vector<uint32_t>> skin; std::vector<float> xy; std::vector<uint32_t> col;
};
