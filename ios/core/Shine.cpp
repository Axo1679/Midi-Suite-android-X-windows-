// The Graphics page's effects, for the graphics chip: the port of the Android app's Shine.java.
#include "Painter.h"
#include "ShineCode.h"
#ifdef __APPLE__
#include <OpenGLES/ES2/gl.h>
#include <OpenGLES/ES2/glext.h>
#else
#include <GLES2/gl2.h>
#endif

enum { POS, COL, UV };
static const char *const THROUGH = "attribute vec2 p; attribute vec2 u; varying highp vec2 t; void main() { t = u; gl_Position = vec4(p, 0.0, 1.0); }";
struct Painter::Shine {
    static const int LEVELS = 8;
    Buf top, ray[2], half[LEVELS]; int levels = 0; unsigned topProg = 0, floor[3] = {}, light = 0, add = 0, bright = 0, down = 0, up = 0, last = 0, lamps = 0; bool have[2] = {};
    ~Shine() { top.free(); for (Buf &b : ray) b.free(); for (Buf &b : half) b.free(); if (lamps) glDeleteTextures(1, &lamps); }
};
static void one(unsigned p, const char *n, float a) { glUniform1f(glGetUniformLocation(p, n), a); }
static void two(unsigned p, const char *n, float a, float b) { glUniform2f(glGetUniformLocation(p, n), a, b); }
/// Both ray-traced pictures, at the size of the frame: what shines on the floor under the notes, and the light on the notes.
void Painter::rays(Trail &t, const Settings &set, int w, int h) {
    if (!shine) shine.reset(new Shine); Shine &s = *shine; const LookSettings &k = set.look; s.have[0] = s.have[1] = false;
    const int W = k.quality == 0 ? (w + 1) / 2 : w, H = k.quality == 0 ? (h + 1) / 2 : h, side = k.quality == 2 ? 2048 : 1024; if (s.top.w != side) { s.top.free(); if (!s.top.make(side, side, false)) return; }
    for (Buf &b : s.ray) if (b.w != W || b.h != H) { b.free(); if (!b.make(W, H, false)) return; }
    // --- all notes from above, on their plane: the picture that the rays look into. (near rows get more of it)
    const float z0 = -std::min(t.behind, 0.3f), each = 4, scale = 1 / std::log(1 + (t.reach - z0) * each);
    if (!s.topProg) s.topProg = program(shine::TOP_V, shine::TOP_F);
    glBindFramebuffer(GL_FRAMEBUFFER, s.top.id); glViewport(0, 0, side, side); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(s.topProg); two(s.topProg, "side", t.vertical ? 1 : 0, 0); two(s.topProg, "map", z0, each); one(s.topProg, "scale", scale); glEnableVertexAttribArray(POS); glEnableVertexAttribArray(COL); const int batch = (int)idx.size() / 6;
    for (const Mesh &m : t.notes) for (int at = 0; at < m.n; at += batch) { glVertexAttribPointer(POS, 3, GL_FLOAT, GL_FALSE, 0, &m.xyz[at * 12]); glVertexAttribPointer(COL, 4, GL_UNSIGNED_BYTE, GL_TRUE, 0, &m.abgr[at * 4]); glDrawElements(GL_TRIANGLES, std::min(batch, m.n - at) * 6, GL_UNSIGNED_SHORT, idx.data()); }
    glDisableVertexAttribArray(POS); glDisableVertexAttribArray(COL); glDisable(GL_BLEND);
    u8 lamp[32 * 4]; const bool any = t.lights(lamp) && k.light > 0;
    glActiveTexture(GL_TEXTURE1); if (!s.lamps) { glGenTextures(1, &s.lamps); glBindTexture(GL_TEXTURE_2D, s.lamps); for (GLenum e : { GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER }) glTexParameteri(GL_TEXTURE_2D, e, GL_LINEAR); for (GLenum e : { GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T }) glTexParameteri(GL_TEXTURE_2D, e, GL_CLAMP_TO_EDGE); }
    glBindTexture(GL_TEXTURE_2D, s.lamps); glPixelStorei(GL_UNPACK_ALIGNMENT, 1); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 32, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, lamp); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, s.top.texture);
    // --- the floor, on the far side of the notes from the camera; and the notes' own plane
    const float under = t.eye[1] < 0 ? -1 : 1, thick = under > 0 ? t.thick : 0, deep = 0.2f;
    for (int i = 0; i < 2; i++) {
        if (i ? !any : k.reflection <= 0 && !any) continue;
        unsigned &p = i ? s.light : s.floor[k.quality]; if (!p) { static const char *const RAYS[] = { "#define RAYS 4\n", "#define RAYS 8\n", "#define RAYS 16\n" }; p = program(shine::RAY_V, i ? shine::LIGHT_F : (std::string(RAYS[k.quality]) + shine::FLOOR_F).c_str()); }
        glUseProgram(p); glUniform1i(glGetUniformLocation(p, "notes"), 0); glUniform1i(glGetUniformLocation(p, "lights"), 1); glUniformMatrix4fv(glGetUniformLocation(p, "m"), 1, GL_FALSE, t.camera); two(p, "map", z0, each); one(p, "scale", scale); two(p, "power", (float)k.reflection / 100, any ? (float)k.light / 100 : 0); two(p, "reach", deep, t.reach);
        if (!i) { two(p, "eye", t.eye[0], t.eye[1] * under + thick); two(p, "eye2", t.eye[2], 0); one(p, "rough", (float)(k.rough / 100 * 0.35)); }
        const float y = i ? 0 : -(deep + thick) * under, x = i ? 0.5f : 3, a = i ? z0 : 0, b = i ? std::min(t.reach, 2.f) : t.reach, q[] = { -x, a, x, a, x, b, -x, b }; float v[12]; for (int j = 0; j < 4; j++) { v[j * 3] = q[j * 2]; v[j * 3 + 1] = t.vertical ? q[j * 2 + 1] : y; v[j * 3 + 2] = t.vertical ? -y : q[j * 2 + 1]; }
        glBindFramebuffer(GL_FRAMEBUFFER, s.ray[i].id); glViewport(0, 0, W, H); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); glEnableVertexAttribArray(POS); glEnableVertexAttribArray(UV); glVertexAttribPointer(POS, 3, GL_FLOAT, GL_FALSE, 0, v); glVertexAttribPointer(UV, 2, GL_FLOAT, GL_FALSE, 0, q);
        glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, idx.data()); glDisableVertexAttribArray(POS); glDisableVertexAttribArray(UV); s.have[i] = true;
    }
}
/// The one (0: the floor) or the other of them, added to what is there.
void Painter::blend(unsigned i) {
    Shine &s = *shine; if (!s.have[i]) return;
    if (!s.add) s.add = program(THROUGH, shine::ADD_F);
    glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE); sheet(s.add, s.ray[i].texture, 1, -1, 1); glDisable(GL_BLEND);
}
/// What is done with the whole picture: bloom, colours, darker corners.
void Painter::after(unsigned target, unsigned texture, int x, int y, int w, int h, const LookSettings &k) {
    if (!shine) shine.reset(new Shine); Shine &s = *shine; float bloom = 0;
    if (k.bloom && k.bloomStrength > 0) {
        // (halves of halves, as many as the glow is to be wide; then each is spread into the one twice its size)
        int n = 0; const double size = std::max(0.0, std::min(1.0, k.bloomSize / 100)); const int want = std::max(3, std::min(+Shine::LEVELS, (int)std::lround(std::log2(std::max(64, h)) - 6.5 + size * 4)));
        for (int a = (w + 1) / 2, b = (h + 1) / 2; n < want && a > 3 && b > 3; n++, a = (a + 1) / 2, b = (b + 1) / 2) if (s.half[n].w != a || s.half[n].h != b) { s.half[n].free(); if (!s.half[n].make(a, b, false)) break; }
        if (n > 1) {
            if (!s.bright) { s.bright = program(THROUGH, shine::BRIGHT_F); s.down = program(THROUGH, shine::DOWN_F); s.up = program(THROUGH, shine::UP_F); }
            for (int i = 0; i < n; i++) { const unsigned p = i ? s.down : s.bright; const int a = i ? s.half[i - 1].w : w, b = i ? s.half[i - 1].h : h; glBindFramebuffer(GL_FRAMEBUFFER, s.half[i].id); glViewport(0, 0, s.half[i].w, s.half[i].h); glUseProgram(p); two(p, "one", (i ? 1.f : 0.5f) / a, (i ? 1.f : 0.5f) / b); if (!i) one(p, "from", (float)(k.bloomFrom / 100 * 0.9)); sheet(p, i ? s.half[i - 1].texture : texture, 1, -1, 1); }
            glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glUseProgram(s.up); one(s.up, "part", (float)(0.5 + 0.25 * size));
            for (int i = n - 2; i >= 0; i--) { glBindFramebuffer(GL_FRAMEBUFFER, s.half[i].id); glViewport(0, 0, s.half[i].w, s.half[i].h); glUseProgram(s.up); two(s.up, "one", 1.f / s.half[i + 1].w, 1.f / s.half[i + 1].h); sheet(s.up, s.half[i + 1].texture, 1, -1, 1); }
            glDisable(GL_BLEND); bloom = (float)(k.bloomStrength / 100 * 2.2);
        }
    }
    if (!s.last) s.last = program(THROUGH, shine::LAST_F);
    const unsigned p = s.last; glBindFramebuffer(GL_FRAMEBUFFER, target); glViewport(x, y, w, h); glUseProgram(p); glUniform1i(glGetUniformLocation(p, "photo"), 0); glUniform1i(glGetUniformLocation(p, "glow"), 1); one(p, "bloom", bloom); const auto of = [&](double v) { return k.colours ? (float)(v / 100) : 1; };
    two(p, "light", of(k.brightness), of(k.contrast)); two(p, "rest", of(k.saturation), k.corners ? (float)(k.cornerStrength / 100) : 0); one(p, "wide", (float)w / h); glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, bloom > 0 ? s.half[0].texture : texture); sheet(p, texture, 1, -1, 1);
}
