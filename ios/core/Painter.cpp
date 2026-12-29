#include "Painter.h"
#include "ShineCode.h"
#ifdef __APPLE__
#include <OpenGLES/ES2/gl.h>
#include <OpenGLES/ES2/glext.h>
#else
#include <GLES2/gl2.h>
#endif

static const int BATCH = 8192;
enum { POS, COL, UV };      // (the attributes' places in every program)
unsigned Painter::program(const char *vertex, const char *fragment) {
    const GLuint p = glCreateProgram();
    for (int i = 0; i < 2; i++) {
        const GLuint s = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER); const char *t = i ? fragment : vertex; glShaderSource(s, 1, &t, nullptr); glCompileShader(s);
        GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok); if (!ok) { char b[1024] = {}; glGetShaderInfoLog(s, 1023, nullptr, b); fprintf(stderr, "shader: %s\n", b); }
        glAttachShader(p, s); glDeleteShader(s);
    }
    glBindAttribLocation(p, POS, "p"); glBindAttribLocation(p, COL, "c"); glBindAttribLocation(p, UV, "u"); glLinkProgram(p); programs.push_back(p); return p;
}
static void smooth() {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}
static const char *const THROUGH = "attribute vec2 p; attribute vec2 u; varying highp vec2 t; void main() { t = u; gl_Position = vec4(p, 0.0, 1.0); }";
Painter::Painter(const u8 *aura, Graphs::Ruler r) : graphs(std::move(r)), hand(aura), idx(BATCH * 6), uv(BATCH * 8) {
    for (int i = 0; i < BATCH; i++) { const int v = i * 4, o[] = { 0, 1, 2, 0, 2, 3 }; for (int k = 0; k < 6; k++) idx[i * 6 + k] = (uint16_t)(v + o[k]); const float t[] = { 0, 0, 1, 0, 1, 1, 0, 1 }; memcpy(&uv[i * 8], t, sizeof t); }
    prog = program("attribute vec2 p; attribute vec4 c; uniform vec2 s; varying mediump vec4 v; void main() { v = c; gl_Position = vec4(p.x * s.x - 1.0, 1.0 - p.y * s.y, 0.0, 1.0); }", "precision mediump float; varying mediump vec4 v; void main() { gl_FragColor = v; }");
    solid = program("attribute vec3 p; attribute vec4 c; uniform mat4 m; uniform float fade; varying mediump vec4 v; void main() { gl_Position = m * vec4(p, 1.0); v = c * exp(-fade * max(gl_Position.w, 0.0)); }", "precision mediump float; varying mediump vec4 v; void main() { gl_FragColor = v; }");
    lit = program("attribute vec3 p; attribute vec4 c; attribute vec2 u; uniform mat4 m; varying mediump vec4 v; varying mediump vec2 t; void main() { v = c; t = u; gl_Position = m * vec4(p, 1.0); }",
        "precision mediump float; varying mediump vec4 v; varying mediump vec2 t; uniform sampler2D ring; uniform float strength; void main() { gl_FragColor = vec4(min(v.rgb * strength, 1.0), min(strength * texture2D(ring, t).a, 1.0)); }");
    glGenTextures(1, &ring); glBindTexture(GL_TEXTURE_2D, ring); smooth(); glPixelStorei(GL_UNPACK_ALIGNMENT, 1); glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, 64, 64, 0, GL_ALPHA, GL_UNSIGNED_BYTE, aura);
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE); glDisable(GL_DITHER);
}
void Painter::unseen(int w, int h, Scene *s, Trail *t, const Song *song, int64_t time, float density, const Settings &set, int ssaa) {
    if (spare.w != w || spare.h != h) { spare.free(); if (!spare.make(w, h)) return; }
    frame(spare.id, w, h, s, t, song, time, density, set, ssaa); glFinish();
}
Painter::~Painter() { spare.free(); under.free(); low.free(); for (int i = 0; i < 2; i++) { bigs[i].free(); plains[i].free(); } glDeleteTextures(1, &ring); if (skinTexture) glDeleteTextures(1, &skinTexture); if (shown) glDeleteTextures(1, &shown); if (photo) glDeleteTextures(1, &photo); for (unsigned p : programs) glDeleteProgram(p); }

void Painter::frame(unsigned target, int w, int h, Scene *s, Trail *t, const Song *song, int64_t time, float density, const Settings &set, int ssaa, Early::Shot *early) {
    if (lean > 0 && song) {
        const float k = lean == 1 ? 1 : lean == 2 ? 0.75f : lean == 3 ? 0.6f : 0.5f; const int sw = std::max(16, (int)std::floor(w * k + 0.5f)), sh = std::max(16, (int)std::floor(h * k + 0.5f)), was = lean;
        if (low.id && (k == 1 || low.w != sw || low.h != sh)) low.free(); if (k < 1 && !low.id) low.make(sw, sh);
        Settings mine = set; mine.look.preset(0); mine.graphs.on = false; lean = -1;
        try { if (low.id) frame(low.id, sw, sh, s, t, song, time, density, mine, 1); else frame(target, w, h, s, t, song, time, density, mine, 1); } catch (...) { lean = was; throw; }
        lean = was; glBindFramebuffer(GL_FRAMEBUFFER, target); glViewport(0, 0, w, h); if (low.id) through(low.texture, 1);
        if (set.graphs.on) { Stats::graphs(graphs, set, *song, time, w, h, density); plots(w, h); } return;
    }
    if (lean == 0 && low.id) low.free();
    if (soft) {
        for (int i = 0; i < 2; i++) { bigs[i].free(); plains[i].free(); } hand.frame(w, h, s, t, song, time, density, set, ssaa, graphs, own); used = hand.used; finer = used; began = seconds();
        if (!showProg) showProg = program(THROUGH, "precision mediump float; varying highp vec2 t; uniform sampler2D photo; void main() { gl_FragColor = vec4(texture2D(photo, t).rgb, 1.0); }");
        if (!shown) { glGenTextures(1, &shown); glBindTexture(GL_TEXTURE_2D, shown); smooth(); }
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, shown); glPixelStorei(GL_UNPACK_ALIGNMENT, 4); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, hand.pix.data());
        glBindFramebuffer(GL_FRAMEBUFFER, target); glViewport(0, 0, w, h); sheet(showProg, shown, 1, 1, -1); return;
    }
    const int way = song && s && t ? Both::way(set) : +Both::OFF; used = 1; began = 0;
    if (!t || set.trail.on || early) away = 0; else if (++away == 600) t->less();       // (not shown for a while: what it had ready for its next picture is given back)
    if (way != Both::FRONT) under.free();
    if (way == Both::OFF) { bigs[1].free(); plains[1].free(); view(0, target, 0, 0, w, h, song && set.trail.on && t, false, s, t, song, time, set, ssaa, early); }
    else {
        const Both b(way, w, h); unsigned on = target;
        if (way == Both::FRONT) {     // (the flat view goes into a picture of its own, which the 3D one has behind it)
            if (under.w != w || under.h != h) { under.free(); under.make(w, h, false); }
            if (under.id) { on = under.id; glBindFramebuffer(GL_FRAMEBUFFER, on); glViewport(0, 0, w, h); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); }
        }
        glBindFramebuffer(GL_FRAMEBUFFER, target); glViewport(0, 0, w, h); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
        view(1, on, b.flatX, h - b.flatY - b.h, b.w, b.h, false, true, s, t, song, time, set, own ? Both::samples(set, false, ssaa) : ssaa, early); view(0, target, b.deepX, h - b.deepY - b.h, b.w, b.h, true, true, s, t, song, time, set, own ? Both::samples(set, true, ssaa) : ssaa, early);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, target); glViewport(0, 0, w, h);       // (what comes over it goes by the whole picture)
    if (song && set.graphs.on) { Stats::graphs(graphs, set, *song, time, w, h, density); plots(w, h); }
}
/// One of the two views, w x h pixels of target from X, Y on (from its lower left corner). me: which buffers it has; part: target is black already, and holds the other view too.
void Painter::view(int me, unsigned target, int X, int Y, int w, int h, bool space, bool part, Scene *s, Trail *t, const Song *song, int64_t time, const Settings &set, int ssaa, Early::Shot *early) {
    const LookSettings look = song && !space && lean >= 0 ? set.lit() : set.look; Buf &big = bigs[me], &plain = plains[me]; const unsigned end = target; int x0 = X, y0 = Y; bool more = song && look.after() && (space || Both::way(set) != Both::FRONT || look.bloom != set.look.bloom);        // (what is done with the whole picture is done once)
    int n = 1, W = w, H = h, bands = 1, tall = h;
    if (song) for (n = std::max(1, std::min(+MOST, ssaa)); n > 1; n--) {
        if (w == limW && h == limH && n > lim) continue;
        if (!room) { GLint a = 0, b = 0; glGetIntegerv(GL_MAX_TEXTURE_SIZE, &a); glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &b); room = std::max(64, std::min(a, b)); }
        const int top = most ? std::min(room, most) : room; const double f = std::min((double)n, std::min((double)top / w, (double)top / h)); if (f < 1.2) { n = 1; break; }     // (as much finer as there is room for)
        W = (int)(w * f); H = (int)(h * f);
        // (a large one takes hundreds of megabytes: then it is made in bands, one after another in the same room)
        const bool even = W == w * n && H == h * n; bands = even ? (int)std::min<int64_t>(8, std::max<int64_t>(1, ((int64_t)W * H * (space ? 8 : 4) + band - 1) / band)) : 1; tall = (h + bands - 1) / bands; const int T = bands > 1 ? tall * n : H;
        if (big.w != W || big.h != T || big.deep != space) { big.free(); big.make(W, T, space); }
        if (big.id) break;
        limW = w; limH = h; lim = n - 1;        // (for this size, more than lim does not work)
    }
    if (n == 1) { big.free(); W = w; H = h; bands = 1; tall = h; }
    if (more) { const bool deep = space && n == 1; if (plain.w != w || plain.h != h || plain.deep != deep) { plain.free(); more = plain.make(w, h, deep); } if (more) { target = plain.id; x0 = y0 = 0; } } else plain.free();
    if (!part || !began) began = seconds(); if (n >= used) { used = n; finer = (double)W / w; } if (!space) flatUsed = n; Early::Shot *e = early && early->is(w, h, n, time, space) ? early : nullptr;
    if (space) { t->gloss = set.look.shine(); if (!e) t->build(set.trail, set.view, w, h, time); if (!part) began = seconds(); if (set.look.rays) rays(*t, set, w, h); }      // (what is too small to be seen is left out by the size it is shown at)
    Sparks *f = nullptr; const float m[] = { 2.f / (w * n), 0, 0, 0, 0, -2.f / (h * n), 0, 0, 0, 0, 1, 0, -1, 1, 0, 1 };
    if (song) {
        if (space) { if (set.look.sparks) { f = e ? &e->sparks : &sparks(0, t->from()); if (!e) f->deep(*t, s->tints(set.view), set.look, time); } }
        else if (s) {
            s->gloss = set.look.shine(); if (!e) s->build(q, set.view, w * n, h * n, n, time); if (!part) began = seconds(); if (set.look.sparks || set.look.keys) { f = e ? &e->flat : &sparks(1, s->from()); if (!e) f->flat(*s, set.view, set.look, time); }
            if (!set.view.falling && skinTexture) { glDeleteTextures(1, &skinTexture); skinTexture = 0; skinOf = nullptr; }
        }
    }
    for (int k = 0; k < bands; k++) {
        const int from = std::min(k * tall, h - tall);       // (the last one begins a little earlier where they don't fit)
        glBindFramebuffer(GL_FRAMEBUFFER, n > 1 ? big.id : target); glViewport(n > 1 ? 0 : x0, n > 1 ? -from * n : y0, W, H); if (!part || n > 1 || more) { glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); }       // (else it is black already, and the other view may be beside it)
        if (song) {
            if (space) { behind(w, h, (float)(part && under.id ? set.trail.pfaLight : set.trail.picLight) / 100); if (set.look.rays && shine) blend(0); trail(*t, set); if (f) dots(f->dots, t->camera); }
            else if (s) { quads(w * n, h * n, e ? e->q : q); if (f) dots(f->dots, m); }
        }
        if (n > 1) {
            const int toX = more ? 0 : X, toY = more ? 0 : Y; glBindFramebuffer(GL_FRAMEBUFFER, target); glViewport(toX, toY + from, w, tall);
            if (W == w * n && H == h * n) mean(n, big); else shrink((double)W / w, big);
        }
    }
    if (more) after(end, plain.texture, X, Y, w, h, look);
}
static void draw(int parts, const float *p, const uint32_t *c) {
    glEnableVertexAttribArray(POS); glEnableVertexAttribArray(COL); glVertexAttribPointer(POS, parts, GL_FLOAT, GL_FALSE, 0, p); glVertexAttribPointer(COL, 4, GL_UNSIGNED_BYTE, GL_TRUE, 0, c);
}
/// s, one of the Synthesia view's pictures, is there to draw with.
bool Painter::skin(const Skin &s) {
    if (!skinProg) skinProg = program("attribute vec2 p; attribute vec4 c; attribute vec2 u; uniform vec2 s; varying mediump vec4 v; varying highp vec2 t; void main() { v = c; t = u; gl_Position = vec4(p.x * s.x - 1.0, 1.0 - p.y * s.y, 0.0, 1.0); }",
        "precision mediump float; varying mediump vec4 v; varying highp vec2 t; uniform sampler2D skin; void main() { vec4 x = texture2D(skin, t);"
        " if (v.a > 0.625) gl_FragColor = vec4(v.rgb * x.rgb, 1.0) * (x.a * (1.0 - (1.0 - v.a) * 4.04762)); else if (v.a > 0.375) gl_FragColor = vec4(v.rgb * x.rgb * x.a, 0.0);"
        " else gl_FragColor = vec4(mix(2.0 * x.rgb * v.rgb, 1.0 - 2.0 * (1.0 - x.rgb) * (1.0 - v.rgb), step(0.5, x.rgb)), 1.0) * (x.a * (1.0 - v.a * 4.04762)); }");
    glActiveTexture(GL_TEXTURE0); if (skinTexture && skinOf == &s) { glBindTexture(GL_TEXTURE_2D, skinTexture); return true; }
    const auto b = s.pixels(false); if (b->empty()) return false; if (!skinTexture) glGenTextures(1, &skinTexture); glBindTexture(GL_TEXTURE_2D, skinTexture); smooth(); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, s.w, s.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, b->data()); skinOf = &s; return true;
}
void Painter::quads(int w, int h, const Quads &q) {
    const int first = q.skin && skin(*q.skin) ? std::min(q.plain, q.n) : q.n; if (first > 0) quads(w, h, q, 0, first, false); if (first < q.n) quads(w, h, q, first, q.n, true);
}
void Painter::quads(int w, int h, const Quads &q, int from, int end, bool pictures) {
    const unsigned by = pictures ? skinProg : prog; glUseProgram(by); glUniform2f(glGetUniformLocation(by, "s"), 2.f / w, 2.f / h);
    if (pictures) { glEnableVertexAttribArray(UV); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); }
    for (int at = from; at < end; at += BATCH) { const int n = std::min(BATCH, end - at); draw(2, &q.xy[at * 8], &q.abgr[at * 4]); if (pictures) glVertexAttribPointer(UV, 2, GL_FLOAT, GL_FALSE, 0, &q.uv[at * 8]); glDrawElements(GL_TRIANGLES, n * 6, GL_UNSIGNED_SHORT, idx.data()); }
    if (pictures) { glDisableVertexAttribArray(UV); glDisable(GL_BLEND); } glDisableVertexAttribArray(POS); glDisableVertexAttribArray(COL);
}
/// The graphs, see-through, over the picture.
void Painter::plots(int w, int h) {
    const int all = (int)graphs.argb.size(); if (!all) return;
    xy.resize(all * 8); col.resize(all * 4);
    for (int i = 0; i < all; i++) {
        const float *r = &graphs.rect[i * 4], a = r[0], b = r[1], c = a + r[2], d = b + r[3], p[] = { a, b, c, b, c, d, a, d }; memcpy(&xy[i * 8], p, sizeof p);
        const uint32_t k = graphs.argb[i]; for (int j = 0; j < 4; j++) col[i * 4 + j] = (k & 0xFF00FF00u) | (k & 255) << 16 | (k >> 16 & 255);
    }
    glUseProgram(prog); glUniform2f(glGetUniformLocation(prog, "s"), 2.f / w, 2.f / h); glEnable(GL_BLEND); glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE);
    for (int at = 0; at < all; at += BATCH) { const int n = std::min(BATCH, all - at); draw(2, &xy[at * 8], &col[at * 4]); glDrawElements(GL_TRIANGLES, n * 6, GL_UNSIGNED_SHORT, idx.data()); }
    glDisableVertexAttribArray(POS); glDisableVertexAttribArray(COL); glDisable(GL_BLEND);
}

// ------------------------------------------------------------------ pictures off the screen

bool Painter::Buf::make(int W, int H, bool deep) {
    GLint most = 0, m2 = 0; glGetIntegerv(GL_MAX_TEXTURE_SIZE, &most); glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &m2); if (W > std::min(most, m2) || H > std::min(most, m2)) return false;
    while (glGetError() != GL_NO_ERROR) { /* an old one */ }
    w = W; h = H; this->deep = deep; glGenTextures(1, &texture); glBindTexture(GL_TEXTURE_2D, texture); smooth(); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glGenRenderbuffers(1, &depth); glGenFramebuffers(1, &id); glBindFramebuffer(GL_FRAMEBUFFER, id); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    if (!deep) { if (glGetError() == GL_NO_ERROR && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) return true; free(); return false; }
    for (GLenum d : { (GLenum)0x81A6, (GLenum)GL_DEPTH_COMPONENT16 }) {      // (24 bits, or the 16 that every chip has)
        glBindRenderbuffer(GL_RENDERBUFFER, depth); glRenderbufferStorage(GL_RENDERBUFFER, d, w, h); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
        if (glGetError() == GL_NO_ERROR && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) return true;
    }
    free(); return false;
}
void Painter::Buf::free() { if (id) { glDeleteFramebuffers(1, &id); glDeleteRenderbuffers(1, &depth); glDeleteTextures(1, &texture); } id = 0; w = h = 0; }
/// Each pixel the mean of the n x n of big it covers. (between two pixels the chip itself gives their mean)
void Painter::mean(int n, const Buf &big) {
    if (!boxes[n]) {
        std::string b = "precision highp float; varying highp vec2 t; uniform sampler2D box; uniform vec2 one; void main() { vec3 c = vec3(0.0);"; const int taps = n % 2 == 0 ? n / 2 : n; const double step = (double)n / taps; char s[120];
        for (int y = 0; y < taps; y++) for (int x = 0; x < taps; x++) { snprintf(s, sizeof s, " c += texture2D(box, t + one * vec2(%.1f, %.1f)).rgb;", (x + 0.5) * step - n / 2.0, (y + 0.5) * step - n / 2.0); b += s; }
        b += " gl_FragColor = vec4(c / " + std::to_string(taps * taps) + ".0, 1.0); }"; boxes[n] = program("attribute vec2 p; attribute vec2 u; varying highp vec2 t; void main() { t = u; gl_Position = vec4(p, 0.0, 1.0); }", b.c_str());
    }
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, big.texture); glUseProgram(boxes[n]); glUniform2f(glGetUniformLocation(boxes[n], "one"), 1.f / big.w, 1.f / big.h); static const float p[] = { -1, -1, 1, -1, 1, 1, -1, 1 };
    glEnableVertexAttribArray(POS); glEnableVertexAttribArray(UV); glVertexAttribPointer(POS, 2, GL_FLOAT, GL_FALSE, 0, p); glVertexAttribPointer(UV, 2, GL_FLOAT, GL_FALSE, 0, uv.data());
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, idx.data()); glDisableVertexAttribArray(POS); glDisableVertexAttribArray(UV);
}

/// The same where it is not a whole number of pixels to one: 4 x 4 places spread over what a pixel covers.
void Painter::shrink(double f, const Buf &big) {
    if (!free_) {
        std::string b = "precision highp float; varying highp vec2 t; uniform sampler2D photo; uniform vec2 one; void main() { vec3 c = vec3(0.0);"; char s[120];
        for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) { snprintf(s, sizeof s, " c += texture2D(photo, t + one * vec2(%.3f, %.3f)).rgb;", (x + 0.5) / 4 - 0.5, (y + 0.5) / 4 - 0.5); b += s; }
        free_ = program(THROUGH, (b + " gl_FragColor = vec4(c / 16.0, 1.0); }").c_str());
    }
    glUseProgram(free_); glUniform2f(glGetUniformLocation(free_, "one"), (float)(f / big.w), (float)(f / big.h)); sheet(free_, big.texture, 1, -1, 1);
}

// ------------------------------------------------------------------ the 3D view

void Painter::picture(int w, int h, const u8 *rgba) {
    if (photo) { glDeleteTextures(1, &photo); photo = 0; }
    hand.picture(std::max(0, w), std::max(0, h), rgba);
    if (w < 1 || h < 1) return;
    photoW = w; photoH = h; glGenTextures(1, &photo); glBindTexture(GL_TEXTURE_2D, photo); smooth(); glPixelStorei(GL_UNPACK_ALIGNMENT, 1); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
}
/// A texture from -x to x across and from y0 (its first row) to y1.
void Painter::sheet(unsigned p, unsigned texture, float x, float y0, float y1) {
    const float at[] = { -x, y0, x, y0, x, y1, -x, y1 }; glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, texture); glUseProgram(p);
    glEnableVertexAttribArray(POS); glEnableVertexAttribArray(UV); glVertexAttribPointer(POS, 2, GL_FLOAT, GL_FALSE, 0, at); glVertexAttribPointer(UV, 2, GL_FLOAT, GL_FALSE, 0, uv.data());
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, idx.data()); glDisableVertexAttribArray(POS); glDisableVertexAttribArray(UV);
}
/// The user's picture, as large as it takes to fill the frame.
void Painter::through(unsigned texture, float light) {
    if (!photoProg) photoProg = program(THROUGH, "precision mediump float; varying highp vec2 t; uniform sampler2D photo; uniform float light; void main() { gl_FragColor = vec4(texture2D(photo, t).rgb * light, 1.0); }");
    glUseProgram(photoProg); glUniform1f(glGetUniformLocation(photoProg, "light"), light); sheet(photoProg, texture, 1, -1, 1);
}
void Painter::behind(int w, int h, float light) {
    if (under.id) { through(under.texture, light); return; } if (!photo) return;
    if (!photoProg) photoProg = program(THROUGH, "precision mediump float; varying highp vec2 t; uniform sampler2D photo; uniform float light; void main() { gl_FragColor = vec4(texture2D(photo, t).rgb * light, 1.0); }");
    const float a = photoW * (float)h / (photoH * (float)w), y = std::max(1.f, 1 / a); glUseProgram(photoProg); glUniform1f(glGetUniformLocation(photoProg, "light"), light); sheet(photoProg, photo, std::max(1.f, a), y, -y);
}
bool Painter::grab(u8 *to, size_t stride, int w, int h, Scene *s, Trail *t, const Song *song, int64_t time, float density, const Settings &set, int ssaa) {
    if (soft) {
        hand.frame(w, h, s, t, song, time, density, set, ssaa, graphs, own); used = hand.used; const uint32_t *p = hand.pix.data();
        for (int y = 0; y < h; y++) { uint32_t *o = (uint32_t *)(to + y * stride); for (int x = 0; x < w; x++, p++) o[x] = (*p & 0xFF00FF00u) | (*p & 255) << 16 | (*p >> 16 & 255); }
        return true;
    }
    if (spare.w != w || spare.h != h) { spare.free(); if (!spare.make(w, h)) return false; }
    frame(spare.id, w, h, s, t, song, time, density, set, ssaa, early); row.resize((size_t)w * h * 4); glPixelStorei(GL_PACK_ALIGNMENT, 1); while (glGetError() != GL_NO_ERROR) { /* an old one */ }
    bool turned = true; glReadPixels(0, 0, w, h, 0x80E1, GL_UNSIGNED_BYTE, row.data()); if (glGetError() != GL_NO_ERROR) { turned = false; glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, row.data()); }        // (0x80E1: blue first)
    for (int y = 0; y < h; y++) {
        const u8 *a = row.data() + (size_t)(h - 1 - y) * w * 4; u8 *b = to + y * stride; if (turned) { memcpy(b, a, (size_t)w * 4); continue; }
        for (int x = 0; x < w; x++, a += 4, b += 4) { b[0] = a[2]; b[1] = a[1]; b[2] = a[0]; b[3] = a[3]; }
    }
    return true;
}
bool Painter::hidden(int w, int h, Early::Shot &e, const Song *song, int64_t time, float density, const Settings &set, int ssaa) {
    if (soft) return false;
    if (spare.w != w || spare.h != h) { spare.free(); if (!spare.make(w, h)) return false; }
    frame(spare.id, w, h, &e.scene, &e.trail, song, time, density, set, ssaa, &e); return true;
}
void Painter::send(unsigned target, int w, int h, const std::vector<Lay> &over) {
    if (!showProg) showProg = program(THROUGH, "precision mediump float; varying highp vec2 t; uniform sampler2D photo; void main() { gl_FragColor = vec4(texture2D(photo, t).rgb, 1.0); }");
    glBindFramebuffer(GL_FRAMEBUFFER, target); glViewport(0, 0, w, h); sheet(showProg, spare.texture, 1, 1, -1); if (over.empty()) return;
    if (!laid) laid = program(THROUGH, "precision mediump float; varying highp vec2 t; uniform sampler2D photo; void main() { gl_FragColor = texture2D(photo, t); }");
    glEnable(GL_BLEND); glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE); glUseProgram(laid); glEnableVertexAttribArray(POS); glEnableVertexAttribArray(UV); glVertexAttribPointer(UV, 2, GL_FLOAT, GL_FALSE, 0, uv.data());
    for (const Lay &o : over) { const float a = 2.f * o.x / w - 1, b = 2.f * o.y / h - 1, c = 2.f * (o.x + o.w) / w - 1, d = 2.f * (o.y + o.h) / h - 1, p[] = { a, b, c, b, c, d, a, d }; glBindTexture(GL_TEXTURE_2D, o.texture); glVertexAttribPointer(POS, 2, GL_FLOAT, GL_FALSE, 0, p); glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, idx.data()); }
    glDisableVertexAttribArray(POS); glDisableVertexAttribArray(UV); glDisable(GL_BLEND);
}
void Painter::trail(Trail &t, const Settings &set) {
    const float strength = (float)set.trail.auraStrength;
    glDepthMask(GL_TRUE); glClear(GL_DEPTH_BUFFER_BIT); glEnable(GL_DEPTH_TEST); glDepthFunc(GL_ALWAYS);       // (the notes in their order; the keyboard by depth)
    glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);        // (the far ones are see-through where there are gaps between them)
    for (const Mesh &m : t.notes) mesh(m, t.camera, 0, set.look.fade ? (float)(set.look.fadeStrength / 100 * 8 / (t.reach + 2)) : 0);
    if (set.look.rays && shine) { glDepthMask(GL_FALSE); blend(1); glDepthMask(GL_TRUE); }
    glDisable(GL_BLEND);
    if (t.auraFirst) glow(t, strength);
    glDepthFunc(GL_LESS); mesh(t.keys, t.camera, 0);
    if (!t.auraFirst) { glDepthFunc(GL_ALWAYS); glow(t, strength); }
    glDisable(GL_DEPTH_TEST);
}
/// Those of one view (0: 3D, 1: flat).
Sparks &Painter::sparks(int i, const std::shared_ptr<Song> &s) { if (!flying[i] || flying[i]->song != s) flying[i].reset(new Sparks(s)); return *flying[i]; }
/// Sparks and light, added to the picture; m: where they are in it.
void Painter::dots(const Mesh &d, const float *m) {
    if (!d.n) return;
    if (!dotProg) dotProg = program(shine::DOT_V, shine::DOT_F);
    glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_COLOR); glUseProgram(dotProg); glUniformMatrix4fv(glGetUniformLocation(dotProg, "m"), 1, GL_FALSE, m); glEnableVertexAttribArray(UV); glVertexAttribPointer(UV, 2, GL_FLOAT, GL_FALSE, 0, uv.data());
    for (int at = 0; at < d.n; at += BATCH) { const int n = std::min(BATCH, d.n - at); draw(3, &d.xyz[(size_t)at * 12], &d.abgr[(size_t)at * 4]); glDrawElements(GL_TRIANGLES, n * 6, GL_UNSIGNED_SHORT, idx.data()); }
    glDisableVertexAttribArray(POS); glDisableVertexAttribArray(COL); glDisableVertexAttribArray(UV); glDisable(GL_BLEND);
}
void Painter::glow(Trail &t, float strength) {
    if (!t.aura.n) return;
    glEnable(GL_BLEND); glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ONE, GL_ONE); glDepthMask(GL_FALSE); mesh(t.aura, t.camera, std::max(0.01f, strength)); glDepthMask(GL_TRUE); glDisable(GL_BLEND);
}
void Painter::mesh(const Mesh &m, const float *camera, float strength, float fade) {
    if (!m.n) return;
    const bool glows = strength > 0; const GLuint p = glows ? lit : solid; glUseProgram(p); glUniformMatrix4fv(glGetUniformLocation(p, "m"), 1, GL_FALSE, camera); if (!glows) glUniform1f(glGetUniformLocation(p, "fade"), fade);
    if (glows) { glUniform1f(glGetUniformLocation(p, "strength"), strength); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, ring); glEnableVertexAttribArray(UV); glVertexAttribPointer(UV, 2, GL_FLOAT, GL_FALSE, 0, uv.data()); }
    for (int at = 0; at < m.n; at += BATCH) { const int n = std::min(BATCH, m.n - at); draw(3, &m.xyz[at * 12], &m.abgr[at * 4]); glDrawElements(GL_TRIANGLES, n * 6, GL_UNSIGNED_SHORT, idx.data()); }
    glDisableVertexAttribArray(POS); glDisableVertexAttribArray(COL); if (glows) glDisableVertexAttribArray(UV);
}
