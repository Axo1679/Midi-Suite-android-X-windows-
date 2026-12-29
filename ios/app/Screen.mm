#import <AVFoundation/AVFoundation.h>
#import <CoreText/CoreText.h>
#import <OpenGLES/EAGL.h>
#import <OpenGLES/EAGLDrawable.h>
#import <OpenGLES/ES2/gl.h>
#import <OpenGLES/ES2/glext.h>
#import <QuartzCore/QuartzCore.h>
#import <sys/sysctl.h>
#import "Video.h"
#import "Fonts.h"
#import "Output.h"
#import "Home.h"
#include <unistd.h>
#include "../core/Pace.h"

void saveSettings(void) { [NSUserDefaults.standardUserDefaults setObject:ns(S.save()) forKey:@"settings"]; }
static UIFont *letters(CGFloat px) { return [UIFont systemFontOfSize:px]; }
static CGFloat textWidth(NSString *s, UIFont *f) { return [s sizeWithAttributes:@{ NSFontAttributeName: f }].width; }

// ------------------------------------------------------------------ the picture

@implementation Picture {
    EAGLContext *_gl; GLuint _frame, _color, _depth; GLint _w, _h; CADisplayLink *_link; std::unique_ptr<Painter> _painter; int _need, _top; BOOL _stuck; double _before, _raised; std::shared_ptr<Song> _song; std::unique_ptr<Scene> _scene; std::unique_ptr<Trail> _trail; std::function<int64_t()> _clock; Act _after;
    BOOL _running, _dirty, _away, _sized, _measure; double _spent, _spentAt; double _began; int _frames; double _since; Pace _pace; int _ease, _slow, _good; int64_t _was;
}
+ (Class)layerClass { return CAEAGLLayer.class; }
- (instancetype)initWithFrame:(CGRect)f {
    if ((self = [super initWithFrame:f])) {
        CAEAGLLayer *l = (CAEAGLLayer *)self.layer; l.opaque = YES; l.drawableProperties = @{ kEAGLDrawablePropertyRetainedBacking: @NO, kEAGLDrawablePropertyColorFormat: kEAGLColorFormatRGBA8 };
        // (drawn at about a desktop screen's density, so lines and outlines are as thick as there)
        _scale = MIN(UIScreen.mainScreen.scale, 1.75); self.contentScaleFactor = _scale; self.isAccessibilityElement = YES; self.accessibilityLabel = @"Picture. Double tap for full screen."; self.backgroundColor = UIColor.blackColor;
        _gl = [[EAGLContext alloc] initWithAPI:kEAGLRenderingAPIOpenGLES2]; [EAGLContext setCurrentContext:_gl];
        NSData *a = [NSData dataWithContentsOfFile:[NSBundle.mainBundle pathForResource:@"aura" ofType:@"raw"]]; std::vector<u8> aura(4096); if (a.length >= 4096) memcpy(aura.data(), a.bytes, 4096);
        _painter.reset(new Painter(aura.data(), [](const std::string &s, float px) { return (float)textWidth(ns(s), letters(px)); }));
        if (const char *g = (const char *)glGetString(GL_RENDERER)) Stats::gpu = g;
        loadPhoto(*_painter); glGenFramebuffers(1, &_frame); glGenRenderbuffers(1, &_color); glGenRenderbuffers(1, &_depth);
        _link = [CADisplayLink displayLinkWithTarget:self selector:@selector(due)]; const float most = (float)self.screenRate;
        if (@available(iOS 15.0, *)) _link.preferredFrameRateRange = CAFrameRateRangeMake(MIN(60, most), most, most); else _link.preferredFramesPerSecond = (NSInteger)most;
        _link.paused = YES; [_link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
    }
    return self;
}
- (int)screenRate { if (@available(iOS 10.3, *)) return (int)UIScreen.mainScreen.maximumFramesPerSecond; return 60; }
- (void)song:(std::shared_ptr<Song>)s { _trail.reset(); _scene.reset(); _song = s; if (s) { _scene.reset(new Scene(s)); _trail.reset(new Trail(s, _scene.get())); } [self redraw]; }
- (void)setClock:(std::function<int64_t()>)c { _clock = c; }
- (void)setAfter:(Act)a { _after = [a copy]; }
- (void)live:(Graphs::Live *)l { _painter->graphs.live = l; }
- (const std::vector<Graphs::Text> &)texts { return _painter->graphs.texts; }
- (double)finer { return _painter->finer; }
- (void)photo { [EAGLContext setCurrentContext:_gl]; loadPhoto(*_painter); [self redraw]; }
- (void)running:(BOOL)on { _running = on; _since = 0; _began = CACurrentMediaTime(); _ease = _slow = _good = 0; if (!on) _fps = 0; [self redraw]; }
- (void)redraw { _dirty = YES; if (!_away) _link.paused = NO; }
- (void)away:(BOOL)away { _away = away; if (away) { _link.paused = YES; [EAGLContext setCurrentContext:_gl]; glFinish(); } else [self redraw]; }
- (void)layoutSubviews {
    [super layoutSubviews]; if (self.bounds.size.width < 1 || self.bounds.size.height < 1) return;
    if (_sized && _w == (GLint)lround(self.bounds.size.width * _scale) && _h == (GLint)lround(self.bounds.size.height * _scale)) return;
    [EAGLContext setCurrentContext:_gl]; glBindFramebuffer(GL_FRAMEBUFFER, _frame); glBindRenderbuffer(GL_RENDERBUFFER, _color); [_gl renderbufferStorage:GL_RENDERBUFFER fromDrawable:(CAEAGLLayer *)self.layer];
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, _color); glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_WIDTH, &_w); glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_HEIGHT, &_h);
    glBindRenderbuffer(GL_RENDERBUFFER, _depth); glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24_OES, _w, _h); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, _depth);
    _sized = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE; _dirty = YES; if (!_away) { [self draw]; _link.paused = NO; }
}
/// SSAA as set, but less while playing where frames come too late: tried again when that may have changed.
- (int)smooth {
    const int want = Both::samples(S); const int64_t key = ((int64_t)_w << 32) + _h * 100 + want + (S.trail.on ? 10 : 0) + Both::way(S) * 20; if (key != _was) { _was = key; _ease = _slow = _good = 0; _need = 12; _stuck = NO; }
    if (!_running) { _painter->lean = 0; return want; }
    // (after the anti-aliasing the effects, then the size; not the flat view's, which does not cost much, and its outlines would get too dark)
    const int fx = S.look.any() && !S.cpuDraw ? 1 : 0; _top = want - 1 + (!S.adapt ? 0 : fx + (_stuck || !S.trail.on ? 0 : Both::way(S) != Both::OFF ? 1 : 3)); _ease = MIN(_ease, _top); const int over = MAX(0, _ease - want + 1); _painter->lean = over == 0 ? 0 : over + 1 - fx; return MAX(1, want - _ease);
}
/// Twice a second, with the frames that came.
- (void)judge {
    const double full = S.fpsMode == Settings::LIMIT ? MIN(S.fpsLimit, 60) : 60; if (CACurrentMediaTime() - _began < 2) { _slow = _good = 0; return; }        // (it has only just begun)
   
    if (_fps < full * 0.85) { _good = 0; if (++_slow >= (_fps < full / 2 ? 2 : 3) && (_painter->used > 1 || _ease < _top)) {
        if (_painter->lean == 3 && _before > 0 && _fps < _before * 1.05) { _stuck = YES; _ease -= 2; _slow = 0; return; }       // (smaller ones don't come sooner: it is not that)
        if (_painter->lean < 2) _before = _fps;
        if (CACurrentMediaTime() - _raised < 8) _need = MIN(240, _need * 2);
        _ease += _fps < full / 4 && _painter->used > 1 ? 2 : 1; _slow = 0; } } else { _slow = 0; if (_ease > 0 && ++_good >= _need) { _ease--; _good = 0; _raised = CACurrentMediaTime(); } }
}
- (void)due {
    if (!_running) { [self draw]; if (!_dirty) _link.paused = YES; return; }
    // over the screen's rate the pictures in between are drawn all the same, and only the last one is shown: iOS shows no more
    const double rate = 1 / MAX(0.001, _link.duration), end = CACurrentMediaTime() + 0.85 / rate; int n = _pace.due(_link.timestamp, rate, S.fpsMode == Settings::LIMIT ? S.fpsLimit : S.fpsMode == Settings::UNLIMITED ? -1 : 0); if (n == 0) return;
    for (double cost = 0; n > 1; n--) { const double a = CACurrentMediaTime(); if (a + cost * 2 > end) break; [self unseen:_song && _clock ? _clock() : 0]; cost = MAX(cost, CACurrentMediaTime() - a); _frames++; }
    [self draw];
}
- (void)unseen:(int64_t)t { if (!_sized || _away) return; _painter->soft = S.cpuDraw; [EAGLContext setCurrentContext:_gl]; try { _painter->unseen(_w, _h, _scene.get(), _trail.get(), _song.get(), t, (float)_scale, S, [self smooth]); } catch (const std::exception &) { } }
- (void)warm {
    if (!_song || !_song->notes) return;
    const int64_t span = (int64_t)(3e6 * S.view.noteSpeed), all = MAX((int64_t)1, _song->totalUs); const int parts = 6;
    for (int p = 0; p < parts; p++) { int64_t best = all * p / parts, most = -1; for (int i = 0; i < 300; i++) { const int64_t t = all * p / parts + all / parts * i / 300, n = _song->passed(t + span) - _song->passed(t) + _song->polyphony(t); if (n > most) { most = n; best = t; } } [self unseen:best]; }
    [self unseen:0]; [self redraw];
}
- (CGRect)graphs {
    const Graphs &g = _painter->graphs; if (g.rect.empty()) return CGRectZero;
    float a = 1e9f, b = a, c = 0, d = 0; for (size_t i = 0; i + 3 < g.rect.size(); i += 4) { a = MIN(a, g.rect[i]); b = MIN(b, g.rect[i + 1]); c = MAX(c, g.rect[i] + g.rect[i + 2]); d = MAX(d, g.rect[i + 1] + g.rect[i + 3]); }
    for (const Graphs::Text &t : g.texts) { a = MIN(a, t.x); b = MIN(b, t.y); c = MAX(c, t.x + t.px * 0.7f * t.s.size()); d = MAX(d, t.y + t.px * 1.4f); }
    return CGRectMake(floor(a / _scale), floor(b / _scale), ceil((c - a) / _scale) + 2, ceil((d - b) / _scale) + 2);
}
- (void)draw {
    if (!_sized || _away) return;
    _dirty = NO; [EAGLContext setCurrentContext:_gl]; const int64_t t = _song && _clock ? _clock() : 0;
    const bool ask = _measure; if (ask) glFinish();        // (twice a second: how long the graphics chip is at one picture, from the first thing it is given on; and what it does for the synth)
    _painter->soft = S.cpuDraw;
    try { _painter->frame(_frame, _w, _h, _scene.get(), _trail.get(), _song.get(), t, (float)_scale, S, [self smooth]); } catch (const std::exception &) { /* (no memory for this one) */ }
    if (ask) { _measure = NO; glFinish(); const double b = seconds(), done = Gpu::spent, sound = _spentAt == 0 ? 0 : (done - _spent) * 100 / (b - _spentAt); _spent = done; _spentAt = b; _gpu += (MIN(100, (b - _painter->began) * 100 * _fps + sound) - _gpu) * (_gpu == 0 ? 1 : 0.4); }
    glBindFramebuffer(GL_FRAMEBUFFER, _frame); const GLenum gone[] = { GL_DEPTH_ATTACHMENT }; glDiscardFramebufferEXT(GL_FRAMEBUFFER, 1, gone); glBindRenderbuffer(GL_RENDERBUFFER, _color); [_gl presentRenderbuffer:GL_RENDERBUFFER];
    _frames++; const double now = CACurrentMediaTime(); if (_since == 0) { _since = now; _frames = 0; } else if (now - _since > 0.5) { _fps = _frames / (now - _since); _frames = 0; _since = now; if (_running) [self judge]; _measure = _running && (S.stats >> 13 & 1); }
    if (_after) _after();
}
@end

/// The words over the picture: the statistics box, and the graphs'.
@interface Words : UIView
@property(nonatomic, copy) void (^draw)(CGSize);
@end
@implementation Words
- (instancetype)initWithFrame:(CGRect)f { if ((self = [super initWithFrame:f])) { self.opaque = NO; self.backgroundColor = UIColor.clearColor; self.userInteractionEnabled = NO; self.contentMode = UIViewContentModeRedraw; } return self; }
- (void)drawRect:(CGRect)r { if (_draw) _draw(self.bounds.size); }
@end

@implementation Cover { UIView *_glass; UIScrollView *_scroll; Column *_in; CGFloat _wide; }
- (instancetype)initWith:(Column *)c width:(CGFloat)w {
    if ((self = [super initWithFrame:CGRectZero])) { _in = c; _wide = w; self.backgroundColor = [UIColor colorWithWhite:0 alpha:0.8]; self.accessibilityViewIsModal = YES; _scroll = [UIScrollView new]; if (S.glass) { _glass = glass(28); [self addSubview:_glass]; self.backgroundColor = [UIColor colorWithWhite:0 alpha:0.45]; } else { c.backgroundColor = look().bg; c.layer.borderWidth = 1; c.layer.borderColor = look().line.CGColor; } c.pad = UIEdgeInsetsMake(16, 20, 16, 20); [_scroll addSubview:c]; [self addSubview:_scroll]; }
    return self;
}
- (void)layoutSubviews { [super layoutSubviews]; const CGSize s = self.bounds.size; const CGFloat w = MIN(_wide, s.width - 24), h = [_in sizeThatFits:CGSizeMake(w, CGFLOAT_MAX)].height, see = MIN(h, s.height - 80); _in.frame = CGRectMake(0, 0, w, h); _scroll.contentSize = CGSizeMake(w, h); _scroll.frame = CGRectMake(round((s.width - w) / 2), round((s.height - see) / 2), w, see); _glass.frame = _scroll.frame; _scroll.layer.cornerRadius = _glass ? 28 : 0; _scroll.clipsToBounds = YES; }
@end

/// A toolbar button.
@interface Icon : UIControl
@property(nonatomic) BOOL lit;
- (instancetype)initWith:(int)kind say:(NSString *)say act:(Act)a;
@end
@implementation PitchView { __weak Screen *_on; Bar *_bars[2]; UILabel *_says[2]; }
static const int MOST[2] = { 24, 100 };
- (instancetype)initWithScreen:(Screen *)s {
    if (!(self = [super init])) return nil;
    _on = s; __weak PitchView *me = self;
    for (int i = 0; i < 2; i++) {
        NSString *n = i ? @"Pitch" : @"Semitones"; Row *r = [Row new]; [r add:text(n) width:84]; Btn *less = [[Btn alloc] initWith:@"\u2212" act:^{ [me set:i to:[me now:i] - 1]; }], *more = [[Btn alloc] initWith:@"+" act:^{ [me set:i to:[me now:i] + 1]; }];
        less.accessibilityLabel = [n stringByAppendingString:@" down"]; more.accessibilityLabel = [n stringByAppendingString:@" up"]; [r add:less width:44];
        _bars[i] = [[Bar alloc] initWith:MOST[i] * 2 value:0 name:n changed:^(int x) { [me set:i to:x - MOST[i]]; }]; [r add:_bars[i] width:-1]; [r add:more width:44]; _says[i] = text(@""); _says[i].textAlignment = NSTextAlignmentRight; [r add:_says[i] width:82]; [self add:r top:i ? 4 : 0];
    }
    [self add:note(@"A semitone is one key, 12 are an octave; Pitch tunes in between, in cents (100 are a semitone). The speed stays the same, drums keep their sound, and the notes stay where they are in the picture. Heard about half a second after a change.") top:4];
    [self add:[[Btn alloc] initWith:@"Reset pitch" act:^{ S.synth.transpose = 0; S.synth.cents = 0; [me heard]; }] top:8]; [self show]; return self;
}
- (int)now:(int)k { return k ? (int)lround(S.synth.cents) : S.synth.transpose; }
- (void)set:(int)k to:(int)v { v = std::max(-MOST[k], std::min(MOST[k], v)); if (v == (k ? S.synth.cents : S.synth.transpose)) return; if (k) S.synth.cents = v; else S.synth.transpose = v; [self heard]; }
- (void)heard { [self show]; saveSettings(); [_on heard:NO]; }
- (void)show { for (int k = 0; k < 2; k++) { const double v = k ? S.synth.cents : S.synth.transpose; _bars[k].value = (float)(lround(v) + MOST[k]); _says[k].text = [NSString stringWithFormat:@"%s%@%s", v > 0 ? "+" : "", ns(decimal(v, 1)), k ? " cents" : ""]; } }
@end

@implementation Icon { int _kind; Act _act; }
- (instancetype)initWith:(int)kind say:(NSString *)say act:(Act)a {
    if ((self = [super initWithFrame:CGRectZero])) { _kind = kind; _act = [a copy]; self.opaque = NO; self.backgroundColor = UIColor.clearColor; self.contentMode = UIViewContentModeRedraw; self.isAccessibilityElement = YES; self.accessibilityLabel = say; self.accessibilityTraits = UIAccessibilityTraitButton; [self addTarget:self action:@selector(hit) forControlEvents:UIControlEventTouchUpInside]; }
    return self;
}
- (void)hit { _act(); }
- (BOOL)accessibilityActivate { if (self.enabled) _act(); return YES; }
- (void)setLit:(BOOL)l { if (l != _lit) { _lit = l; [self setNeedsDisplay]; } }
- (void)setHighlighted:(BOOL)h { [super setHighlighted:h]; [self setNeedsDisplay]; }
- (void)setEnabled:(BOOL)e { [super setEnabled:e]; [self setNeedsDisplay]; }
- (CGSize)sizeThatFits:(CGSize)s { return CGSizeMake(44, 44); }
- (void)drawRect:(CGRect)r {
    const CGSize s = self.bounds.size; if (self.highlighted || _lit) { [(self.highlighted ? look().btnDown : look().dark ? rgb(0x3A3A3A) : rgb(0xD0E4F5)) setFill]; UIRectFill(CGRectInset(self.bounds, 3, 3)); }
    const CGFloat c = s.width / 2, u = 7.5; UIColor *ink = self.enabled ? look().text : look().line; [ink setFill]; [ink setStroke]; UIBezierPath *p = [UIBezierPath new]; p.lineWidth = 1.6;
    auto box = [](CGFloat a, CGFloat b, CGFloat x, CGFloat y) { UIRectFill(CGRectMake(a, b, x - a, y - b)); }; auto line = [p](std::initializer_list<CGFloat> v) { const CGFloat *a = v.begin(); [p moveToPoint:CGPointMake(a[0], a[1])]; for (size_t i = 2; i < v.size(); i += 2) [p addLineToPoint:CGPointMake(a[i], a[i + 1])]; };
    switch (_kind) {
        case 9: [[UIBezierPath bezierPathWithOvalInRect:CGRectMake(c - u, c + u * 0.2, u * 0.8, u * 0.8)] fill]; box(c - u * 0.38, c - u, c - u * 0.18, c + u * 0.6); box(c - u * 0.38, c - u, c + u * 0.1, c - u * 0.65);        // (a note, and up and down)
            line({ c + u * 0.35, c - u * 0.15, c + u * 1.05, c - u * 0.15, c + u * 0.7, c - u * 0.8 }); [p closePath]; line({ c + u * 0.35, c + u * 0.15, c + u * 1.05, c + u * 0.15, c + u * 0.7, c + u * 0.8 }); [p closePath]; break;
        case 10: {      // (two pictures side by side: notes that fall, and notes that run away)
            line({ c - u * 1.1, c - u * 0.8, c + u * 1.1, c - u * 0.8, c + u * 1.1, c + u * 0.8, c - u * 1.1, c + u * 0.8 }); [p closePath]; line({ c, c - u * 0.8, c, c + u * 0.8 }); line({ c + u * 0.25, c + u * 0.45, c + u * 0.42, c - u * 0.4, c + u * 0.68, c - u * 0.4, c + u * 0.85, c + u * 0.45 }); p.lineWidth = 1.6; [p stroke];
            box(c - u * 0.85, c - u * 0.5, c - u * 0.62, c + u * 0.1); box(c - u * 0.45, c - u * 0.1, c - u * 0.22, c + u * 0.5); return; }
        case 0: line({ c - u * 0.7, c - u, c - u * 0.7, c + u, c + u, c }); [p closePath]; break;
        case 1: box(c - u * 0.8, c - u, c - u * 0.2, c + u); box(c + u * 0.2, c - u, c + u * 0.8, c + u); return;
        case 2: box(c - u * 0.85, c - u * 0.85, c + u * 0.85, c + u * 0.85); return;
        case 3: line({ c, c - u * 0.8, c, c + u * 0.8, c - u, c }); [p closePath]; line({ c + u, c - u * 0.8, c + u, c + u * 0.8, c, c }); [p closePath]; break;
        case 4: line({ c, c - u * 0.8, c, c + u * 0.8, c + u, c }); [p closePath]; line({ c - u, c - u * 0.8, c - u, c + u * 0.8, c, c }); [p closePath]; break;
        case 6: line({ c - u, c + u * 0.45, c - u * 0.35, c - u * 0.9, c + u * 0.35, c - u * 0.9, c + u, c + u * 0.45 }); [p closePath]; line({ c, c - u * 0.9, c, c + u * 0.45 }); [p stroke]; box(c - u * 1.15, c + u * 0.45, c + u * 1.15, c + u * 0.95); return;       // (notes running away from a keyboard)
        case 11: { const CGFloat at[3][3] = { { -0.95, -1, 1.05 }, { -0.27, -0.45, 0.75 }, { 0.4, -0.95, 0.75 } };       // (round notes that fall on keys)
            for (const auto &n : at) [[UIBezierPath bezierPathWithRoundedRect:CGRectMake(c + u * n[0], c + u * n[1], u * 0.55, u * n[2]) cornerRadius:u * 0.14] fill]; for (int i = 0; i < 4; i++) UIRectFill(CGRectMake(c - u + i * u * 0.52, c + u * 0.5, u * 0.4, u * 0.5)); return; }
        case 8: line({ c, c - u, c + u * 0.9, c - u * 0.5, c + u * 0.9, c + u * 0.5, c, c + u, c - u * 0.9, c + u * 0.5, c - u * 0.9, c - u * 0.5 }); [p closePath]; line({ c - u * 0.9, c - u * 0.5, c, c, c + u * 0.9, c - u * 0.5 }); line({ c, c, c, c + u }); [p stroke]; return;       // (a block)
        case 7: { const CGFloat t[] = { 0.1, -0.5, 0.2, -0.9 }; for (int i = 0; i < 4; i++) { const CGFloat x = c - u + i * u * 0.52; box(x, c + u * t[i], x + u * 0.36, c + u * 0.9); } return; }       // (a graph)
        default: {
            box(c - u, c - u * 0.35, c - u * 0.4, c + u * 0.35); line({ c - u * 0.5, c - u * 0.35, c + u * 0.1, c - u * 0.9, c + u * 0.1, c + u * 0.9, c - u * 0.5, c + u * 0.35 }); [p closePath]; [p fill]; [p removeAllPoints];
            if (_lit) { [rgb(0xE03030) setStroke]; line({ c + u * 0.4, c - u * 0.4, c + u * 1.1, c + u * 0.4 }); line({ c + u * 0.4, c + u * 0.4, c + u * 1.1, c - u * 0.4 }); } else { line({ c + u * 0.5, c - u * 0.4, c + u * 0.5, c + u * 0.4 }); line({ c + u * 0.95, c - u * 0.7, c + u * 0.95, c + u * 0.7 }); }
            [p stroke]; return;
        }
    }
    [p fill];
}
@end

/// The songs of an archive, to choose from.
@interface Songs : UITableViewController <UISearchBarDelegate>
@property(nonatomic, copy) ToInt picked;
- (instancetype)initWith:(NSArray<NSString *> *)names title:(NSString *)title;
@end
@implementation Songs { NSArray<NSString *> *_names; NSArray<NSNumber *> *_shown; }
- (instancetype)initWith:(NSArray<NSString *> *)names title:(NSString *)title { if ((self = [super initWithStyle:UITableViewStylePlain])) { _names = names; self.title = title; [self searchBar:[UISearchBar new] textDidChange:@""]; } return self; }
- (void)viewDidLoad {
    [super viewDidLoad]; self.navigationItem.leftBarButtonItem = [[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemCancel target:self action:@selector(cancel)];
    UISearchBar *b = [[UISearchBar alloc] initWithFrame:CGRectMake(0, 0, 320, 52)]; b.placeholder = @"Find by name"; b.delegate = self; self.tableView.tableHeaderView = b;
}
- (void)cancel { _picked(-1); }
- (void)searchBar:(UISearchBar *)b textDidChange:(NSString *)t { NSMutableArray *a = [NSMutableArray new]; for (NSUInteger i = 0; i < _names.count; i++) if (t.length == 0 || [_names[i] localizedCaseInsensitiveContainsString:t]) [a addObject:@(i)]; _shown = a; [self.tableView reloadData]; }
- (NSInteger)tableView:(UITableView *)t numberOfRowsInSection:(NSInteger)s { return (NSInteger)_shown.count; }
- (UITableViewCell *)tableView:(UITableView *)t cellForRowAtIndexPath:(NSIndexPath *)i { UITableViewCell *c = [t dequeueReusableCellWithIdentifier:@"c"] ?: [[UITableViewCell alloc] initWithStyle:UITableViewCellStyleDefault reuseIdentifier:@"c"]; c.textLabel.text = _names[_shown[(NSUInteger)i.row].unsignedIntegerValue]; c.textLabel.numberOfLines = 0; return c; }
- (void)tableView:(UITableView *)t didSelectRowAtIndexPath:(NSIndexPath *)i { _picked(_shown[(NSUInteger)i.row].intValue); }
@end

// ------------------------------------------------------------------ the window

NSString *photoFile(void) { return [NSSearchPathForDirectoriesInDomains(NSLibraryDirectory, NSUserDomainMask, YES).firstObject stringByAppendingPathComponent:@"background.jpg"]; }
void loadPhoto(Painter &p) {
    UIImage *m = [UIImage imageWithContentsOfFile:photoFile()]; CGImageRef i = m.CGImage; if (!i) { p.picture(0, 0, nullptr); return; }
    const size_t w = CGImageGetWidth(i), h = CGImageGetHeight(i); std::vector<u8> d(w * h * 4); CGColorSpaceRef s = CGColorSpaceCreateDeviceRGB(); CGContextRef c = CGBitmapContextCreate(d.data(), w, h, 8, w * 4, s, (uint32_t)kCGImageAlphaPremultipliedLast | (uint32_t)kCGBitmapByteOrder32Big); CGColorSpaceRelease(s); if (!c) return;
    CGContextDrawImage(c, CGRectMake(0, 0, w, h), i); CGContextRelease(c); p.picture((int)w, (int)h, d.data());
}

@interface Screen () <UIDocumentPickerDelegate, UIGestureRecognizerDelegate, UINavigationControllerDelegate, UIImagePickerControllerDelegate>
@end
/// What the device and its processor are called, for the statistics: by the model's number, as iPadOS tells no more.
static void nameDevice() {
    char m[64] = {}; size_t n = sizeof m - 1; NSString *sim = NSProcessInfo.processInfo.environment[@"SIMULATOR_MODEL_IDENTIFIER"]; if (sim) strncpy(m, sim.UTF8String, sizeof m - 1); else if (sysctlbyname("hw.machine", m, &n, nullptr, 0) != 0) return;
    static const struct { const char *id, *name, *chip; } ALL[] = {
        { "iPad7,11", "iPad (7th generation)", "Apple A10" }, { "iPad7,12", "iPad (7th generation)", "Apple A10" }, { "iPad8,1", "iPad Pro 11-inch (1st generation)", "Apple A12X" }, { "iPad8,2", "iPad Pro 11-inch (1st generation)", "Apple A12X" }, { "iPad8,3", "iPad Pro 11-inch (1st generation)", "Apple A12X" }, { "iPad8,4", "iPad Pro 11-inch (1st generation)", "Apple A12X" },
        { "iPad8,5", "iPad Pro 12.9-inch (3rd generation)", "Apple A12X" }, { "iPad8,6", "iPad Pro 12.9-inch (3rd generation)", "Apple A12X" }, { "iPad8,7", "iPad Pro 12.9-inch (3rd generation)", "Apple A12X" }, { "iPad8,8", "iPad Pro 12.9-inch (3rd generation)", "Apple A12X" }, { "iPad8,9", "iPad Pro 11-inch (2nd generation)", "Apple A12Z" }, { "iPad8,10", "iPad Pro 11-inch (2nd generation)", "Apple A12Z" }, { "iPad8,11", "iPad Pro 12.9-inch (4th generation)", "Apple A12Z" }, { "iPad8,12", "iPad Pro 12.9-inch (4th generation)", "Apple A12Z" },
        { "iPad11,1", "iPad mini (5th generation)", "Apple A12" }, { "iPad11,2", "iPad mini (5th generation)", "Apple A12" }, { "iPad11,3", "iPad Air (3rd generation)", "Apple A12" }, { "iPad11,4", "iPad Air (3rd generation)", "Apple A12" }, { "iPad11,6", "iPad (8th generation)", "Apple A12" }, { "iPad11,7", "iPad (8th generation)", "Apple A12" }, { "iPad12,1", "iPad (9th generation)", "Apple A13" }, { "iPad12,2", "iPad (9th generation)", "Apple A13" },
        { "iPad13,1", "iPad Air (4th generation)", "Apple A14" }, { "iPad13,2", "iPad Air (4th generation)", "Apple A14" }, { "iPad13,4", "iPad Pro 11-inch (3rd generation)", "Apple M1" }, { "iPad13,5", "iPad Pro 11-inch (3rd generation)", "Apple M1" }, { "iPad13,6", "iPad Pro 11-inch (3rd generation)", "Apple M1" }, { "iPad13,7", "iPad Pro 11-inch (3rd generation)", "Apple M1" },
        { "iPad13,8", "iPad Pro 12.9-inch (5th generation)", "Apple M1" }, { "iPad13,9", "iPad Pro 12.9-inch (5th generation)", "Apple M1" }, { "iPad13,10", "iPad Pro 12.9-inch (5th generation)", "Apple M1" }, { "iPad13,11", "iPad Pro 12.9-inch (5th generation)", "Apple M1" }, { "iPad13,16", "iPad Air (5th generation)", "Apple M1" }, { "iPad13,17", "iPad Air (5th generation)", "Apple M1" }, { "iPad13,18", "iPad (10th generation)", "Apple A14" }, { "iPad13,19", "iPad (10th generation)", "Apple A14" },
        { "iPad14,1", "iPad mini (6th generation)", "Apple A15" }, { "iPad14,2", "iPad mini (6th generation)", "Apple A15" }, { "iPad14,3", "iPad Pro 11-inch (4th generation)", "Apple M2" }, { "iPad14,4", "iPad Pro 11-inch (4th generation)", "Apple M2" }, { "iPad14,5", "iPad Pro 12.9-inch (6th generation)", "Apple M2" }, { "iPad14,6", "iPad Pro 12.9-inch (6th generation)", "Apple M2" }, { "iPad14,8", "iPad Air 11-inch (M2)", "Apple M2" }, { "iPad14,9", "iPad Air 11-inch (M2)", "Apple M2" }, { "iPad14,10", "iPad Air 13-inch (M2)", "Apple M2" }, { "iPad14,11", "iPad Air 13-inch (M2)", "Apple M2" },
        { "iPad16,3", "iPad Pro 11-inch (M4)", "Apple M4" }, { "iPad16,4", "iPad Pro 11-inch (M4)", "Apple M4" }, { "iPad16,5", "iPad Pro 13-inch (M4)", "Apple M4" }, { "iPad16,6", "iPad Pro 13-inch (M4)", "Apple M4" } };
    Stats::device = m; for (const auto &a : ALL) if (!strcmp(a.id, m)) { Stats::device = a.name; Stats::cpu = a.chip; return; }
    char c[96] = {}; n = sizeof c - 1; if (sysctlbyname("machdep.cpu.brand_string", c, &n, nullptr, 0) == 0 && *c) Stats::cpu = c;
}

@implementation Screen {
    Picture *_picture; Words *_box, *_plots; UIView *_main; Column *_tools; Flow *_flow; Row *_menus; Icon *_play, *_pause, *_mute, *_twin, *_falls, *_deep, *_solid, *_graphs, *_tones; Bar *_vol, *_speed, *_notes, *_pos; Num *_speedBox, *_notesBox; PrefsPage *_prefs; Cover *_loading; UILabel *_loadText; LoadPic *_loadPic; UIView *_panel; CGFloat _over; NSTimer *_timer; UIView *_top;
    std::shared_ptr<Song> _song; std::unique_ptr<Player> _player; std::unique_ptr<Output> _out; std::string _stat[Stats::LINES]; Graphs::Live _live; const void *_of; double _rate, _plotted, _waitFrom, _told; BOOL _start; BOOL _full, _forFonts; std::atomic<int> _load; std::shared_ptr<std::atomic<bool>> _stop; NSFileCoordinator *_waiting; std::unique_ptr<Player> _tryPlayer; std::unique_ptr<Output> _tryOut; int _tries;
}
- (void)viewDidLoad {
    [super viewDidLoad]; _rate = 1; _picture = [Picture new]; _box = [Words new]; _plots = [Words new]; __weak Screen *me = self;
    [_picture setClock:[me]() -> int64_t { Screen *s = me; return s && s->_player ? s->_player->time() : 0; }];
    [_picture setAfter:^{ Screen *s = me; const double t = CACurrentMediaTime(); if (s && S.graphs.on && s->_song && t - s->_plotted > 0.045) { s->_plotted = t; [s placePlots]; } }];
    _box.draw = ^(CGSize z) { [me drawBox:z]; }; _plots.draw = ^(CGSize z) { [me drawPlots]; };
    UITapGestureRecognizer *t = [[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(tapped)]; t.numberOfTapsRequired = 2; [_picture addGestureRecognizer:t];
    Fonts::changed = [me] { Screen *s = me; if (!s) return; if (s->_player && !Fonts::loading) s->_player->fonts(Fonts::now); if (s->_prefs) [NSNotificationCenter.defaultCenter postNotificationName:@"fonts" object:nil]; };
    nameDevice(); for (int i = 0; i < Skin::FILES; i++) { NSData *d = [NSData dataWithContentsOfFile:[NSBundle.mainBundle pathForResource:[@"synthesia-" stringByAppendingString:@(Skin::name(i))] ofType:@"bin"]]; if (d.length) Skin::add(i, (const u8 *)d.bytes, d.length); }
    [self rebuild]; _timer = [NSTimer timerWithTimeInterval:1 / 15.0 target:self selector:@selector(tick) userInfo:nil repeats:YES]; [NSRunLoop.mainRunLoop addTimer:_timer forMode:NSRunLoopCommonModes];
    NSNotificationCenter *n = NSNotificationCenter.defaultCenter; [n addObserver:self selector:@selector(interrupted:) name:AVAudioSessionInterruptionNotification object:nil]; [n addObserver:self selector:@selector(route:) name:AVAudioSessionRouteChangeNotification object:nil]; [n addObserver:self selector:@selector(lost) name:AVAudioSessionMediaServicesWereResetNotification object:nil];
}
- (BOOL)prefersStatusBarHidden { return _full; }
- (BOOL)prefersHomeIndicatorAutoHidden { return _full; }
- (UIStatusBarStyle)preferredStatusBarStyle { return look().dark ? UIStatusBarStyleLightContent : UIStatusBarStyleDefault; }
- (BOOL)canBecomeFirstResponder { return YES; }
- (void)viewDidAppear:(BOOL)a { [super viewDidAppear:a]; [self becomeFirstResponder]; }

- (void)rebuild {
    setLook(S.lightTheme); [_main removeFromSuperview]; __weak Screen *me = self; self.view.backgroundColor = look().bg; _main = [UIView new]; _menus = [Row new];
    NSArray<NSString *> *names = @[ @"File", @"Play", @"View", @"Options", @"Help" ];
    for (int i = 0; i < 5; i++) { Btn *b = [[Btn alloc] initWith:names[(NSUInteger)i] act:nil]; b.plain = YES; __weak Btn *at = b; b.act = ^{ [me menu:i at:at]; }; [_menus add:b width:0]; }
    [_main addSubview:_menus]; Flow *f = _flow = [Flow new]; Row *r = [Row new];
    _play = [[Icon alloc] initWith:0 say:@"Play" act:^{ [me setPaused:NO]; }]; _pause = [[Icon alloc] initWith:1 say:@"Pause" act:^{ [me setPaused:YES]; }]; _mute = [[Icon alloc] initWith:5 say:@"Mute" act:^{ S.mute = !S.mute; [me volume]; }];
    for (Icon *i in @[ _play, _pause, [[Icon alloc] initWith:2 say:@"Stop" act:^{ [me stop]; }], [[Icon alloc] initWith:3 say:@"Skip Back" act:^{ [me skip:-1]; }], [[Icon alloc] initWith:4 say:@"Skip Fwd" act:^{ [me skip:1]; }], _mute ]) [f add:i width:0];
    _vol = [[Bar alloc] initWith:100 value:(int)lround(S.volume * 100) name:@"Volume" changed:^(int v) { S.volume = v / 100.0; S.mute = false; [me volume]; }]; [f add:_vol width:120];
    [r add:text(@"Playback:") width:0]; _speed = [[Bar alloc] initWith:1000 value:Speeds::toSlider(_rate) name:@"Playback speed" changed:^(int v) { Screen *s = me; if (s) { s->_rate = abs(v - 500) < 23 ? 1 : Speeds::speed(v); [s numbers]; } }]; _speed.released = ^(int v) { Screen *s = me; if (s) [s setSpeed:s->_rate]; }; [r add:_speed width:150];
    _speedBox = [[Num alloc] initWith:100 low:5 high:1600 act:nil]; _speedBox.accessibilityLabel = @"Playback speed"; _speedBox.done = ^{ Screen *s = me; if (s) { const double v = s->_speedBox.text.doubleValue; [s setSpeed:v > 0 ? v / 100 : s->_rate]; } }; [r add:_speedBox width:76]; [f add:r width:0];
    r = [Row new]; [r add:text(@"Notes:") width:0]; _notes = [[Bar alloc] initWith:1000 value:Speeds::noteSlider(S.view.noteSpeed) name:@"Note speed" changed:^(int v) { S.view.noteSpeed = abs(v - 500) < 23 ? 0.06 : Speeds::note(v); Screen *s = me; [s numbers]; if (s) [s->_picture redraw]; }]; [r add:_notes width:150];
    _notesBox = [[Num alloc] initWith:1 low:0 high:1000 act:nil]; _notesBox.accessibilityLabel = @"Note speed"; _notesBox.done = ^{ Screen *s = me; if (s) { const double v = s->_notesBox.text.doubleValue; [s setNotes:v > 0 ? 0.06 / v : S.view.noteSpeed]; } }; [r add:_notesBox width:76]; [f add:r width:0];
    _deep = [[Icon alloc] initWith:6 say:@"3D view (MIDITrail)" act:^{ [me command:203]; }]; [f add:_deep width:0]; _graphs = [[Icon alloc] initWith:7 say:@"Graphs" act:^{ S.graphs.on = !S.graphs.on; [me seen]; }]; _solid = [[Icon alloc] initWith:8 say:@"3D notes (MIDITrail)" act:^{ S.trail.box = !S.trail.on || !S.trail.box; if (!S.trail.on) S.both = false; S.trail.on = true; [me seen]; }]; [f add:_solid width:0]; _twin = [[Icon alloc] initWith:10 say:@"Both views (PFA and MIDITrail)" act:^{ [me both:Both::way(S) == Both::OFF two:S.two]; }]; [f add:_twin width:0]; _falls = [[Icon alloc] initWith:11 say:@"Synthesia view" act:^{ [me falling:!(S.view.falling && Both::flat(S)) neon:S.view.neon]; }]; [f add:_falls width:0]; [f add:_graphs width:0]; _tones = [[Icon alloc] initWith:9 say:@"Pitch and semitones" act:^{ [me pitch]; }]; [f add:_tones width:0];
    _tools = [Column new]; _tools.pad = UIEdgeInsetsMake(0, 8, 0, 8); [_tools add:f top:0]; _pos = [[Bar alloc] initWith:10000 value:0 name:@"Position" changed:nil];
    _pos.released = ^(int v) { Screen *s = me; if (s && s->_player) { Player &p = *s->_player; p.seek(p.startUs() + (int64_t)((p.endUs() - p.startUs()) * (v / 10000.0))); [s shown]; } }; [_tools add:_pos top:0]; [_main addSubview:_tools];
    [_main addSubview:_picture]; [_main addSubview:_plots]; [_main addSubview:_box]; _panel = nil; if (S.glass) { _panel = glass(24); [_main insertSubview:_panel atIndex:0]; [_main sendSubviewToBack:_picture]; } [self.view insertSubview:_main atIndex:0]; [self numbers]; [self volume]; [self seen]; [self setNeedsStatusBarAppearanceUpdate];
}
- (UIEdgeInsets)safe { if (@available(iOS 11.0, *)) return self.view.safeAreaInsets; return UIEdgeInsetsMake(self.topLayoutGuide.length, 0, self.bottomLayoutGuide.length, 0); }
- (void)viewSafeAreaInsetsDidChange { [super viewSafeAreaInsetsDidChange]; [self.view setNeedsLayout]; }
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews]; const CGRect all = self.view.bounds; const UIEdgeInsets e = [self safe]; CGRect in = UIEdgeInsetsInsetRect(all, e); if (_full && !S.keepToolbar) in = all;
    // the settings that change the picture go beside it where there is room, so it can be seen as they change
    CGRect side = in; if (_prefs && [_prefs beside]) { if (in.size.width >= 840) { side.size.width = round(in.size.width * 0.44); side.origin.x = CGRectGetMaxX(in) - side.size.width; in.size.width -= side.size.width; } else if (in.size.height >= 900) { side.size.height = round(in.size.height * 0.45); side.origin.y = CGRectGetMaxY(in) - side.size.height; in.size.height -= side.size.height; } }
    _main.frame = in; _prefs.frame = side; CGFloat y = 0; const CGFloat w = in.size.width; _menus.hidden = _full; _tools.hidden = _full && !S.keepToolbar;
    if (!_menus.hidden) { const CGSize z = [_menus sizeThatFits:CGSizeMake(w, 100)]; _menus.frame = CGRectMake(4, 0, MIN(w, z.width), z.height); y = z.height; }
    if (!_tools.hidden) { const CGFloat h = [_tools sizeThatFits:CGSizeMake(w, 1000)].height; _tools.frame = CGRectMake(0, y, w, h); y += h; }
    // (the notes fall behind the glass; the graphs have their place under it)
    _over = 0; _panel.hidden = y == 0; if (_panel && y > 0) {
        const CGFloat x = 8, t = 4; const CGSize z = _menus.hidden ? CGSizeZero : [_menus sizeThatFits:CGSizeMake(w - 2 * x, 100)]; CGFloat q = t; if (!_menus.hidden) { _menus.frame = CGRectMake(x + 6, q, MIN(w - 2 * x - 12, z.width), z.height); q += z.height; }
        if (!_tools.hidden) { const CGFloat h = [_tools sizeThatFits:CGSizeMake(w - 2 * x, 1000)].height; _tools.frame = CGRectMake(x, q, w - 2 * x, h); q += h; }
        _panel.frame = CGRectMake(x, t, w - 2 * x, q - t + 2); y = q + 6; if (!S.graphs.on) { _over = y; y = 0; }
    }
    _picture.frame = CGRectMake(0, y, w, MAX(1, in.size.height - y)); [self shown];
}
- (void)tapped { if (_song) [self full:!_full]; }
- (void)full:(BOOL)f { _full = f; [Home.now full:f]; [self.view setNeedsLayout]; }
- (void)leaveFull { if (_full) [self full:NO]; }

// ------------------------------------------------------------------ the words

/// What the graphs show of the playing.
- (void)remember {
    if (!S.graphs.on || !_player) { _live.clear(); return; } if (_of != _player.get()) { _of = _player.get(); _live.clear(); } if (_player->paused()) { _live.pause(); return; }
    const NSInteger warm = [] { if (@available(iOS 11.0, *)) return (NSInteger)NSProcessInfo.processInfo.thermalState; return (NSInteger)-1; }();
    const double v[Graphs::SERIES - Graphs::FPS] = { _picture.fps, _player->bufferedSecs(), _player->degradedShare() * 100, (double)_player->voices(), _player->load() * 100, _picture.gpu, NAN, NAN, warm < 0 ? NAN : (double)warm }; _live.add(CACurrentMediaTime(), v);
}
- (void)shown {
    [self remember]; [_picture live:&_live];
    [_picture redraw]; _plots.hidden = !(S.graphs.on && _song); [self placePlots]; _box.hidden = !_song || !S.stats; if (_box.hidden) return;
    const int64_t t = _player ? _player->time() : 0; Stats::values(_stat, *_song, t, _picture.fps);
    if (_player) { _stat[9] = decimal(_player->bufferedSecs(), 1) + "/" + decimal(_player->ringSecs(), 0) + " s"; _stat[10] = std::to_string((int)lround(_player->degradedShare() * 100)) + "%"; _stat[11] = count(_player->voices()); _stat[12] = decimal(_player->load() * 100, 1) + (_player->onGpu() ? "% (GPU)" : "%"); _stat[13] = std::to_string((int)lround(_player->paused() ? 0 : _picture.gpu)) + "%"; }
    if (@available(iOS 11.0, *)) { static const char *const H[] = { "Normal", "Warm", "Hot", "Very hot" }; const NSInteger i = NSProcessInfo.processInfo.thermalState; _stat[14] = H[MAX((NSInteger)0, MIN((NSInteger)3, i))]; } else _stat[14] = "not told";
    const CGFloat k = S.statPx / 15.0; UIFont *f = letters(15 * k); CGFloat most = 0; for (int i = 0; i < Stats::LINES; i++) if (S.stats >> i & 1) most = MAX(most, textWidth(@(Stats::LABELS[i]), f) + textWidth(ns(_stat[i]), f) + 12 * k);
    const CGRect p = _picture.frame; const CGFloat w = MAX(156 * k, most + 12 * k), h = Stats::high(S, 1), keys = p.size.height * Both::keys(S, S.statCorner & 1);
    _box.frame = CGRectMake(S.statCorner & 1 ? p.origin.x : CGRectGetMaxX(p) - w, S.statCorner & 2 ? CGRectGetMaxY(p) - keys - h : p.origin.y + _over, w, h); [_box setNeedsDisplay];
}
- (void)write:(NSString *)s x:(CGFloat)x y:(CGFloat)y font:(UIFont *)f color:(UIColor *)c shadow:(CGFloat)d { if (S.statShadow) [s drawAtPoint:CGPointMake(x + d, y + d) withAttributes:@{ NSFontAttributeName: f, NSForegroundColorAttributeName: rgb(0x404040) }]; [s drawAtPoint:CGPointMake(x, y) withAttributes:@{ NSFontAttributeName: f, NSForegroundColorAttributeName: c }]; }
- (void)drawBox:(CGSize)z {
    const CGFloat k = S.statPx / 15.0; UIFont *f = letters(15 * k); if (S.statBack) { [[UIColor colorWithWhite:0 alpha:0.5] setFill]; UIRectFillUsingBlendMode(CGRectMake(0, 0, z.width, z.height), kCGBlendModeNormal); }
    CGFloat y = 3 * k; for (int i = 0; i < Stats::LINES; i++) if (S.stats >> i & 1) { NSString *v = ns(_stat[i]); const CGFloat at = y + 13 * k - f.ascender; [self write:@(Stats::LABELS[i]) x:6 * k y:at font:f color:UIColor.whiteColor shadow:k]; [self write:v x:z.width - 6 * k - textWidth(v, f) y:at font:f color:UIColor.whiteColor shadow:k]; y += 16 * k; }
}
- (void)placePlots { CGRect g = [_picture graphs]; g.origin.x += _picture.frame.origin.x; g.origin.y += _picture.frame.origin.y; if (!CGRectEqualToRect(g, _plots.frame)) _plots.frame = g; [_plots setNeedsDisplay]; }        // (only as large as the graphs: it is drawn anew each time)
- (void)drawPlots { const CGFloat s = _picture.scale; const CGPoint at = CGPointMake(_plots.frame.origin.x - _picture.frame.origin.x, _plots.frame.origin.y - _picture.frame.origin.y); for (const Graphs::Text &t : [_picture texts]) { UIFont *f = letters(t.px / s); [self write:ns(t.s) x:t.x / s - at.x y:(t.y + t.px * 0.95) / s - f.ascender - at.y font:f color:rgb(t.rgb) shadow:t.px / 15 / s]; } }

// ------------------------------------------------------------------ playing

- (void)numbers { if (!_speedBox.isFirstResponder) _speedBox.text = [ns(decimal(_rate * 100, 4)) stringByAppendingString:@"%"]; if (!_notesBox.isFirstResponder) _notesBox.text = [ns(decimal(0.06 / S.view.noteSpeed, 3)) stringByAppendingString:@"x"]; }
- (void)volume { _mute.lit = S.mute; if (!_vol.tracking) _vol.value = (float)(S.volume * 100); if (_player) _player->setVolume(S.volume, S.mute); }
- (void)buttons { const BOOL on = _player != nullptr; _play.enabled = _pause.enabled = _pos.enabled = on; _play.lit = on && !_player->paused(); _pause.lit = on && _player->paused(); }
- (void)setSpeed:(double)s { _rate = MAX(0.05, MIN(16, s)); if (_player) _player->setSpeed(_rate); _speed.value = Speeds::toSlider(_rate); _speedBox.text = [ns(decimal(_rate * 100, 4)) stringByAppendingString:@"%"]; }
- (void)setNotes:(double)n { S.view.noteSpeed = MAX(0.0005, MIN(1000, n)); _notes.value = Speeds::noteSlider(S.view.noteSpeed); _notesBox.text = [ns(decimal(0.06 / S.view.noteSpeed, 3)) stringByAppendingString:@"x"]; [self shown]; }
- (void)setPaused:(BOOL)p {
    if (!_player || (bool)p == _player->paused()) return;
    if (!p && _player->whole && !_player->ready()) { if (!_start) { _start = YES; _waitFrom = CACurrentMediaTime(); [self showLoading:@"Making the sound..."]; } return; }        // (tick begins when it is there)
    if (!p) [self endTest];
    if (!_player->setPaused(p)) { tell(@"No sound output", @"iOS did not let the sound start. Another app may be using it: try again."); return; }
    if (p) [AVAudioSession.sharedInstance setActive:NO withOptions:AVAudioSessionSetActiveOptionNotifyOthersOnDeactivation error:nil];
    if (p || !_song) busy(nil); else [self tell]; [_picture running:!p]; UIApplication.sharedApplication.idleTimerDisabled = !p; [self buttons]; [self shown];
}
- (void)stop { if (!_player) return; [self setPaused:YES]; _player->seek(_player->startUs()); [self tick]; [self shown]; }
- (void)skip:(int)d { if (_player) { _player->seek(_player->time() + (int64_t)(d * S.skipSecs * 1e6)); [self shown]; } }
- (void)tick {
    if (!_player) return;
    if (_start && _player->whole && !_player->ready()) { NSString *s = [NSString stringWithFormat:@"Making the sound: %d%%", (int)(_player->share() * 100)]; if (_loadPic) _loadPic.status = s; else _loadText.text = s; return; }
    if (_start) { if (!_player->ready() && CACurrentMediaTime() - _waitFrom < 10) return; _start = NO; [self showLoading:nil]; [self setPaused:NO]; }        // (the first seconds of sound are made)
    if (_player->ended()) [self setPaused:YES];
    if (!_pos.tracking) _pos.value = (float)((_player->time() - _player->startUs()) * 10000.0 / MAX((int64_t)1, _player->endUs() - _player->startUs()));
    if (!_player->paused()) { [self shown]; if (CACurrentMediaTime() - _told > 5) { _told = CACurrentMediaTime(); [self tell]; } }
}
/// (how much memory it takes by now, in case that iPadOS ends it)
- (void)tell { busy([NSString stringWithFormat:@"playing \u201C%@\u201D", ns(_song->name)]); }
- (void)interrupted:(NSNotification *)n { if ([n.userInfo[AVAudioSessionInterruptionTypeKey] unsignedIntegerValue] == AVAudioSessionInterruptionTypeBegan) dispatch_async(dispatch_get_main_queue(), ^{ [self setPaused:YES]; }); }
- (void)route:(NSNotification *)n { if ([n.userInfo[AVAudioSessionRouteChangeReasonKey] unsignedIntegerValue] == AVAudioSessionRouteChangeReasonOldDeviceUnavailable) dispatch_async(dispatch_get_main_queue(), ^{ [self setPaused:YES]; }); }      // (headphones pulled out)
- (void)lost { dispatch_async(dispatch_get_main_queue(), ^{ [self setPaused:YES]; [self heard:YES]; }); }
- (void)away:(BOOL)away { Gpu::rest = away; if (away) { if (_start) { _start = NO; [self showLoading:nil]; } [self setPaused:YES]; saveSettings(); } [_picture away:away]; videoAway(away); }
- (int)screenRate { return [_picture screenRate]; }
- (int64_t)artsLeft { return _player ? _player->arts.left.load() : -1; }
- (int64_t)paged { return _song ? _song->paged() : -1; }
- (std::shared_ptr<Song>)song { return _song; }
- (void)less { if (_song) _song->less(); }
- (void)pauseNow { if (_start) { _start = NO; [self showLoading:nil]; } [self setPaused:YES]; }
- (void)test {
    if (_tryPlayer) return;
    if (!Fonts::now->playable()) { tell(@"Test the synthesizer", @"No SoundFont is loaded. Add one in the Lists editor first."); return; }
    [self pauseNow];
    // (C E G C, one after another, as a small MIDI file: 480 to a beat, two beats a second)
    static const u8 M[] = { 'M','T','h','d',0,0,0,6,0,0,0,1,1,0xE0, 'M','T','r','k',0,0,0,45, 0,0xFF,3,0, 0,0x90,60,100, 0x81,0x53,0x90,64,100, 0x81,0x53,0x90,67,100, 0x81,0x53,0x90,72,100, 0x8B,0x40,0x80,60,0, 0,0x80,64,0, 0,0x80,67,0, 0,0x80,72,0, 0x8C,0,0xFF,0x2F,0 };
    NSString *f = [NSTemporaryDirectory() stringByAppendingPathComponent:@"song-test.mid"]; [[NSData dataWithBytes:M length:sizeof M] writeToFile:f atomically:YES];
    try {
        Told t; t.at = [](const std::string &, int) { return true; }; t.choose = [](const std::vector<std::string> &) { return 0; }; SynthSettings s = S.forSynth();
        _tryPlayer.reset(new Player(Song::load(f.fileSystemRepresentation, NSTemporaryDirectory().fileSystemRepresentation, t), s, Fonts::now, 1)); _tryOut.reset(new Output(_tryPlayer.get(), s.rate)); Output *o = _tryOut.get(); _tryPlayer->startOutput = [o] { return o->start(); }; _tryPlayer->stopOutput = [o] { o->stop(); };
        _tryPlayer->setVolume(1, false); _tryPlayer->seek(0); if (!_tryPlayer->setPaused(false)) tell(@"No sound output", @"iOS did not let the sound start. Another app may be using it: try again.");
    } catch (const std::exception &e) { [self endTest]; tell(@"Test the synthesizer", ns(e.what())); return; }
    const int mine = ++_tries; dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)5e9), dispatch_get_main_queue(), ^{ if (self->_tries == mine) [self endTest]; });
}
- (void)endTest { if (_tryPlayer) _tryPlayer->setPaused(true); _tryPlayer.reset(); _tryOut.reset(); }

- (void)closeSong { _start = NO; if (_player) { [self setPaused:YES]; _player.reset(); _out.reset(); } _song.reset(); [_picture song:nullptr]; self.title = nil; [self buttons]; [self shown]; }
- (void)make:(int64_t)at has:(BOOL)has paused:(BOOL)paused {
    _player.reset(); _out.reset(); SynthSettings s = S.forSynth();
    try { _player.reset(new Player(_song, s, Fonts::now, S.prerender ? S.ahead : 0.25, S.prerender && S.whole ? std::string(NSTemporaryDirectory().fileSystemRepresentation) + "/song-sound.tmp" : std::string())); } catch (std::exception &) { _player.reset(); [self closeSong]; tell(@"Not enough memory", @"Close other apps, or lower \"Render ahead\" in Preferences > Audio."); return; }
    _out.reset(new Output(_player.get(), s.rate)); Output *o = _out.get(); _player->startOutput = [o] { return o->start(); }; _player->stopOutput = [o] { o->stop(); };
    [self limits]; _player->setSpeed(_rate); _player->setVolume(S.volume, S.mute); if (has) _player->seek(at);
    [self buttons]; [self shown]; [self tick]; if (!paused) { _start = YES; _waitFrom = CACurrentMediaTime(); if (_loadPic) _loadPic.status = @"Getting ready to play..."; else [self showLoading:@"Getting ready to play..."]; }
    if (!Fonts::loading && !Fonts::now->playable()) tell(@"No SoundFont loaded", @"The song will be silent. Add an .sf2 or .sf2v2 file in OmniMIDI > Lists editor.");
}
- (void)limits { if (!_player) return; const int least = S.velFloor ? S.minVel : 0; const bool other = _player->minVelocity != least || _player->collapse != S.collapse || _player->arts.how != S.arts; _player->minVelocity = least; _player->arts.how = S.arts; _player->collapse = S.collapse; _player->degradeOn = S.prerender && S.degrade; _player->maxCpu = S.prerender ? 0 : S.synth.maxCpu; if (other) _player->refresh(); }
/// Both views at once, or the 3D view alone.
- (void)both:(BOOL)on two:(int)two { S.both = on; if (on) { S.trail.on = true; S.two = two; } [self viewed]; }
/// The flat view as a falling-notes piano, or as Piano From Above; it is shown then, alone if there was only the 3D view.
- (void)falling:(BOOL)on neon:(BOOL)neon { S.view.falling = on; S.view.neon = neon; if (!Both::flat(S)) S.trail.on = false; [self viewed]; }
- (void)viewed { [self seen]; if (_prefs && (_prefs.now == 5 || _prefs.now == 0 || _prefs.now == 11)) [_prefs tab:_prefs.now]; }
- (void)seen { _deep.lit = S.trail.on; _twin.lit = Both::way(S) != Both::OFF; _falls.lit = S.view.falling && Both::flat(S); _solid.lit = S.trail.on && S.trail.box; _graphs.lit = S.graphs.on; [self toned]; [self.view setNeedsLayout]; [self shown]; }
- (void)toned { _tones.lit = S.synth.transpose != 0 || S.synth.cents != 0; }
- (void)pitch {
    Column *c = [Column new]; __block Cover *v; UILabel *h = text(@"Pitch and semitones"); h.font = [UIFont boldSystemFontOfSize:17]; [c add:h top:0]; [c add:[[PitchView alloc] initWithScreen:self] top:10];
    [c add:[[Btn alloc] initWith:@"Close" act:^{ [v removeFromSuperview]; v = nil; }] top:14]; v = [[Cover alloc] initWith:c width:560]; v.frame = self.view.bounds; v.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight; [self.view addSubview:v];
}
/// One semitone up or down.
- (void)step:(int)d { const int v = S.synth.transpose + d; if (abs(v) > MOST[0] && abs(v) > abs(S.synth.transpose)) return; S.synth.transpose = v; [self heard:NO]; }
- (void)heard:(BOOL)restart { [self toned]; if (!_player) return; [self limits]; if (!restart) { _player->change(S.forSynth()); return; } const int64_t t = _player->time(); const BOOL p = _player->paused(); if (!p) [self setPaused:YES]; [self make:t has:YES paused:p]; }

// ------------------------------------------------------------------ the picture behind the 3D view

- (void)photo { [_picture photo]; }
- (double)finer { return [_picture finer]; }
- (void)choosePhoto:(UIView *)at {
    UIImagePickerController *p = [UIImagePickerController new]; p.sourceType = UIImagePickerControllerSourceTypePhotoLibrary; p.delegate = self; p.modalPresentationStyle = UIModalPresentationPopover; p.popoverPresentationController.sourceView = at; p.popoverPresentationController.sourceRect = at.bounds; [front() presentViewController:p animated:YES completion:nil];
}
- (void)imagePickerControllerDidCancel:(UIImagePickerController *)p { [p dismissViewControllerAnimated:YES completion:nil]; }
- (void)imagePickerController:(UIImagePickerController *)p didFinishPickingMediaWithInfo:(NSDictionary<UIImagePickerControllerInfoKey, id> *)i {
    [p dismissViewControllerAnimated:YES completion:nil]; UIImage *m = i[UIImagePickerControllerOriginalImage]; if (!m || m.size.width < 1 || m.size.height < 1) { tell(@"Can't use this picture", @"It can't be read here. Choose another one."); return; }
    // (kept as large as it is of use, the right way up)
    const CGFloat most = MAX(m.size.width, m.size.height), f = MIN(m.scale, 2048 / most); const CGSize z = CGSizeMake(MAX(1, round(m.size.width * f)), MAX(1, round(m.size.height * f))); UIGraphicsBeginImageContextWithOptions(z, YES, 1); [m drawInRect:CGRectMake(0, 0, z.width, z.height)]; UIImage *n = UIGraphicsGetImageFromCurrentImageContext(); UIGraphicsEndImageContext();
    if (![UIImageJPEGRepresentation(n, 0.92) writeToFile:photoFile() atomically:YES]) { tell(@"Can't use this picture", @"There is no room to keep it."); return; }
    S.trail.on = true; saveSettings(); [_picture photo]; [self seen]; if (_prefs) [_prefs tab:_prefs.now];
}

// ------------------------------------------------------------------ songs

- (void)pick:(BOOL)fonts {
    _forFonts = fonts; [front() presentViewController:filePicker(@"public.data", fonts, self) animated:YES completion:nil];
}
- (void)addFonts { [self pick:YES]; }
- (void)documentPicker:(UIDocumentPickerViewController *)c didPickDocumentsAtURLs:(NSArray<NSURL *> *)u { [self got:u]; }
- (void)documentPicker:(UIDocumentPickerViewController *)c didPickDocumentAtURL:(NSURL *)u { if (@available(iOS 11.0, *)) return; [self got:@[ u ]]; }
- (void)got:(NSArray<NSURL *> *)u { if (!u.count) return; NSString *end = u[0].pathExtension.lowercaseString; if (_forFonts && !(u.count == 1 && ([end hasPrefix:@"mid"] || [end isEqualToString:@"kar"]))) [self import:u]; else [self openURL:u[0]]; }
- (void)import:(NSArray<NSURL *> *)all {
    [self showLoading:@"Adding SoundFonts..."]; const int id = ++_load;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        NSMutableString *bad = [NSMutableString new]; for (NSURL *u in all) { if (self->_load != id) break; NSString *e = Fonts::import(u); dropCopy(u); if (e) [bad appendFormat:@"%@: %@\n", u.lastPathComponent, e]; }
        dispatch_async(dispatch_get_main_queue(), ^{ if (self->_load == id) [self showLoading:nil]; Fonts::reload(); if (bad.length) tell(@"Not added", bad); });
    });
}
- (void)openURL:(NSURL *)u {
    // (what a file is tells its beginning, and where that can't be read yet, its name)
    char b[16] = {}; int64_t size = -1; const BOOL open = [u startAccessingSecurityScopedResource]; if (FILE *f = fopen(u.fileSystemRepresentation, "rb")) { if (fread(b, 1, 16, f) < 12) memset(b, 0, 16); fseeko(f, 0, SEEK_END); size = ftello(f); fclose(f); } if (open) [u stopAccessingSecurityScopedResource];
    NSString *end = u.pathExtension.lowercaseString; const bool named = [end isEqualToString:@"sf2"] || [end isEqualToString:@"sf2v2"], font = !memcmp(b, "RIFF", 4) && !memcmp(b + 8, "sfbk", 4), song = !memcmp(b, "MThd", 4) || (!memcmp(b, "RIFF", 4) && !memcmp(b + 8, "RMID", 4));
    if ((named || font) && !song) {
        [Home.now show:2 page:0]; Fonts::edit = Fonts::active;      // (to the list that plays)
        // (one that is there already is only turned on)
        FontLine l; l.name = u.lastPathComponent.UTF8String; File *there = nullptr; try { there = new File(Fonts::path(l)); } catch (const std::exception &) { } const bool same = there && size > 0 && there->size == size; delete there;
        if (!same) { [self import:@[ u ]]; return; }
        bool in = false; for (FontLine &x : Fonts::lines()) if (x.name == l.name) x.on = in = true; if (!in) Fonts::lines().push_back(l);
        Fonts::save(); Fonts::reload(); dropCopy(u); return;
    }
    if (Home.now.shown != 0) [Home.now show:0 page:-1];
    [self open:u start:YES];
}
- (void)open:(NSURL *)u start:(BOOL)start {
    [self setPaused:YES];
    // (two large songs at once would be too much)
    NSNumber *bytes = nil; const BOOL may = [u startAccessingSecurityScopedResource]; [u getResourceValue:&bytes forKey:NSURLFileSizeKey error:nil]; if (may) [u stopAccessingSecurityScopedResource]; if (_song && (_song->all.held > 100 << 20 || bytes.longLongValue > 50 << 20)) [self closeSong]; budgets(); busy([NSString stringWithFormat:@"opening \u201C%@\u201D", u.lastPathComponent]);
    const int id = ++_load; auto stop = _stop = std::make_shared<std::atomic<bool>>(false); NSString *name = u.lastPathComponent; auto how = std::make_shared<Loading>(); [self showLoading:@"" of:[[LoadPic alloc] initWith:how title:name]]; NSFileCoordinator *co = _waiting = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        const BOOL open = [u startAccessingSecurityScopedResource]; __block std::shared_ptr<Song> got; __block NSString *why = nil; __block BOOL cut = NO; NSError *e = nil;
        // (from iCloud the file is fetched first)
        [co coordinateReadingItemAtURL:u options:NSFileCoordinatorReadingWithoutChanges error:&e byAccessor:^(NSURL *f) {
            Told t; Screen *on = self;
            t.at = [=](const std::string &, int) { return !*stop; }; t.how = how;
            t.choose = [=](const std::vector<std::string> &names) { return [on which:names of:name stop:stop]; };
            try { got = Song::load(f.fileSystemRepresentation, NSTemporaryDirectory().fileSystemRepresentation, t); } catch (const Cancelled &) { cut = YES; } catch (const Fail &x) { why = ns(x.what()); } catch (const std::bad_alloc &) { why = @"There is not enough free memory to open this song. Close other apps and try again."; } catch (const std::exception &) { why = @"This MIDI file could not be read."; }
        }];
        const bool can = access(u.fileSystemRepresentation, R_OK) == 0; if (open) [u stopAccessingSecurityScopedResource];
        // (what is played is read from the file that is open now)
        dropCopy(u);
        if (!got && !cut && !can) why = @"iPadOS doesn't let MIDI Suite read this file where it is. Open it from inside MIDI Suite instead: File, Play Song. That makes a copy, which always works.";
        if (!got && !why && !cut) why = e.localizedDescription ?: @"The file could not be read.";
        dispatch_async(dispatch_get_main_queue(), ^{
            if (self->_load != id) return;
            busy(nil); if (cut) { [self showLoading:nil]; return; }
            if (!got) { [self showLoading:nil]; tell([NSString stringWithFormat:@"Can't open %@", name], why); return; }
            [self closeSong]; self->_song = got; [self->_picture song:got]; [self.view layoutIfNeeded]; [self->_picture warm]; self.title = ns(got->name); crashNote([NSString stringWithFormat:@"Song: %@ (%lld notes, %d tracks)", self.title, (long long)got->notes, (int)got->tracks]); [self make:0 has:NO paused:!start || S.startPaused]; if (!self->_start) [self showLoading:nil];
        });
    });
}
/// Asks which song of an archive to play; for the thread that unpacks it.
- (int)which:(const std::vector<std::string> &)names of:(NSString *)title stop:(std::shared_ptr<std::atomic<bool>>)stop {
    NSMutableArray<NSString *> *a = [NSMutableArray new]; for (auto &n : names) [a addObject:ns(n)]; __block int got = -1; dispatch_semaphore_t done = dispatch_semaphore_create(0);
    dispatch_async(dispatch_get_main_queue(), ^{
        Songs *l = [[Songs alloc] initWith:a title:title]; UINavigationController *c = [[UINavigationController alloc] initWithRootViewController:l]; c.modalPresentationStyle = UIModalPresentationFormSheet; if (@available(iOS 13.0, *)) c.modalInPresentation = YES;
        l.picked = ^(int i) { got = i; [c dismissViewControllerAnimated:YES completion:^{ dispatch_semaphore_signal(done); }]; }; [front() presentViewController:c animated:YES completion:nil];
    });
    dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER); return got;
}
- (void)showLoading:(NSString *)s { [self showLoading:s of:nil]; }
- (void)showLoading:(NSString *)s of:(LoadPic *)pic {
    [_loading removeFromSuperview]; _loading = nil; _loadText = nil; _loadPic = nil; if (!s) return;
    __weak Screen *me = self; Column *c = [Column new]; if (pic) { _loadPic = pic; [c add:pic top:0]; } else { _loadText = text(s); [c add:_loadText top:0]; } UIActivityIndicatorView *y = [[UIActivityIndicatorView alloc] initWithActivityIndicatorStyle:look().dark ? UIActivityIndicatorViewStyleWhite : UIActivityIndicatorViewStyleGray]; [y startAnimating]; if (!pic) [c add:y top:14];
    Btn *no = [[Btn alloc] initWith:@"Cancel" act:^{ Screen *x = me; if (!x) return; busy(nil); x->_load++; if (x->_stop) *x->_stop = true; [x->_waiting cancel]; x->_start = NO; [x showLoading:nil]; }]; Row *last = [Row new]; if (pic) [last add:[UIView new] width:-1]; [last add:no width:pic ? 90 : -1]; [c add:last top:14];
    _loading = [[Cover alloc] initWith:c width:pic ? 574 : 340]; UIView *v = Home.now.view ?: self.view; _loading.frame = v.bounds; _loading.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight; [v addSubview:_loading];
}

// ------------------------------------------------------------------ menus

- (void)menu:(int)n at:(UIView *)at {
    auto tick = [](bool on, NSString *s) { return on ? [@"\u2714  " stringByAppendingString:s] : s; }; NSArray<NSString *> *a = nil;
    switch (n) {
        case 0: a = _player ? @[ @"Play Song...", @"Play the demo song", @"Close File", @"Render Song to Video..." ] : @[ @"Play Song...", @"Play the demo song" ]; break;
        case 1: a = @[ @"Play/Pause", @"Stop", @"Skip Fwd", @"Skip Back", @"Faster Playback", @"Slower Playback", @"Reset", @"Faster Notes", @"Slower Notes", @"Volume Up", @"Volume Down", @"Mute", @"Semitone Up", @"Semitone Down", @"Pitch and Semitones..." ]; break;
        case 2: a = @[ tick(S.keepToolbar, @"Playback toolbar in full screen"), tick(S.view.keyboard, @"Keyboard"), @"Full Screen", tick(S.trail.on, @"3D view (MIDITrail)"), @"3D view settings...", tick(S.graphs.on, @"Graphs"), @"Graphs settings...", @"Anti-aliasing (SSAA)...", @"Frame rate limit...", tick(!S.view.ticks, @"Time based note timing"), tick(S.view.ticks, @"Tick based note timing"), tick(!S.view.falling && Both::way(S) == Both::SIDE, @"PFA and MIDITrail, side by side"), tick(!S.view.falling && Both::way(S) == Both::OVER, @"PFA and MIDITrail, one above the other"), tick(!S.view.falling && Both::way(S) == Both::FRONT, @"MIDITrail in front of PFA"), tick(S.view.falling && !S.view.neon && Both::flat(S), @"Synthesia view, classic"), tick(S.view.falling && S.view.neon && Both::flat(S), @"Synthesia view, neon"), tick(S.view.falling && Both::way(S) == Both::SIDE, @"Synthesia and MIDITrail, side by side"), tick(S.view.falling && Both::way(S) == Both::OVER, @"Synthesia and MIDITrail, one above the other"), tick(S.view.falling && Both::way(S) == Both::FRONT, @"MIDITrail in front of Synthesia"), @"Synthesia settings..." ]; break;
        case 3: a = @[ @"Preferences..." ]; break;
        default: a = @[ @"About MIDI Suite...", @"Crash log..." ]; break;
    }
    choose(at, nil, a, ^(int i) { if (i >= 0) [self command:n * 100 + i]; });
}
/// For the test run: writes a song of four million notes and plays it in the 3D view, its notes all in the page file or, where there is room, in memory.
- (void)large:(BOOL)paged {
    std::vector<uint8_t> d; const auto text = [&](const char *t) { d.insert(d.end(), t, t + 4); }; const auto be = [&](uint32_t v, int n) { for (int i = n - 1; i >= 0; i--) d.push_back((uint8_t)(v >> i * 8)); };
    text("MThd"); be(6, 4); be(1, 2); be(16, 2); be(480, 2);
    for (int t = 0; t < 16; t++) {
        std::vector<uint8_t> e; e.reserve(1600000); const auto put = [&](std::initializer_list<int> l) { for (int x : l) e.push_back((uint8_t)x); };
        for (int i = 0; i < 250000; i++) { const int k = 12 + (i * (t + 3) + t * 7) % 104; if (i) put({ 0, k, 40 + t * 5 }); else put({ 0, 0x90 | t, k, 90 }); put({ 1, k, 0 }); }
        put({ 0, 0xFF, 0x2F, 0 }); text("MTrk"); be((uint32_t)e.size(), 4); d.insert(d.end(), e.begin(), e.end());
    }
    NSString *p = [NSTemporaryDirectory() stringByAppendingPathComponent:@"Large test.mid"]; FILE *f = fopen(p.UTF8String, "wb"); if (!f) return; fwrite(d.data(), 1, d.size(), f); fclose(f);
    Song::paging = paged ? Song::ALWAYS : Song::AUTO; S.trail.on = true; [self open:[NSURL fileURLWithPath:p] start:YES];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)8e9), dispatch_get_main_queue(), ^{ Song *s = self->_song.get(); NSLog(@"LARGE %lld notes, %lld bytes in the page file, %lld in memory", s ? s->notes : 0LL, s ? s->paged() : 0LL, s ? s->held() : 0LL); });
}
- (void)command:(int)c {
    switch (c) {
        case 0: [self pick:NO]; break;
        case 1: [self open:[NSBundle.mainBundle URLForResource:@"Godowsky - Study of Chopin Etude Op. 10, No. 1" withExtension:@"mid"] start:YES]; break;
        case 2: [self closeSong]; break;
        case 3: case 900: if (_song) { [self pauseNow]; UIView *v = Home.now.view ?: self.view; VideoBox *b = [[VideoBox alloc] initWith:_song]; b.frame = v.bounds; [v addSubview:b]; if (c == 900) { S.vidW = 1280; S.vidH = 720; S.vidFps = 30; [b limit:4]; } } break;       // (900: a short one, for the test run)
        case 100: if (_player) [self setPaused:!_player->paused()]; break;
        case 101: [self stop]; break; case 102: [self skip:1]; break; case 103: [self skip:-1]; break;
        case 104: [self setSpeed:_rate + 0.1]; break; case 105: [self setSpeed:_rate - 0.1]; break; case 106: [self setSpeed:1]; break;
        case 107: [self setNotes:S.view.noteSpeed / 1.1]; break; case 108: [self setNotes:S.view.noteSpeed * 1.1]; break;
        case 109: S.volume = MIN(1, S.volume + 0.1); [self volume]; break; case 110: S.volume = MAX(0, S.volume - 0.1); [self volume]; break; case 111: S.mute = !S.mute; [self volume]; break; case 112: [self step:1]; break; case 113: [self step:-1]; break; case 114: [self pitch]; break;
        case 200: S.keepToolbar = !S.keepToolbar; [self.view setNeedsLayout]; break; case 201: S.view.keyboard = !S.view.keyboard; [self seen]; break; case 202: [self full:YES]; break;
        case 203: S.both = false; S.trail.on = !S.trail.on; [self viewed]; break; case 214: case 215: { const bool neon = c == 215; [self falling:!(S.view.falling && S.view.neon == neon && Both::flat(S)) neon:neon]; break; } case 211: case 212: case 213: case 216: case 217: case 218: { const bool falls = c > 215, on = Both::way(S) != c - (falls ? 215 : 210) || S.view.falling != falls; S.view.falling = falls; [self both:on two:c - (falls ? 215 : 210)]; break; } case 219: [self prefs:11]; break; case 204: [self prefs:5]; break; case 205: S.graphs.on = !S.graphs.on; [self seen]; break; case 206: [self prefs:6]; break; case 207: [self prefs:S.trail.on ? 5 : 0]; break; case 208: [self prefs:3]; break; case 209: S.view.ticks = false; [self seen]; break; case 210: S.view.ticks = true; [self seen]; break;
        case 309: [self prefs:9]; break; case 909: S.synth.gpu = true; [self heard:YES]; [self prefs:9]; [_prefs compare]; break; case 910: S.cpuDraw = true; [self seen]; break; case 911: S.cpuDraw = false; S.trail.on = S.look.bloom = S.look.rays = true; [self seen]; break; case 912: [self prefs:10]; break; case 913: S.trail.on = false; S.look.preset(4); [self seen]; break; case 914: case 915: [self large:c == 914]; break;       // (909 to 915: for the test run)
        case 300: [self prefs:0]; break; case 301: [Home.now show:2 page:0]; break; case 302: [Home.now show:2 page:1]; break; case 400: [self about]; break; case 401: [self crashes:nil]; break; case 920: crashNote(@"The test of the crash log"); *(volatile int *)16 = 1; break;
        default: break;
    }
    saveSettings();
}
/// The crash log, and a way to send it. (Share needs a place to point at)
- (void)crashes:(UIView *)at {
    NSString *t = crashLog(); if (!t.length) { tell(@"Crash log", @"No crash has been written down. If MIDI Suite crashes, the next start puts what is known about it here, and into \"Crash log.txt\" in the Files app, On My iPad > MIDI Suite."); return; }
    Column *c = [Column new]; __block Cover *v; UILabel *h = text(@"Crash log"); h.font = [UIFont boldSystemFontOfSize:17]; [c add:h top:0]; [c add:note(@"The newest one is first. The same text is in \"Crash log.txt\" in the Files app, On My iPad > MIDI Suite.") top:6]; [c add:note(t.length > 12000 ? [[t substringToIndex:12000] stringByAppendingString:@"\n..."] : t) top:10];
    Row *r = [Row new]; __block __weak Btn *from; Btn *send = [[Btn alloc] initWith:@"Share..." act:^{ UIActivityViewController *a = [[UIActivityViewController alloc] initWithActivityItems:@[ crashFile() ] applicationActivities:nil]; a.popoverPresentationController.sourceView = from; a.popoverPresentationController.sourceRect = from.bounds; [front() presentViewController:a animated:YES completion:nil]; }]; from = send;
    [r add:send width:-1]; [r add:[[Btn alloc] initWith:@"Clear" act:^{ [NSFileManager.defaultManager removeItemAtURL:crashFile() error:nil]; [v removeFromSuperview]; v = nil; }] width:-1]; [r add:[[Btn alloc] initWith:@"Close" act:^{ [v removeFromSuperview]; v = nil; }] width:-1]; [c add:r top:14];
    v = [[Cover alloc] initWith:c width:640]; v.frame = self.view.bounds; v.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight; [self.view addSubview:v];
}
- (void)about {
    NSString *t = [NSString stringWithContentsOfFile:[NSBundle.mainBundle pathForResource:@"about" ofType:@"txt"] encoding:NSUTF8StringEncoding error:nil] ?: @""; Column *c = [Column new]; __block Cover *v; UILabel *h = text(@"About MIDI Suite"); h.font = [UIFont boldSystemFontOfSize:17]; [c add:h top:0]; [c add:note(t) top:10];
    [c add:[[Btn alloc] initWith:@"OK" act:^{ [v removeFromSuperview]; v = nil; }] top:14]; v = [[Cover alloc] initWith:c width:640]; v.frame = self.view.bounds; v.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight; [self.view addSubview:v];
}
- (void)prefs:(int)n { if (_full) [self full:NO]; if (!_prefs) { _prefs = [[PrefsPage alloc] initWith:self omni:NO]; [self.view insertSubview:_prefs aboveSubview:_main]; } [_prefs tab:n]; [self.view setNeedsLayout]; }
- (void)closePrefs { [_prefs endEditing:YES]; const BOOL re = _prefs.restart, theme = _prefs.theme; [_prefs removeFromSuperview]; _prefs = nil; saveSettings(); if (theme) [self rebuild]; [self heard:re]; [self.view setNeedsLayout]; [self seen]; [self becomeFirstResponder]; }

/// The original's keys, for a keyboard.
- (NSArray<UIKeyCommand *> *)keyCommands {
    if (Home.now.shown != 0 || _prefs || _loading || self.presentedViewController || _speedBox.isFirstResponder || _notesBox.isFirstResponder) return @[];
    struct K { NSString *key; UIKeyModifierFlags m; }; static const K keys[] = { { @"o", UIKeyModifierCommand }, { @"w", UIKeyModifierCommand }, { @" ", 0 }, { @".", 0 }, { UIKeyInputRightArrow, 0 }, { UIKeyInputLeftArrow, 0 }, { UIKeyInputDownArrow, 0 }, { UIKeyInputUpArrow, 0 }, { @"r", 0 }, { UIKeyInputDownArrow, UIKeyModifierShift }, { UIKeyInputUpArrow, UIKeyModifierShift },
        { UIKeyInputUpArrow, UIKeyModifierAlternate }, { UIKeyInputDownArrow, UIKeyModifierAlternate }, { @"m", 0 }, { @"k", UIKeyModifierCommand }, { @"f", UIKeyModifierCommand }, { @"t", UIKeyModifierCommand }, { @"g", UIKeyModifierCommand }, { @"b", UIKeyModifierCommand }, { @"p", UIKeyModifierCommand }, { UIKeyInputUpArrow, UIKeyModifierCommand }, { UIKeyInputDownArrow, UIKeyModifierCommand } };
    NSMutableArray *a = [NSMutableArray new]; for (const K &k : keys) { UIKeyCommand *c = [UIKeyCommand keyCommandWithInput:k.key modifierFlags:k.m action:@selector(key:)]; if (@available(iOS 15.0, *)) c.wantsPriorityOverSystemBehavior = YES; [a addObject:c]; } return a;
}
- (void)key:(UIKeyCommand *)k {
    NSString *s = k.input; const UIKeyModifierFlags m = k.modifierFlags; int c = -1;
    if (m & UIKeyModifierCommand) { if ([s isEqualToString:@"f"]) { if (_song) [self full:!_full]; return; } c = [s isEqualToString:@"o"] ? 0 : [s isEqualToString:@"w"] ? 2 : [s isEqualToString:@"k"] ? 201 : [s isEqualToString:@"t"] ? 203 : [s isEqualToString:@"g"] ? 205 : [s isEqualToString:@"b"] ? (210 + S.two) : [s isEqualToString:UIKeyInputUpArrow] ? 112 : [s isEqualToString:UIKeyInputDownArrow] ? 113 : 300; }
    else if ([s isEqualToString:UIKeyInputDownArrow]) c = m & UIKeyModifierAlternate ? 110 : m & UIKeyModifierShift ? 107 : 104; else if ([s isEqualToString:UIKeyInputUpArrow]) c = m & UIKeyModifierAlternate ? 109 : m & UIKeyModifierShift ? 108 : 105;
    else c = [s isEqualToString:@" "] ? 100 : [s isEqualToString:@"."] ? 101 : [s isEqualToString:UIKeyInputRightArrow] ? 102 : [s isEqualToString:UIKeyInputLeftArrow] ? 103 : [s isEqualToString:@"r"] ? 106 : 111;
    [self command:c];
}
@end
