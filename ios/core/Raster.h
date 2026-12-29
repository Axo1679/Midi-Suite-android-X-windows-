// Draws the picture with the processor: what Painter has the graphics chip do, shared by the iPad app (C++), Android and Windows. Works on some rows of the
// picture at a time (from a to b), so that several threads can share a frame. A pixel is red, green, blue, opacity in memory; the top row is first.
#ifndef RASTER_H
#define RASTER_H
#include <stdint.h>
typedef struct { uint32_t *pix; float *z; int w, h, a, b; } RTo;
typedef struct { float x, y, z, q, c[4], u, v; } RV;       // (z over w; q: 1 over w; the rest over w too)
// how a shape goes in
enum { R_SOLID = 0, R_OVER = 1, R_TIMES = 2, R_DEPTH = 4, R_LESS = 8, R_GLOW = 16 };        // (over: colours already times their opacity; times: not yet)

static inline int rup(float f) { const int i = (int)f; return i + (f > (float)i); }
static inline float rclip(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline uint32_t rover(uint32_t d, uint32_t c, uint32_t a) {       // (c's colours are times its opacity already; d is opaque)
    const uint32_t k = 255 - a; uint32_t rb = (d & 0xFF00FF) * k + 0x7F007F, g = (d >> 8 & 255) * k + 127; rb = (rb + (rb >> 8 & 0xFF00FF) + 0x10001) >> 8 & 0xFF00FF; g = (g + (g >> 8) + 1) >> 8;
    uint32_t r = (c & 255) + (rb & 255), b = (c >> 16 & 255) + (rb >> 16); g += c >> 8 & 255; return 0xFF000000u | (b > 255 ? 255 : b) << 16 | (g > 255 ? 255 : g) << 8 | (r > 255 ? 255 : r);
}
static inline uint32_t rtimes(uint32_t c) { const uint32_t a = c >> 24; return (((c & 255) * a + 127) / 255) | (((c >> 8 & 255) * a + 127) / 255) << 8 | (((c >> 16 & 255) * a + 127) / 255) << 16 | a << 24; }

/// The black before a frame, and the depth's end.
static void rclear(const RTo *t, int depth) { const long n = (long)(t->b - t->a) * t->w; uint32_t *p = t->pix + (long)t->a * t->w; for (long i = 0; i < n; i++) p[i] = 0xFF000000u; if (depth) { float *z = t->z + (long)t->a * t->w; for (long i = 0; i < n; i++) z[i] = 1; } }

/// Where row y crosses the shape: its first pixel and the one after its last (as the graphics chip has it: a pixel belongs to it when its middle does).
static inline int rrow(const RV *v, int n, float y, int w, int *from, int *to) {
    float l = 1e30f, r = -1e30f;
    for (int i = 0; i < n; i++) {
        const RV *p = &v[i], *q = &v[i + 1 == n ? 0 : i + 1]; if (p->y > q->y) { const RV *s = p; p = q; q = s; }
        if (y < p->y || y >= q->y) continue;
        const float x = p->x + (y - p->y) * ((q->x - p->x) / (q->y - p->y)); if (x < l) l = x; if (x > r) r = x;
    }
    if (l >= r) return 0;
    *from = l <= 0.5f ? 0 : l >= w ? w : rup(l - 0.5f); *to = r <= 0.5f ? 0 : r >= w ? w : rup(r - 0.5f); return *from < *to;
}
static inline void rrange(const RTo *t, const RV *v, int n, int *a, int *b) {
    float lo = v[0].y, hi = lo; for (int i = 1; i < n; i++) { if (v[i].y < lo) lo = v[i].y; if (v[i].y > hi) hi = v[i].y; }
    *a = lo - 0.5f <= t->a ? t->a : lo >= t->b ? t->b : rup(lo - 0.5f); *b = hi - 0.5f >= t->b ? t->b : hi <= t->a ? t->a : rup(hi - 0.5f);
}
/// A value that is even over the shape: v = at + dx x + dy y, from three of its corners.
typedef struct { float at, dx, dy; } RPlane;
static inline RPlane rplane(const RV *a, const RV *b, const RV *c, float va, float vb, float vc) {
    const float x1 = b->x - a->x, y1 = b->y - a->y, x2 = c->x - a->x, y2 = c->y - a->y, d = x1 * y2 - x2 * y1; RPlane p = { va, 0, 0 }; if (d == 0) return p;
    p.dx = ((vb - va) * y2 - (vc - va) * y1) / d; p.dy = ((vc - va) * x1 - (vb - va) * x2) / d; p.at = va - p.dx * a->x - p.dy * a->y; return p;
}
static inline RPlane rdepth(const RV *v, int n) {      // (from the largest of its triangles)
    int k = 1; float most = -1; for (int i = 1; i + 1 < n; i++) { float d = (v[i].x - v[0].x) * (v[i + 1].y - v[0].y) - (v[i + 1].x - v[0].x) * (v[i].y - v[0].y); if (d < 0) d = -d; if (d > most) { most = d; k = i; } }
    return rplane(&v[0], &v[k], &v[k + 1], v[0].z, v[k].z, v[k + 1].z);
}
/// A shape of one colour.
static void rflat(const RTo *t, const RV *v, int n, uint32_t c, int how) {
    int y, e, from, to; rrange(t, v, n, &y, &e); if (y >= e) return;
    if (how & R_TIMES) c = rtimes(c);
    const uint32_t a = c >> 24; if (a == 0 && (c & 0xFFFFFF) == 0 && !(how & R_DEPTH)) return;
    const int solid = a == 255 || !(how & (R_OVER | R_TIMES)); if (solid) c |= 0xFF000000u;
    RPlane z = { 0, 0, 0 }; if (how & (R_DEPTH | R_LESS)) z = rdepth(v, n);
    for (; y < e; y++) {
        if (!rrow(v, n, y + 0.5f, t->w, &from, &to)) continue;
        uint32_t *p = t->pix + (long)y * t->w; float *d = t->z ? t->z + (long)y * t->w : 0; const float s = z.at + z.dy * (y + 0.5f) + z.dx * 0.5f;
        if (how & R_LESS) { for (int x = from; x < to; x++) { const float k = s + z.dx * x; if (k < d[x]) { d[x] = k; p[x] = c; } } continue; }
        if (solid) for (int x = from; x < to; x++) p[x] = c; else for (int x = from; x < to; x++) p[x] = rover(p[x], c, a);
        if (how & R_DEPTH) for (int x = from; x < to; x++) d[x] = s + z.dx * x;
    }
}
/// A triangle whose corners differ. glow: 64 x 64 opacities for R_GLOW, strength times.
static void rblend(const RTo *t, const RV *a, const RV *b, const RV *c, int how, const uint8_t *glow, float strength) {
    const RV v[3] = { *a, *b, *c }; int y, e, from, to; rrange(t, v, 3, &y, &e); if (y >= e) return;
    RPlane k[4], q = rplane(a, b, c, a->q, b->q, c->q), z = rplane(a, b, c, a->z, b->z, c->z), tu = rplane(a, b, c, a->u, b->u, c->u), tv = rplane(a, b, c, a->v, b->v, c->v);
    for (int i = 0; i < 4; i++) k[i] = rplane(a, b, c, a->c[i], b->c[i], c->c[i]);
    for (; y < e; y++) {
        if (!rrow(v, 3, y + 0.5f, t->w, &from, &to)) continue;
        uint32_t *p = t->pix + (long)y * t->w; float *d = t->z ? t->z + (long)y * t->w : 0; const float Y = y + 0.5f;
        for (int x = from; x < to; x++) {
            const float X = x + 0.5f, w = 1 / (q.at + q.dx * X + q.dy * Y);
            if (how & (R_LESS | R_DEPTH)) { const float o = z.at + z.dx * X + z.dy * Y; if (how & R_LESS && !(o < d[x])) continue; d[x] = o; }
            uint32_t s[4]; float f[4]; for (int i = 0; i < 4; i++) f[i] = rclip((k[i].at + k[i].dx * X + k[i].dy * Y) * w, 0, 255);
            if (how & R_GLOW) {
                const float U = rclip((tu.at + tu.dx * X + tu.dy * Y) * w, 0, 1) * 64 - 0.5f, V = rclip((tv.at + tv.dx * X + tv.dy * Y) * w, 0, 1) * 64 - 0.5f; int i = rup(U) - 1, j = rup(V) - 1; if (i < -1) i = -1; if (j < -1) j = -1;
                const float fu = U - i, fv = V - j; const int i0 = i < 0 ? 0 : i, i1 = i + 1 > 63 ? 63 : i + 1, j0 = (j < 0 ? 0 : j) * 64, j1 = (j + 1 > 63 ? 63 : j + 1) * 64;
                const float o = (glow[j0 + i0] * (1 - fu) + glow[j0 + i1] * fu) * (1 - fv) + (glow[j1 + i0] * (1 - fu) + glow[j1 + i1] * fu) * fv, g = rclip(o * strength / 255, 0, 1); const uint32_t was = p[x]; uint32_t r = 0xFF000000u;
                for (int m = 0; m < 3; m++) { const float h = (was >> m * 8 & 255) + rclip(f[m] * strength, 0, 255) * g; r |= (uint32_t)(rclip(h, 0, 255) + 0.5f) << m * 8; }
                p[x] = r; continue;
            }
            for (int i = 0; i < 4; i++) s[i] = (uint32_t)(f[i] + 0.5f);
            uint32_t r = s[0] | s[1] << 8 | s[2] << 16 | s[3] << 24; if (how & R_TIMES) r = rtimes(r); p[x] = how & (R_OVER | R_TIMES) ? rover(p[x], r, r >> 24) : r | 0xFF000000u;
        }
    }
}
static inline void rcolor(RV *v, uint32_t c) { for (int i = 0; i < 4; i++) v->c[i] = (float)(c >> i * 8 & 255) * v->q; }
static inline uint32_t rmix(uint32_t a, uint32_t b, float f) { uint32_t r = 0xFF000000u; for (int k = 0; k < 24; k += 8) { const float x = (float)(a >> k & 255), y = (float)(b >> k & 255); r |= (uint32_t)(x + (y - x) * f + 0.5f) << k; } return r; }
/// An upright shape from colour a to b, across or down.
static void rgradient(const RTo *t, const RV *v, uint32_t a, uint32_t b, int across) {
    int y, e, from, to; rrange(t, v, 4, &y, &e); if (y >= e || !rrow(v, 4, y + 0.5f, t->w, &from, &to)) return;
    if (!across) { const float k = 1 / (v[2].y - v[0].y); for (; y < e; y++) { const uint32_t c = rmix(a, b, rclip((y + 0.5f - v[0].y) * k, 0, 1)); uint32_t *p = t->pix + (long)y * t->w; for (int x = from; x < to; x++) p[x] = c; } return; }
    const float k = 1 / (v[1].x - v[0].x); uint32_t *first = t->pix + (long)y * t->w; for (int x = from; x < to; x++) first[x] = rmix(a, b, rclip((x + 0.5f - v[0].x) * k, 0, 1));
    for (y++; y < e; y++) { uint32_t *p = t->pix + (long)y * t->w; for (int x = from; x < to; x++) p[x] = first[x]; }
}
/// Flat shapes with a colour at each corner, in pixels: xy 8 numbers, abgr 4 a shape.
static void rquads(const RTo *t, const float *xy, const uint32_t *abgr, int n, int how) {
    for (int i = 0; i < n; i++, xy += 8, abgr += 4) {
        const float lo = xy[1] < xy[5] ? xy[1] : xy[5], hi = xy[1] < xy[5] ? xy[5] : xy[1];
        if (xy[1] == xy[3] && xy[5] == xy[7]) { if (hi <= t->a || lo >= t->b) continue; }
        RV v[4]; for (int k = 0; k < 4; k++) { v[k].x = xy[k * 2]; v[k].y = xy[k * 2 + 1]; v[k].z = 0; v[k].q = 1; v[k].u = v[k].v = 0; }
        if (abgr[0] == abgr[1] && abgr[0] == abgr[2] && abgr[0] == abgr[3]) { rflat(t, v, 4, abgr[0], how); continue; }
        if (how == R_SOLID && xy[0] == xy[6] && xy[2] == xy[4] && xy[1] == xy[3] && xy[5] == xy[7]) {       // (upright, and its colours change only across, or only down)
            const int across = abgr[0] == abgr[3] && abgr[1] == abgr[2], down = abgr[0] == abgr[1] && abgr[3] == abgr[2];
            if (across || down) { rgradient(t, v, abgr[0], across ? abgr[1] : abgr[3], across); continue; }
        }
        for (int k = 0; k < 4; k++) rcolor(&v[k], abgr[k]);
        rblend(t, &v[0], &v[1], &v[2], how, 0, 0); rblend(t, &v[0], &v[2], &v[3], how, 0, 0);
    }
}
/// Upright shapes with pictures (Quads with a Skin; uv: 8 numbers a shape, sw x sh pixels). A colour's opacity says how it goes with the picture: 255 times it, 128 as light, 0 lighter and darker than it.
static void rpictures(const RTo *t, const float *xy, const uint32_t *abgr, const float *uv, int n, const uint32_t *skin, int sw, int sh) {
    for (int i = 0; i < n; i++, xy += 8, abgr += 4, uv += 8) {
        const int A0 = (int)(abgr[0] >> 24), how = A0 > 159 ? 0 : A0 > 95 ? 2 : 1, even = uv[0] == uv[2] && uv[1] == uv[5], same = abgr[0] == abgr[1]; if (even && A0 == 255 && xy[1] == xy[3]) { rquads(t, xy, abgr, 1, R_SOLID); continue; }
        const uint32_t solid = how == 0 ? (uint32_t)(A0 - 192 < 0 ? 0 : A0 - 192) : how == 1 ? (uint32_t)(A0 > 63 ? 0 : 63 - A0) : 63; if (!solid) continue;        // (of 63)
        float lo = xy[1], hi = xy[1]; for (int k = 3; k < 8; k += 2) { if (xy[k] < lo) lo = xy[k]; if (xy[k] > hi) hi = xy[k]; } if (hi <= t->a || lo >= t->b) continue;
        const float ax = xy[2] - xy[0], ay = xy[3] - xy[1], bx = xy[6] - xy[0], by = xy[7] - xy[1], det = ax * by - ay * bx; if (!(det > 1e-6f || det < -1e-6f)) continue;       // (across it and down it)
        RV v[4]; for (int k = 0; k < 4; k++) { v[k].x = xy[k * 2]; v[k].y = xy[k * 2 + 1]; } int y, e, from = 0, to = 0; rrange(t, v, 4, &y, &e); const int upright = ay == 0 && bx == 0; if (y >= e || (upright && !rrow(v, 4, y + 0.5f, t->w, &from, &to))) continue;
        const float px = by / det, py = -bx / det, qx = -ay / det, qy = ax / det, du = (uv[2] - uv[0]) * sw, dv = (uv[5] - uv[1]) * sh, u0 = uv[0] * sw - 0.5f, v0 = uv[1] * sh - 0.5f;
        for (; y < e; y++) {
            if (!upright && !rrow(v, 4, y + 0.5f, t->w, &from, &to)) continue; uint32_t *p = t->pix + (long)y * t->w; const float Y = y + 0.5f - xy[1];
            for (int x = from; x < to; x++) {
                const float X = x + 0.5f - xy[0], s = rclip(X * px + Y * py, 0, 1), d = rclip(X * qx + Y * qy, 0, 1), U = rclip(u0 + s * du, 0, (float)sw - 1.001f), V = rclip(v0 + d * dv, 0, (float)sh - 1.001f); const int m = (int)U, j = (int)V; const uint32_t fu = (uint32_t)((U - m) * 256), fv = (uint32_t)((V - j) * 256), *r = skin + (long)j * sw + m, *z = r + sw; uint32_t c[4];
                for (int k = 0; k < 4; k++) { const int g = k * 8; const uint32_t A = (r[0] >> g & 255) * (256 - fu) + (r[1] >> g & 255) * fu, B = (z[0] >> g & 255) * (256 - fu) + (z[1] >> g & 255) * fu; c[k] = (A * (256 - fv) + B * fv + 32768) >> 16; }
                const uint32_t a = solid == 63 ? c[3] : (c[3] * solid + 31) / 63; if (!a) continue; const uint32_t q = same ? abgr[0] : rmix(abgr[0], abgr[1], s); uint32_t o = 0;
                for (int k = 0; k < 24; k += 8) { const uint32_t f = q >> k & 255, w = c[k >> 3]; uint32_t g = how != 1 ? (f * w + 127) / 255 : w < 128 ? (2 * f * w + 127) / 255 : 255 - (2 * (255 - f) * (255 - w) + 127) / 255; if (g > 255) g = 255; o |= (g * a + 127) / 255 << k; }
                p[x] = rover(p[x], o, how == 2 ? 0 : a);
            }
        }
    }
}
/// Shapes in space through the camera m (OpenGL's): xyz 12 numbers, abgr 4 a shape.
static void rmesh(const RTo *t, const float *xyz, const uint32_t *abgr, int n, const float *m, int how, const uint8_t *glow, float strength) {
    static const float UV[8] = { 0, 0, 1, 0, 1, 1, 0, 1 }; const float hw = t->w * 0.5f, hh = t->h * 0.5f;
    for (int i = 0; i < n; i++, xyz += 12, abgr += 4) {
        float p[12][10]; int c = 4, front = 0, back = 0;        // (x y z w, red green blue opacity, u v)
        for (int k = 0; k < 4; k++) {
            const float x = xyz[k * 3], y = xyz[k * 3 + 1], z = xyz[k * 3 + 2]; float *o = p[k]; for (int j = 0; j < 4; j++) o[j] = m[j] * x + m[4 + j] * y + m[8 + j] * z + m[12 + j];
            front += o[2] < -o[3]; back += o[2] > o[3];
        }
        if (front == 4 || back == 4) continue;
        const int even = abgr[0] == abgr[1] && abgr[0] == abgr[2] && abgr[0] == abgr[3] && !(how & R_GLOW);
        if (!even || front || back) for (int k = 0; k < 4; k++) { for (int j = 0; j < 4; j++) p[k][4 + j] = (float)(abgr[k] >> j * 8 & 255); p[k][8] = UV[k * 2]; p[k][9] = UV[k * 2 + 1]; }
        // (what lies before the nearest or behind the farthest plane is cut off)
        for (int side = 0; side < 2; side++) {
            if (!(side ? back : front)) continue;
            float q[12][10]; int d = 0;
            for (int k = 0; k < c; k++) {
                const float *u = p[k], *v = p[k + 1 == c ? 0 : k + 1], du = side ? u[3] - u[2] : u[3] + u[2], dv = side ? v[3] - v[2] : v[3] + v[2];
                if (du >= 0) { for (int j = 0; j < 10; j++) q[d][j] = u[j]; d++; }
                if ((du >= 0) != (dv >= 0)) { const float s = du / (du - dv); for (int j = 0; j < 10; j++) q[d][j] = u[j] + (v[j] - u[j]) * s; d++; }
            }
            c = d; for (int k = 0; k < c; k++) for (int j = 0; j < 10; j++) p[k][j] = q[k][j];
        }
        if (c < 3) continue;
        RV v[12]; int above = 0, below = 0, bad = 0;
        for (int k = 0; k < c; k++) { if (!(p[k][3] > 1e-9f)) { bad = 1; break; } const float q = 1 / p[k][3]; v[k].q = q; v[k].x = hw + p[k][0] * q * hw; v[k].y = hh - p[k][1] * q * hh; v[k].z = p[k][2] * q; above += v[k].y <= t->a; below += v[k].y >= t->b; }
        if (bad || above == c || below == c) continue;
        if (even) { rflat(t, v, c, abgr[0], how); continue; }
        for (int k = 0; k < c; k++) { for (int j = 0; j < 4; j++) v[k].c[j] = p[k][4 + j] * v[k].q; v[k].u = p[k][8] * v[k].q; v[k].v = p[k][9] * v[k].q; }
        for (int k = 1; k + 1 < c; k++) rblend(t, &v[0], &v[k], &v[k + 1], how, glow, strength);
    }
}
/// A picture (pw x ph) as large as it takes to fill the frame, its light times light; n: pixels across and down that are one in the end. The rows start and end at a multiple of n.
static void rphoto(const RTo *t, const uint32_t *p, int pw, int ph, float light, int n) {
    const float a = pw * (float)t->h / (ph * (float)t->w), wide = a > 1 ? a : 1, tall = a < 1 ? 1 / a : 1, sx = pw / (t->w * wide), sy = ph / (t->h * tall), ox = pw * (1 - 1 / wide) / 2, oy = ph * (1 - 1 / tall) / 2; const uint32_t g = (uint32_t)(rclip(light, 0, 1) * 256 + 0.5f);
    for (int y = t->a; y < t->b; y += n) {
        const float v = rclip(oy + (y + n * 0.5f) * sy - 0.5f, 0, ph - 1.001f > 0 ? ph - 1.001f : 0); const int j = (int)v, j2 = j + 1 < ph ? j + 1 : j; const uint32_t fv = (uint32_t)((v - j) * 256), *r = p + (long)j * pw, *s = p + (long)j2 * pw; uint32_t *o = t->pix + (long)y * t->w;
        for (int x = 0; x < t->w; x += n) {
            const float u = rclip(ox + (x + n * 0.5f) * sx - 0.5f, 0, pw - 1.001f > 0 ? pw - 1.001f : 0); const int i = (int)u, i2 = i + 1 < pw ? i + 1 : i; const uint32_t fu = (uint32_t)((u - i) * 256); uint32_t c = 0xFF000000u;
            for (int k = 0; k < 24; k += 8) { const uint32_t A = (r[i] >> k & 255) * (256 - fu) + (r[i2] >> k & 255) * fu, B = (s[i] >> k & 255) * (256 - fu) + (s[i2] >> k & 255) * fu; c |= ((((A * (256 - fv) + B * fv) >> 16) * g + 128) >> 8) << k; }
            for (int i = 0; i < n; i++) o[x + i] = c;
        }
        for (int i = 1; i < n; i++) { uint32_t *q = o + (long)i * t->w; for (int x = 0; x < t->w; x++) q[x] = o[x]; }
    }
}
/// Each pixel the mean of the n x n of from (w n across) that it covers.
static void rmean(const RTo *t, const uint32_t *from, int n) {
    const uint32_t q = n * n, half = q / 2, one = (65536 + q - 1) / q; const int W = t->w * n;
    for (int y = t->a; y < t->b; y++) {
        uint32_t *o = t->pix + (long)y * t->w; const uint32_t *f = from + (long)y * n * W;
        for (int x = 0; x < t->w; x++) {
            uint32_t rb = 0, g = 0; for (int j = 0; j < n; j++) { const uint32_t *p = f + (long)j * W + x * n; for (int i = 0; i < n; i++) { rb += p[i] & 0xFF00FF; g += p[i] >> 8 & 255; } }
            o[x] = 0xFF000000u | (((rb & 0xFFFF) + half) * one >> 16) | ((g + half) * one >> 16) << 8 | (((rb >> 16) + half) * one >> 16) << 16;
        }
    }
}
#endif
