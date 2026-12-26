// The synthesizer's sound loop, shared by the iPad app (C++), the Android app (its own small ARM library) and Windows: 64 frames of
// many voices at a time, four frames or four voices in each step. Plain C with the compilers' vector types; calls no library.
#ifndef KERNEL_H
#define KERNEL_H
#include <stdint.h>
#define KB 64
typedef float kf4 __attribute__((vector_size(16))); typedef int32_t ki4 __attribute__((vector_size(16))); typedef int16_t ks4 __attribute__((vector_size(8)));
static inline __attribute__((always_inline)) kf4 kload(const float *p) { kf4 v; __builtin_memcpy(&v, p, 16); return v; }
static inline __attribute__((always_inline)) void kstore(float *p, kf4 v) { __builtin_memcpy(p, &v, 16); }
static inline __attribute__((always_inline)) kf4 kall(float x) { kf4 v = { x, x, x, x }; return v; }

typedef struct {
    const int16_t *data; int64_t frames, pos, inc, end, loopStart, loopEnd;     // (positions in 32.32 fixed point; frames: the sample's length)
    int32_t looping, from, filter, to;      // from: where in the 64 it begins; to: set to where it ended (64: it goes on)
    float b0, b1, a1, a2, z1, z2;
    float l, dl, r, dr, v, dv, c, dc;       // each gain at the first frame and its step: left, right, reverb, chorus
} KVoice;

static inline float kpoint(const KVoice *q, int64_t i) { return i >= 0 && i < q->frames ? q->data[i] : 0; }
/// The voice's sample at its pitch: 64 frames, silence before it begins and after it ends.
static void kfetch(KVoice *q, float *o, const float *sinc, int points) {
    int n = 0; for (; n < q->from; n++) o[n] = 0;
    int64_t p = q->pos; const int64_t inc = q->inc; const int16_t *d = q->data; const int h = points > 1 ? points / 2 - 1 : 0, span = points > 1 ? points : 2;
    while (n < KB) {
        const int64_t stop = q->looping ? q->loopEnd : q->end;
        if (p >= stop) { if (!q->looping) break; p = q->loopStart + (p - q->loopStart) % (q->loopEnd - q->loopStart); }
        const int64_t left = stop - p; int k = KB - n; if (left <= inc * (k - 1)) k = (int)((left + inc - 1) / inc);
        const int e = n + k; const int inside = (p >> 32) - h >= 0 && ((p + inc * (k - 1)) >> 32) - h + span <= q->frames;
        if (!inside) {
            for (; n < e; n++, p += inc) {
                const int64_t i = (p >> 32) - h;
                if (points <= 1) { const float f = (float)(int32_t)((uint64_t)p >> 1 & 0x7FFFFFFF) * 4.656612873e-10f, a = kpoint(q, i); o[n] = a + (kpoint(q, i + 1) - a) * f; }
                else { const float *w = sinc + ((uint64_t)p >> 24 & 255) * points; float s = 0; for (int j = 0; j < points; j++) s += w[j] * kpoint(q, i + j); o[n] = s; }
            }
        } else if (points <= 1) {
            for (; n + 4 <= e; n += 4) {        // (a point and the next are read as one number)
                const int64_t p1 = p + inc, p2 = p1 + inc, p3 = p2 + inc; int32_t w[4]; __builtin_memcpy(w, d + (p >> 32), 4); __builtin_memcpy(w + 1, d + (p1 >> 32), 4); __builtin_memcpy(w + 2, d + (p2 >> 32), 4); __builtin_memcpy(w + 3, d + (p3 >> 32), 4);
                const ki4 x = { w[0], w[1], w[2], w[3] }, t = { (int32_t)((uint32_t)p >> 1), (int32_t)((uint32_t)p1 >> 1), (int32_t)((uint32_t)p2 >> 1), (int32_t)((uint32_t)p3 >> 1) };
                const kf4 a = __builtin_convertvector((x << 16) >> 16, kf4), b = __builtin_convertvector(x >> 16, kf4), f = __builtin_convertvector(t, kf4) * kall(4.656612873e-10f); kstore(o + n, a + (b - a) * f); p = p3 + inc;
            }
            for (; n < e; n++, p += inc) { const int64_t i = p >> 32; const float f = (float)(int32_t)((uint32_t)p >> 1) * 4.656612873e-10f, a = d[i]; o[n] = a + (d[i + 1] - a) * f; }
        } else for (; n < e; n++, p += inc) {
            const int16_t *x = d + (p >> 32) - h; const float *w = sinc + ((uint64_t)p >> 24 & 255) * points; kf4 s = kall(0), u = s;
            for (int j = 0; j < points; j += 8) { ks4 a, b; __builtin_memcpy(&a, x + j, 8); __builtin_memcpy(&b, x + j + 4, 8); s += kload(w + j) * __builtin_convertvector(__builtin_convertvector(a, ki4), kf4); u += kload(w + j + 4) * __builtin_convertvector(__builtin_convertvector(b, ki4), kf4); }
            s += u; o[n] = s[0] + s[1] + (s[2] + s[3]);
        }
    }
    q->pos = p; q->to = n; for (; n < KB; n++) o[n] = 0;
}
/// Four voices through their filters at once, or fewer (the rest null).
static void kfilter(KVoice **q, float **o, int n) {
    kf4 b0 = kall(0), b1 = b0, a1 = b0, a2 = b0, z1 = b0, z2 = b0; static const float ZERO[KB] = { 0 }; const float *in[4]; float spare[KB]; float *out[4];
#define KGET(x) for (int i = 0; i < 4; i++) x[i] = i < n ? q[i]->x : 0;
    KGET(b0) KGET(b1) KGET(a1) KGET(a2) KGET(z1) KGET(z2)
    for (int i = 0; i < 4; i++) { in[i] = i < n ? o[i] : ZERO; out[i] = i < n ? o[i] : spare; }
    for (int i = 0; i < KB; i++) {
        const kf4 x = { in[0][i], in[1][i], in[2][i], in[3][i] }, y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b0 * x - a2 * y; out[0][i] = y[0]; out[1][i] = y[1]; out[2][i] = y[2]; out[3][i] = y[3];
    }
    for (int i = 0; i < n; i++) { const float a = z1[i], b = z2[i]; q[i]->z1 = a < 1e-15f && a > -1e-15f ? 0 : a; q[i]->z2 = b < 1e-15f && b > -1e-15f ? 0 : b; }
}
static inline __attribute__((always_inline)) void kadd(float *to, const float *x, float g, float d) { kf4 v = { g, g + d, g + 2 * d, g + 3 * d }; const kf4 s = kall(4 * d); for (int i = 0; i < KB; i += 4, v += s) kstore(to + i, kload(to + i) + kload(x + i) * v); }
/// Adds 64 frames of all the voices to left, right, and what goes to the reverb and the chorus. sinc: 257 rows of points weights.
static void kvoices(KVoice *q, int count, float *l, float *r, float *rv, float *cv, const float *sinc, int points) {
    enum { MANY = 16 }; float o[MANY][KB] __attribute__((aligned(16)));
    for (int at = 0; at < count; at += MANY) {
        const int n = count - at < MANY ? count - at : MANY; KVoice *f[4]; float *x[4]; int k = 0;
        for (int i = 0; i < n; i++) { kfetch(&q[at + i], o[i], sinc, points); if (q[at + i].filter) { f[k] = &q[at + i]; x[k++] = o[i]; if (k == 4) { kfilter(f, x, 4); k = 0; } } }
        if (k) kfilter(f, x, k);
        for (int i = 0; i < n; i++) {
            const KVoice *v = &q[at + i]; float *y = o[i]; for (int j = v->to; j < KB; j++) y[j] = 0;       // (no ringing on past its end)
            kadd(l, y, v->l, v->dl); kadd(r, y, v->r, v->dr); if (v->v != 0 || v->dv != 0) kadd(rv, y, v->v, v->dv); if (v->c != 0 || v->dc != 0) kadd(cv, y, v->c, v->dc);
        }
    }
}
#endif
