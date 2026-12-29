// Every setting of the app, and its words for the statistics: Prefs.java and Stats.java, without what iOS has no use for.
#pragma once
#include "Graphs.h"
#include "Synth.h"
#include "Trail.h"
#include "Sparks.h"

/// The Graphics page: what is done to the picture on its way to the screen. All off at first: each costs the graphics chip time.
struct LookSettings : SparkSettings {
    bool bloom = false, rays = false, fade = false, corners = false, colours = false, gloss = false; int quality = 1; double glossStrength = 60;
    double bloomStrength = 100, bloomSize = 50, bloomFrom = 35, reflection = 80, rough = 8, light = 100, fadeStrength = 40, cornerStrength = 50, brightness = 100, contrast = 100, saturation = 100;
    bool after() const { return bloom || corners || colours; }       // (what is done with the whole picture)
    bool any() const { return after() || rays || fade || keys || sparks; }
    float shine() const { return gloss ? (float)glossStrength / 100 : 0; }
    /// Ready-made choices, from none to all. (Colours and the fading stay as they are)
    static const int PRESETS = 5; static const char *presetName(int i) { static const char *const N[PRESETS] = { "Off (as the originals)", "Low", "Medium", "High", "Ultra" }; return N[i]; }
    void preset(int i) {
        const LookSettings n; gloss = keys = i >= 1; bloom = sparks = i >= 2; rays = corners = i >= 3; quality = i >= 4 ? 2 : n.quality; cornerStrength = 35; sparkAmount = i >= 4 ? 150 : n.sparkAmount;
        glossStrength = 45; keyLight = n.keyLight; sparkSize = n.sparkSize; bloomStrength = 60; bloomSize = n.bloomSize; bloomFrom = 50; reflection = n.reflection; rough = n.rough; light = n.light;
    }
    /// Which one of them this is; -1: none. What is off counts only as off.
    int preset() const {
        for (int i = 0; i < PRESETS; i++) {
            LookSettings n; n.preset(i); if (gloss != n.gloss || keys != n.keys || bloom != n.bloom || sparks != n.sparks || rays != n.rays || corners != n.corners) continue;
            if ((!gloss || glossStrength == n.glossStrength) && (!keys || keyLight == n.keyLight) && (!sparks || (sparkAmount == n.sparkAmount && sparkSize == n.sparkSize)) && (!corners || cornerStrength == n.cornerStrength) && (!bloom || (bloomStrength == n.bloomStrength && bloomSize == n.bloomSize && bloomFrom == n.bloomFrom)) && (!rays || (quality == n.quality && reflection == n.reflection && rough == n.rough && light == n.light))) return i;
        }
        return -1;
    }
    template <class F> void each(F f) { f("bloom", bloom); f("rays", rays); f("fade", fade); f("corners", corners); f("colours", colours); f("quality", quality); f("bloomStrength", bloomStrength); f("bloomSize", bloomSize); f("bloomFrom", bloomFrom); f("reflection", reflection); f("rough", rough); f("light", light);
        f("fadeStrength", fadeStrength); f("cornerStrength", cornerStrength); f("brightness", brightness); f("contrast", contrast); f("saturation", saturation); f("gloss", gloss); f("keys", keys); f("sparks", sparks); f("glossStrength", glossStrength); f("keyLight", keyLight); f("sparkAmount", sparkAmount); f("sparkSize", sparkSize); }
};
struct Settings {
    ViewSettings view; TrailSettings trail; GraphSettings graphs; SynthSettings synth; LookSettings look;
    int stats = 1 | 1 << 3 | 1 << 4 | 1 << 5 | 1 << 6 | 1 << 7, statCorner = 0, statPx = 12; bool statBack = true, statShadow = true;
    bool prerender = true, whole = false, degrade = true, collapse = false, velFloor = false; int ahead = 30, minVel = 20;
    bool glass = true, lightTheme = false, keepToolbar = false, startPaused = false; double skipSecs = 5;
    bool adapt = true;      // (the picture gets simpler while the device can't keep up)
    bool both = false; int two = 1;        // (both views at once, where the 3D view is on; two: how, Both::SIDE and so on)
    int ssPfa = 2, ssTrail = 2; enum { SCREEN, LIMIT, UNLIMITED, FPS_MOST = 1000 }; int fpsMode = SCREEN, fpsLimit = 60, paging = 0;
    double volume = 1; bool mute = false; bool sinc = false, preload = false, autoLoad = true; int sincPoints = 8; double knob = 1;
    int vidW = 1920, vidH = 1080, vidFps = 60, vidRate = 30, vidSsaa = 0, arts = 1; bool vidHevc = false, vidStats = true, memClose = false;
    bool cpuDraw = false, vidCpu = false;       // (the processor draws the picture, and the videos' ones; for the synth: synth.gpu)      // (vidRate: megabits a second; vidSsaa 0: as on the screen)
    Settings();
    /// What is done with the whole picture of the flat view: look, and for the neon Synthesia view its bloom.
    LookSettings lit() const {
        LookSettings g = look; const double by = view.syn.v[syn::N_BLOOM]; if (!view.falling || !view.neon || !view.syn.on(syn::N_FX) || by <= 0) return g;
        g.bloomStrength = std::max(look.bloom ? look.bloomStrength : 0, by * 16); if (!look.bloom) { g.bloomSize = std::min(100.0, view.syn.v[syn::N_SPREAD] * 1.6); g.bloomFrom = 40; } g.bloom = true; return g;
    }
    template <class F> void own(F f) {
        f("stats", stats); f("statCorner", statCorner); f("statPx", statPx); f("statBack", statBack); f("statShadow", statShadow); f("prerender", prerender); f("whole", whole); f("degrade", degrade); f("collapse", collapse); f("velFloor", velFloor); f("ahead", ahead); f("minVel", minVel); f("arts", arts);
        f("light", lightTheme); f("glass", glass); f("cpuDraw", cpuDraw); f("vidCpu", vidCpu); f("gpuSynth", synth.gpu); f("keepToolbar", keepToolbar); f("startPaused", startPaused); f("skipSecs", skipSecs); f("adapt", adapt); f("both", both); bool over = two == 2; f("over", over); if (over) two = 2; f("two", two); f("ssPfa", ssPfa); f("ssTrail", ssTrail); f("fpsMode", fpsMode); f("fpsLimit", fpsLimit); f("volume", volume); f("mute", mute);
        f("paging", paging); f("autoLoad", autoLoad); f("sinc", sinc); f("preload", preload); f("sincPoints", sincPoints); f("knob", knob); f("vidW", vidW); f("vidH", vidH); f("vidFps", vidFps); f("vidRate", vidRate); f("vidSsaa", vidSsaa); f("vidHevc", vidHevc); f("vidStats", vidStats); f("memClose", memClose);
        SynthSettings &s = synth; f("rate", s.rate); f("voices", s.voices); f("threads", s.threads); f("maxCpu", s.maxCpu); f("nps", s.nps); f("effects", s.effects); f("mono", s.mono); f("noFade", s.noFade); f("rampIn", s.rampIn); f("linAttMod", s.linAttMod); f("linDecVol", s.linDecVol);
        f("noGenLimits", s.noGenLimits); f("oldestOff", s.oldestOff); f("limit88", s.limit88); f("keepMode", s.keepMode); f("fullVelocity", s.fullVelocity); f("ignoreAll", s.ignoreAll); f("ignoreNotes", s.ignoreNotes); f("ignoreLo", s.ignoreLo); f("ignoreHi", s.ignoreHi);
        f("overrideLength", s.overrideLength); f("length", s.length); f("delayOff", s.delayOff); f("offDelay", s.offDelay); f("transpose", s.transpose); f("cents", s.cents); f("reverb", s.reverb); f("chorus", s.chorus); f("limiter", s.limiter);
    }
    /// As lines of name=value; load leaves what the text does not name, or not rightly.
    std::string save(); void load(const std::string &text);
    void playerDefaults(); void synthDefaults(); void fix();
    /// The synth's settings as the switches on screen combine to.
    SynthSettings forSynth() const { SynthSettings s = synth; s.points = sinc ? sincPoints : 1; s.volume = knob; return s; }
};
/// Where the two views are in a w x h picture that shows both: beside each other, the PFA view at the left; or one above the other, it below; or the 3D view in front of it. Both are of one size.
struct Both {
    enum { OFF, SIDE, OVER, FRONT };
    int w, h, flatX, flatY, deepX, deepY;       // (each view's size, and where its left upper corner is)
    Both(int way, int W, int H) {
        const int gap = way == OFF || way == FRONT ? 0 : std::max(2, std::min(W, H) / 200);        // (a black line between them)
        w = std::max(1, way == SIDE ? (W - gap) / 2 : W); h = std::max(1, way == OVER ? (H - gap) / 2 : H); flatX = 0; flatY = H - h; deepX = W - w; deepY = 0;
    }
    /// What the pictures show now.
    static int way(const Settings &s) { return s.both && s.trail.on ? std::max<int>(SIDE, std::min<int>(FRONT, s.two)) : OFF; }
    static bool flat(const Settings &s) { return !s.trail.on || s.both; }
    /// How much of the picture's height the flat view's keyboard takes at the bottom, on the left side or on the right one.
    static float keys(const Settings &s, bool left) { const int o = way(s); return !s.view.keyboard || !flat(s) || (o == SIDE && !left) ? 0 : o == OVER ? 0.13f : 0.26f; }
    /// The most anti-aliasing that a view on the screen is set to; and that of one view, where most is what there may be.
    static int samples(const Settings &s) { return way(s) != OFF ? std::max(s.ssTrail, s.ssPfa) : s.trail.on ? s.ssTrail : s.ssPfa; }
    static int samples(const Settings &s, bool deep, int most) { return way(s) == OFF ? most : std::min(most, deep ? s.ssTrail : s.ssPfa); }
};
/// 12.5, without zeros at its end.
std::string decimal(double v, int most);
struct Stats {
    static const int LINES = 20;       // (15 and 16 are Android's and Windows'; 17 to 19: names)
    static std::string cpu, gpu, device;      // (told by the app)
    static const char *const LABELS[LINES], *const NAMES[LINES];
    static std::string clock(int64_t us);
    static void values(std::string *v, const Song &s, int64_t t, double fps);
    /// The box's height: 16 of its pixels a line, and 6.
    static float high(const Settings &s, float density) { int n = 0; for (int i = 0; i < LINES; i++) n += s.stats >> i & 1; return n == 0 ? 0 : (6 + 16 * n) * s.statPx * density / 15; }
    static void graphs(Graphs &g, const Settings &s, const Song &song, int64_t time, int w, int h, float density);
};
/// The speed sliders' scales, as the original's: 0 to 1000.
struct Speeds { static double speed(int p); static int toSlider(double d); static double note(int p); static int noteSlider(double d); };
