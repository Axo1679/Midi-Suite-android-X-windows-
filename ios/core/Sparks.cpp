#include "Sparks.h"

Sparks::Sparks(std::shared_ptr<Song> s) : song(std::move(s)) { see.over(&song->all); for (int64_t &a : at) a = -1; }

void Sparks::flat(Scene &s, const ViewSettings &v, const SparkSettings &k, int64_t now) {
    dots.n = 0; first = s.firstKey(); last = std::min(128, s.lastKey() + 1); level = true; unit = s.whiteWidth(); line = s.keyLine(); rx = 1; ry = rz = ux = uz = 0; uy = -1; const float room = s.above();
    for (int i = first; i < last; i++) { w[i] = s.wide(i); x[i] = s.left(i) + w[i] / 2; }
    if (k.keys) {
        for (int i = first; i < last; i++) {
            const Tint *t = s.sounding(i); if (!t) continue; int near = 0; for (int j = std::max(first, i - 4); j < std::min(last, i + 5); j++) near += j != i && s.sounding(j); const float f = (float)k.keyLight / 100 / (1 + near * 0.22f);       // (many beside one another would only be white)
            const uint32_t c = 0xFF000000u | (uint32_t)t->primary; dot(x[i], line, 0, unit * 1.7f, std::min(room * 0.2f, unit * 5), c, 0.55f * f); dot(x[i], line, 0, std::max(w[i], unit * 0.8f), unit * 0.7f, shade(c, 90), 0.6f * f);
        }
    }
    if (k.sparks) fly(s.tints(v), k, now);
}
void Sparks::deep(Trail &t, const std::vector<Tint> &tints, const SparkSettings &k, int64_t now) {
    dots.n = 0; first = t.firstKey(); last = std::min(128, t.lastKey()); level = false; upright = t.vertical; unit = 0; line = 0; const float *m = t.camera;
    const float a = std::sqrt(m[0] * m[0] + m[4] * m[4] + m[8] * m[8]), b = std::sqrt(m[1] * m[1] + m[5] * m[5] + m[9] * m[9]); rx = m[0] / a; ry = m[4] / a; rz = m[8] / a; ux = m[1] / b; uy = m[5] / b; uz = m[9] / b;
    for (int i = first; i < last; i++) { w[i] = t.wide(i); x[i] = t.start(i) + w[i] / 2; unit = std::max(unit, w[i]); }
    unit *= 1.9f; if (k.sparks) fly(tints, k, now);       // (the keys are smaller here, and there is more room above them)
}
/// What sounds on each key at the end of moment b.
void Sparks::fill(int slot, int64_t b) {
    std::shared_lock<std::shared_mutex> l(song->looking);
    const int64_t from = b * STEP / song->unit, t = ((b + 1) * STEP - 1) / song->unit; at[slot] = b;
    for (int k = 0; k < 128; k++) { notes::Seen o; int hard; const bool on = notes::sounding(see, k, (int)t, &o, &hard, 1) > 0; look[slot][k] = on ? o.color : -1; fresh[slot][k] = on && o.start >= from; }
}
static uint32_t mix(uint32_t h) { h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; return h ^ h >> 15; }
/// Each moment a key sounds it throws some, and more where a note begins; from then on each flies by itself.
void Sparks::fly(const std::vector<Tint> &tints, const SparkSettings &k, int64_t now) {
    if (now < 0) return; const float amount = (float)k.sparkAmount / 100, size = (float)k.sparkSize / 100, each = amount * 0.6f, begun = amount * 5;
    const int64_t b1 = now / STEP;
    for (int64_t b = std::max<int64_t>(0, b1 - LIFE); b <= b1; b++) {
        const int slot = (int)(b & (KEEP - 1)); if (at[slot] != b) fill(slot, b); const int *c = look[slot]; const bool *f = fresh[slot]; const float since = (now - b * STEP) / 1e6f;
        float all = 0; for (int i = first; i < last; i++) if (c[i] >= 0) all += f[i] ? begun : each; if (all == 0) continue; const float part = std::min(1.f, MOST * std::max(1.f, amount) / all);
        for (int i = first; i < last; i++) if (c[i] >= 0) {
            const uint32_t seed = mix(((uint32_t)b * 73856093u) ^ ((uint32_t)i * 19349663u)); const float want = (f[i] ? begun : each) * part; int many = (int)want; if ((float)(seed & 1023) < (want - many) * 1024) many++;
            for (int j = 0; j < many; j++) {
                const uint32_t h = mix(seed + (uint32_t)j * 83492791u), g = mix(h + 1); const float r1 = (h & 255) / 255.f, r2 = (h >> 8 & 255) / 255.f, r3 = (h >> 16 & 255) / 255.f, r4 = (h >> 24) / 255.f, r5 = (g & 255) / 255.f, r6 = (g >> 8 & 255) / 255.f;
                const float age = since - r1 * 0.025f, life = 0.35f + 0.38f * r2; if (age < 0 || age >= life) continue;
                const float left = 1 - age / life, up = ((5 + 7 * r4) * age - 8 * age * age) * unit, side = (r3 - 0.5f) * 5 * age * unit, r = unit * size * (0.18f + 0.2f * r5) * (0.45f + 0.55f * left), px = x[i] + (r6 - 0.5f) * w[i] * 0.8f + side;
                const uint32_t rgb = shade(0xFF000000u | (uint32_t)tints[(size_t)c[i]].primary, (int)(200 * std::max(0.f, 1 - age * 3.5f))); const float bright = left * left * (0.75f + 0.25f * std::sin(age * 45 + r5 * 6.28f)) * 1.3f;
                if (level) dot(px, line - up, 0, r, r, rgb, bright); else { const float y = unit * 0.4f; dot(px + ux * up, (upright ? 0 : y) + uy * up, (upright ? -y : 0) + uz * up, r, r, rgb, bright); }       // (up in the picture, from wherever it is seen)
            }
        }
    }
}
void Sparks::dot(float px, float y, float z, float a, float b, uint32_t rgb, float bright) {
    Mesh &m = dots; m.room(); float *o = &m.xyz[(size_t)m.n * 12]; uint32_t *q = &m.abgr[(size_t)m.n++ * 4]; const uint32_t n = (uint32_t)std::max(0, std::min(255, (int)(bright * 255 + 0.5f)));
    q[0] = q[1] = q[2] = q[3] = n << 24 | (rgb & 255) << 16 | (rgb & 0xFF00) | (rgb >> 16 & 255); const float ax = rx * a, ay = ry * a, az = rz * a, bx = ux * b, by = uy * b, bz = uz * b;
    const float p[] = { px - ax - bx, y - ay - by, z - az - bz, px + ax - bx, y + ay - by, z + az - bz, px + ax + bx, y + ay + by, z + az + bz, px - ax + bx, y - ay + by, z - az + bz }; memcpy(o, p, sizeof p);
}
