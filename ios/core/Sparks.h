// Sparks that fly where notes meet the keys, and the light of the keys that sound: the port of the Android app's player/Sparks.java.
#pragma once
#include "Trail.h"

struct SparkSettings { bool keys = false, sparks = false; double keyLight = 100, sparkAmount = 100, sparkSize = 100; };

/// Soft dots, to be added to the picture. Worked out from the song's time alone, so that a video gets the same as the screen.
class Sparks {
public:
    explicit Sparks(std::shared_ptr<Song> s);
    /// The dots: each a rectangle, brightest in its middle; its colour, and in the highest bits how bright.
    Mesh dots;
    /// For the flat view, in its pixels; after Scene::build.
    void flat(Scene &s, const ViewSettings &v, const SparkSettings &k, int64_t now);
    /// For the 3D view; after Trail::build.
    void deep(Trail &t, const std::vector<Tint> &tints, const SparkSettings &k, int64_t now);
    const std::shared_ptr<Song> song;
private:
    enum { STEP = 25000, KEEP = 32, LIFE = 30, MOST = 220 };        // (how long a moment is, in microseconds; how many are remembered, and how many a spark can last; about how many sparks a moment has at most)
    notes::Sight see; int64_t at[KEEP]; int look[KEEP][128]; bool fresh[KEEP][128];       // (by moment and key: the colour that sounds, -1: none; and whether its note began then)
    float x[128], w[128], unit = 0, line = 0, rx = 1, ry = 0, rz = 0, ux = 0, uy = 0, uz = 0; int first = 0, last = 0; bool level = true, upright = false;       // (r, u: the picture's right and up)
    void fill(int slot, int64_t b); void fly(const std::vector<Tint> &tints, const SparkSettings &k, int64_t now); void dot(float x, float y, float z, float a, float b, uint32_t rgb, float bright);
};
