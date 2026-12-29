// The pictures of MidiX's Synthesia renderers for Falling, each in several sizes on one large one, a file for each keyboard: see tools/skins.py, which makes them. Design and textures are MBMS's, MidiX is CTR495's: THIRD-PARTY.md.
// The same as the Android app's player/Skin.java.
#pragma once
#include "Base.h"
struct Skin {
    /// The numbers of the pictures: the white keys from C to B, one without black ones beside it, the same pressed, the black keys, the same pressed...
    enum { WHITE = 0, KEYS = 1, WHOLE = 8, DOWN = 8, BLACKS = 17, NOTE9 = 27, NOTE10 = 33, NOTEGLOW = 36, BAR = 39, SHADOW = 40, SHADOW_DOWN = 41, SHADOW_LARGE = 42, FLARE = 43, HAZE = 44, SPARK = 45, SPARK_ROUND = 46, FLAME = 47, DEBRIS = 48, CENTRED = 49, CIRCLE = 50, BLOB = 51, SQUARE = 52, SOFT = 53, RING = 54, RAYS = 55, BOLT = 56, GLASS = 57, CORE = 58, EDGE = 59, CORNER = 60, LETTERS = 61 };
    /// How a picture is coloured, over a colour's 24 bits: brighter than half gets lighter than the colour, darker gets darker; or it is light.
    enum { HARD = 1 << 24, LIGHT = 2 << 24 };
    /// The keyboards, whose files are synthesia-(name).bin: Synthesia 7, 8, 9, 9 with flat keys, Neon, Neon with flat keys.
    enum { S7, S8, S9, FLAT9, GLOW, FLATGLOW, FILES }; static const char *name(int i) { static const char *const N[] = { "7", "8", "9", "9a", "glow", "glowa" }; return N[i]; }
    /// Null where its file was not there.
    static const Skin *of(int i); static void add(int i, const u8 *file, size_t n);
    /// How high picture k is for its width.
    float tall(int k) const { const int16_t *o = &at[(size_t)k * sizes * 4]; return o[3] / (float)o[2]; }
    int w = 0, h = 0, sizes = 0; std::vector<int16_t> at;
    /// Its pixels: red, green, blue, opacity, the top row first; keep: the processor draws with them, again and again. Empty where they can't be read.
    std::shared_ptr<const std::vector<uint32_t>> pixels(bool keep) const;
private:
    std::vector<u8> file; int head = 0; mutable std::shared_ptr<const std::vector<uint32_t>> kept; mutable std::mutex m; bool some(std::vector<u8> &to, size_t skip) const;
};
