// PFAviz++'s Preferences, and OmniMIDI's lists editor and settings, which are pages of the same kind. Changes show at once.
#import "Fonts.h"
#import "Home.h"
#include "../core/Combine.h"
#import "Screen.h"
#import "Video.h"

static NSString *const TABS[] = { @"Notes & keys", @"Statistics", @"Audio", @"Interface", @"Misc", @"3D view", @"Graphs", @"Lists editor", @"Settings", @"GPU / CPU", @"Graphics", @"Synthesia" };
static const int PAGES[2][10] = { { 0, 11, 1, 2, 3, 4, 5, 10, 6, 9 }, { 7, 8 } };      // (Preferences', OmniMIDI's)
static NSArray<NSString *> *SSAA_(void) { return @[ @"Off", @"2x2 (4 samples)", @"3x3 (9 samples)", @"4x4 (16 samples)" ]; }

@implementation PrefsPage { __weak Screen *_on; UIScrollView *_scroll; Column *_page; Flow *_tabs; Row *_head; NSMutableArray<Btn *> *_btn; int _picked, _count; const int *_pages; NSString *_speeds; BOOL _testing; UIView *_cover; BOOL _omni; int _synPage, _synSystem; }
- (instancetype)initWith:(Screen *)s omni:(BOOL)omni {
    if ((self = [super initWithFrame:CGRectZero])) {
        _on = s; _omni = omni; _picked = -1; _pages = PAGES[omni ? 1 : 0]; _count = omni ? 2 : 10;
        _scroll = [UIScrollView new]; _scroll.keyboardDismissMode = UIScrollViewKeyboardDismissModeInteractive; _scroll.alwaysBounceVertical = YES; [self addSubview:_scroll];
        [self look]; NSNotificationCenter *n = NSNotificationCenter.defaultCenter; [n addObserver:self selector:@selector(fonts) name:@"fonts" object:nil]; [n addObserver:self selector:@selector(keyboard:) name:UIKeyboardWillChangeFrameNotification object:nil];
    }
    return self;
}
- (void)dealloc { [NSNotificationCenter.defaultCenter removeObserver:self]; }
- (void)look {
    __weak PrefsPage *me = self; self.backgroundColor = look().bg; [_head removeFromSuperview]; [_tabs removeFromSuperview]; _head = [Row new]; UILabel *t = text(_omni ? @"OmniMIDI" : @"Preferences"); t.font = [UIFont boldSystemFontOfSize:16]; [_head add:t width:-1];
    if (!_omni) [_head add:[[Btn alloc] initWith:@"OK" act:^{ PrefsPage *p = me; if (p) [p->_on closePrefs]; }] width:70]; [self addSubview:_head];
    _tabs = [Flow new]; _tabs.gap = 4; _btn = [NSMutableArray new]; for (int j = 0; j < _count; j++) { const int i = _pages[j]; Btn *b = [[Btn alloc] initWith:TABS[i] act:^{ PrefsPage *p = me; if (p) { [p tab:i]; if (!p->_omni) [p->_on seen]; } }]; [_btn addObject:b]; [_tabs add:b width:0]; } [self addSubview:_tabs]; [self setNeedsLayout];
}
- (void)fonts { if (_now == 7 && !self.hidden) [self tab:7]; }
- (void)keyboard:(NSNotification *)n { const CGRect k = [self convertRect:[n.userInfo[UIKeyboardFrameEndUserInfoKey] CGRectValue] fromView:nil]; const CGFloat over = MAX(0, CGRectGetMaxY(_scroll.frame) - k.origin.y); _scroll.contentInset = _scroll.scrollIndicatorInsets = UIEdgeInsetsMake(0, 0, CGRectIsEmpty(k) ? 0 : over, 0); }
- (void)layoutSubviews {
    [super layoutSubviews]; const CGFloat w = self.bounds.size.width, in = w - 20; _head.frame = CGRectMake(10, 6, in, [_head sizeThatFits:CGSizeMake(in, 100)].height); CGFloat y = CGRectGetMaxY(_head.frame) + 6; const CGFloat h = [_tabs sizeThatFits:CGSizeMake(in, 1000)].height; _tabs.frame = CGRectMake(10, y, in, h); y += h + 6;
    _scroll.frame = CGRectMake(0, y, w, MAX(0, self.bounds.size.height - y)); const CGFloat p = MIN(in, 1240), ph = [_page sizeThatFits:CGSizeMake(p, 1e6)].height; _page.frame = CGRectMake((w - p) / 2, 0, p, ph); _scroll.contentSize = CGSizeMake(w, ph + (_omni ? underBar() : 0)); _cover.frame = self.bounds;
}
- (BOOL)beside { return !_omni && (_now == 5 || _now == 6 || _now >= 10 || _now <= 1); }
- (void)tab:(int)n {
    const CGPoint at = n == _now ? _scroll.contentOffset : CGPointZero; [self endEditing:YES]; _now = n; for (int j = 0; j < _count; j++) _btn[(NSUInteger)j].lit = _pages[j] == n;
    [_page removeFromSuperview]; _page = [Column new]; _page.pad = UIEdgeInsetsMake(6, 0, 20, 0); Columns *c = [Columns new];
    switch (n) { case 0: [self keys:c]; break; case 1: [self stats:c]; break; case 2: [self audio:c]; break; case 3: [self face:c]; break; case 4: [self misc:c]; break; case 5: [self trail:c]; break; case 6: [self graphs:c]; break; case 7: [self list:c]; break; case 9: [self chips:c]; break; case 10: [self looks:c]; break; case 11: [self falls:c]; break; default: [self synth:c]; }
    [_page add:c top:0]; __weak PrefsPage *me = self;
    if (n != 7) [_page add:[[Btn alloc] initWith:@"Restore Defaults" act:^{ PrefsPage *p = me; if (!p) return; if (p->_now == 11) { S.view.syn.defaults([p synPage]); saveSettings(); [p->_on seen]; } else if (p->_now == 10) { S.look = LookSettings(); saveSettings(); [p->_on seen]; } else if (p->_now == 9) { S.cpuDraw = S.vidCpu = S.synth.gpu = false; saveSettings(); [p->_on heard:YES]; [p->_on seen]; } else if (p->_now == 8) { S.synthDefaults(); [p did:2]; } else { S.playerDefaults(); Song::paging = S.paging; p.theme = p.restart = YES; [p->_on seen]; } [p tab:p->_now]; }] top:14];
    [_scroll addSubview:_page]; [self setNeedsLayout]; [self layoutIfNeeded]; _scroll.contentOffset = CGPointMake(0, MAX(0, MIN(at.y, _scroll.contentSize.height - _scroll.bounds.size.height)));
}

// ------------------------------------------------------------------ parts of the pages

- (Group *)group:(NSString *)t in:(UIView *)c { Group *g = [[Group alloc] initWith:t]; [c addSubview:g]; return g; }
- (void)sw:(Group *)g :(NSString *)s :(bool *)v { [self sw:g :s :v heard:0]; }
/// heard: 0 what is seen; 1 what the synth takes at once; 2 the sound is started anew when Preferences closes.
- (void)sw:(Group *)g :(NSString *)s :(bool *)v heard:(int)h { __weak PrefsPage *me = self; [g add:[[Check alloc] initWith:s on:*v round:NO act:^(int x) { *v = x != 0; [me did:h]; }] top:0]; }
- (void)did:(int)h { if (h == 0) [_on seen]; else if (h == 1) [_on heard:NO]; else if (_omni) { [_on heard:YES]; } else self.restart = YES; if (_omni) saveSettings(); }
- (UIView *)num:(NSString *)a value:(double)v :(double)lo :(double)hi unit:(NSString *)b act:(ToNum)f { Row *r = [Row new]; [r add:text(a) width:b.length ? 0 : -1]; Num *n = [[Num alloc] initWith:v low:lo high:hi act:f]; n.accessibilityLabel = a; [r add:n width:76]; if (b.length) [r add:text(b) width:-1]; return r; }
- (void)num:(Group *)g :(NSString *)a :(int *)v :(double)lo :(double)hi :(NSString *)b heard:(int)h { __weak PrefsPage *me = self; [g add:[self num:a value:*v :lo :hi unit:b act:^(double x) { *v = (int)x; [me did:h]; }] top:6]; }
- (void)pick:(Group *)g :(NSString *)a :(NSArray<NSString *> *)items :(int)at act:(ToInt)f { Row *r = [Row new]; [r add:text(a) width:0]; [r add:[[Combo alloc] initWith:a items:items at:at act:f] width:-1]; [g add:r top:6]; }
- (void)slide:(Group *)g :(NSString *)s :(double)lo :(double)hi :(double)v :(NSString *)unit act:(ToNum)f { [self slide:g :s :lo :hi :v :unit whole:unit.length == 0 && hi == Settings::FPS_MOST wide:132 act:f]; }
/// whole: only whole numbers; wide: the name's room.
- (void)slide:(Group *)g :(NSString *)s :(double)lo :(double)hi :(double)v :(NSString *)unit whole:(bool)whole wide:(CGFloat)wide act:(ToNum)f {
    UILabel *t = text([ns(decimal(v, 2)) stringByAppendingString:unit]); t.textAlignment = NSTextAlignmentRight;
    Bar *b = [[Bar alloc] initWith:1000 value:(int)lround((v - lo) / (hi - lo) * 1000) name:s changed:^(int x) { double d = lo + (hi - lo) * x / 1000; d = whole ? std::round(d) : std::round(d * 100) / 100; t.text = [ns(decimal(d, 2)) stringByAppendingString:unit]; f(d); }];
    Row *r = [Row new]; [r add:text(s) width:wide]; [r add:b width:-1]; [r add:t width:60]; [g add:r top:0];
}
- (void)slide:(Group *)g :(NSString *)s :(double)lo :(double)hi :(double *)v :(NSString *)unit { __weak PrefsPage *me = self; [self slide:g :s :lo :hi :*v :unit act:^(double x) { *v = x; [me did:0]; }]; }
- (UIView *)swatch:(int)c name:(NSString *)name act:(ToInt)f { __block int now = c; __weak PrefsPage *me = self; __block __weak Btn *weak; Btn *b = [[Btn alloc] initWith:@"" act:^{ [me color:name from:now act:^(int x) { now = x; weak.layer.backgroundColor = rgb(x).CGColor; f(x); }]; }]; weak = b; b.accessibilityLabel = name; b.layer.backgroundColor = rgb(c).CGColor; return b; }
- (void)color:(NSString *)name from:(int)c act:(ToInt)f {
    __block int now = c; Column *in = [Column new]; UILabel *h = text(name); h.font = [UIFont boldSystemFontOfSize:16]; [in add:h top:0]; UILabel *see = text(@" \n "); see.backgroundColor = rgb(c); [in add:see top:8]; NSArray<NSString *> *l = @[ @"Red", @"Green", @"Blue" ];
    for (int i = 0; i < 3; i++) { const int sh = 16 - 8 * i; Row *r = [Row new]; [r add:text(l[(NSUInteger)i]) width:54]; [r add:[[Bar alloc] initWith:255 value:c >> sh & 255 name:l[(NSUInteger)i] changed:^(int x) { now = (now & ~(255 << sh)) | x << sh; see.backgroundColor = rgb(now); }] width:-1]; [in add:r top:4]; }
    __weak PrefsPage *me = self; Act gone = ^{ PrefsPage *p = me; if (p) { [p->_cover removeFromSuperview]; p->_cover = nil; } }; Row *r = [Row new]; [r add:[[Btn alloc] initWith:@"Cancel" act:gone] width:-1]; [r add:[[Btn alloc] initWith:@"OK" act:^{ gone(); f(now); }] width:-1]; [in add:r top:12]; _cover = [[Cover alloc] initWith:in width:380]; [self addSubview:_cover]; [self setNeedsLayout];
}

// ------------------------------------------------------------------ the pages

- (void)smooth:(Group *)g deep:(BOOL)deep { int *v = deep ? &S.ssTrail : &S.ssPfa; __weak PrefsPage *me = self; [self pick:g :@"Anti-aliasing (SSAA):" :SSAA_() :*v - 1 act:^(int x) { *v = x + 1; [me did:0]; }]; [g add:note(@"Smooths edges and movement: the picture is drawn larger and averaged. While playing it is lowered by itself where the graphics can't keep up.") top:4]; }
- (int)synPage { return _synPage ? _synPage - 1 : S.view.neon ? 2 : 0; }
/// The Synthesia views' settings, from SynTable.
- (void)falls:(UIView *)p {
    __weak PrefsPage *me = self; Group *g = [self group:@"Synthesia view" in:p]; const int page = self.synPage;
    [self pick:g :@"Shown now:" :@[ @"PFA", @"Synthesia, classic", @"Synthesia, neon" ] :S.view.falling ? S.view.neon ? 2 : 1 : 0 act:^(int x) { PrefsPage *y = me; if (!y) return; S.view.falling = x > 0; if (x > 0) { S.view.neon = x == 2; if (y->_synPage != 2) y->_synPage = 0; } [y did:0]; [y tab:11]; }];
    [self pick:g :@"Settings of:" :@[ @"Classic", @"Classic: particle systems", @"Neon" ] :page act:^(int x) { PrefsPage *y = me; if (!y) return; y->_synPage = x + 1; [y tab:11]; }];
    if (page != 1) _synSystem = 0; else { NSMutableArray<NSString *> *n = [NSMutableArray new]; for (int i = 0; i < syn::SYSTEMS; i++) [n addObject:[NSString stringWithFormat:@"Particle system %d", i + 1]]; [self pick:g :@"System:" :n :_synSystem act:^(int x) { PrefsPage *y = me; if (!y) return; y->_synSystem = x; [y tab:11]; }]; }
    [g add:note(page == 1 ? @"To see particles, set Spawn location to anything but None." : @"Every setting that MidiX has for this look. Restore Defaults at the bottom sets this page back.") top:4];
    std::string now; const int n = _synSystem;
    for (const syn::Row &row : syn::ROWS) {
        const syn::Row *const r = &row; if (r->page != page) continue; if (now != r->group) { now = r->group; g = [self group:@(r->group) in:p]; } if (r->at < 0) { [g add:note(@(r->label)) top:2]; continue; }
        const double x = S.view.syn.v[(size_t)(r->at + n * syn::EACH)]; ToNum set = ^(double o) { S.view.syn.set(*r, n, o); [me did:0]; };
        if (r->kind == syn::CHECK) [g add:[[Check alloc] initWith:@(r->label) on:x != 0 round:NO act:^(int o) { set(o ? 1 : 0); }] top:0];
        else if (r->kind == syn::LIST) { const bool all = r->at == syn::N_QUALITY; [self pick:g :[@(r->label) stringByAppendingString:@":"] :[@(r->of) componentsSeparatedByString:@","] :(int)x act:^(int o) { set(o); if (all) [me tab:11]; }]; }
        else if (r->kind == syn::COLOUR) { Row *l = [Row new]; [l add:text(@(r->label)) width:-1]; [l add:[self swatch:(int)x name:@(r->label) act:^(int o) { set(o); }] width:44]; [g add:l top:6]; }
        else [self slide:g :@(r->label) :r->lo :r->hi :x :@"" whole:r->kind == syn::WHOLE wide:170 act:set];
    }
    g = [self group:@"Who made it" in:p]; [g add:note(@"Both looks are from MidiX, created by CTR495 (@ctr495 on Discord): https://getcmdx.dev/midix. The classic one is the Synthesia X pack, Release 2, for Zenith: code by Arduano, design and textures by MBMS. When you share a video of it, please credit Zenith and the Synthesia X pack in its description.") top:0];
}
- (void)keys:(UIView *)p {
    ViewSettings &v = S.view; Group *g = [self group:@"Keys" in:p]; __weak PrefsPage *me = self; NSArray<NSString *> *n = @[ @"Show all 128 keys", @"Show all 88 keys", @"Show the song's keys", @"Show keys:" ]; const int id[] = { ViewSettings::ALL128, ViewSettings::ALL88, ViewSettings::SONG, ViewSettings::CUSTOM };
    for (int i = 0; i < 4; i++) { const int k = id[i]; [g add:[[Check alloc] initWith:n[(NSUInteger)i] on:v.keys == k round:YES act:^(int x) { S.view.keys = k; [me did:0]; [me tab:0]; }] top:0]; }
    if (v.keys == ViewSettings::CUSTOM) { NSMutableArray *ks = [NSMutableArray new]; NSArray *l = @[ @"C", @"C#", @"D", @"D#", @"E", @"F", @"F#", @"G", @"G#", @"A", @"A#", @"B" ]; for (int i = 0; i < 128; i++) [ks addObject:[NSString stringWithFormat:@"%@%d", l[(NSUInteger)(i % 12)], i / 12 - 1]]; Row *r = [Row new]; [r add:[[Combo alloc] initWith:@"First key" items:ks at:v.firstKey act:^(int x) { S.view.firstKey = x; [me did:0]; }] width:90]; [r add:text(@"through") width:0]; [r add:[[Combo alloc] initWith:@"Last key" items:ks at:v.lastKey act:^(int x) { S.view.lastKey = x; [me did:0]; }] width:90]; [g add:r top:0]; }
    g = [self group:@"Note drawing (PFA and Synthesia views)" in:p]; [self sw:g :@"Clean drawing: leaves out quirks of the original's note drawing" :&v.clean]; [self sw:g :@"Show the key dividers and measure lines" :&v.lines];
    [self pick:g :@"Key and note look:" :@[ @"PFA", @"PFA, flat", @"Synthesia, classic", @"Synthesia, neon" ] :v.falling ? v.neon ? 3 : 2 : v.flat ? 1 : 0 act:^(int x) { S.view.falling = x > 1; if (x > 1) S.view.neon = x == 3; else S.view.flat = x == 1; [me did:0]; }]; [g add:note(@"The Synthesia looks take the PFA view's place everywhere: on the screen, beside or behind MIDITrail, and in videos. All their settings are on the Synthesia page.") top:2]; [self smooth:g deep:NO];
    g = [self group:@"Note timing (both views)" in:p]; NSArray<NSString *> *kinds = @[ @"Time based: notes always move at the same speed", @"Tick based: notes move with the song's beats, so they go faster where the tempo rises" ];
    for (int i = 0; i < 2; i++) [g add:[[Check alloc] initWith:kinds[(NSUInteger)i] on:v.ticks == (i == 1) round:YES act:^(int x) { S.view.ticks = i == 1; [me did:0]; [me tab:0]; }] top:0];
    [g add:note(@"Only the picture: the sound is the same. A song that never changes its tempo looks the same either way.") top:2];
    g = [self group:@"Track colours" in:p]; [g add:[self num:@"Colours:" value:(double)v.colors.size() :1 :128 unit:@"" act:^(double x) { std::vector<int> d = Tint::palette(MAX(16, (int)x)), &o = S.view.colors; const size_t was = o.size(); if (was == (size_t)x) return; o.resize((size_t)x); for (size_t i = was; i < o.size(); i++) o[i] = d[i]; [me did:0]; dispatch_async(dispatch_get_main_queue(), ^{ [me tab:0]; }); }] top:4];
    [self pick:g :@"After the last colour:" :@[ @"then random", @"loop" ] :v.loopColors act:^(int x) { S.view.loopColors = x == 1; [me did:0]; }]; [g add:note(@"Tap a colour to change it.") top:6]; Flow *f = [Flow new]; f.gap = 6;
    for (size_t i = 0; i < v.colors.size(); i++) [f add:[self swatch:v.colors[i] name:[NSString stringWithFormat:@"Track colour %zu", i + 1] act:^(int x) { if (i < S.view.colors.size()) S.view.colors[i] = x; [me did:0]; }] width:44];
    [g add:f top:4];
}
- (void)stats:(UIView *)p {
    __weak PrefsPage *me = self; Group *g = [self group:@"Lines" in:p]; for (int i = 0; i < Stats::LINES; i++) if (*Stats::NAMES[i]) [g add:[[Check alloc] initWith:@(Stats::NAMES[i]) on:S.stats >> i & 1 round:NO act:^(int x) { S.stats = x ? S.stats | 1 << i : S.stats & ~(1 << i); [me did:0]; }] top:0];
    [g add:note(@"Device heat: iPadOS tells apps only whether the iPad is normal, warm, hot or very hot, not the temperatures of its CPU and GPU. When it is hot, iPadOS slows it down.") top:4];
    g = [self group:@"Box" in:p]; [self num:g :@"Letter height:" :&S.statPx :6 :40 :@"" heard:0]; [self pick:g :@"Corner:" :@[ @"Top right", @"Top left", @"Bottom right", @"Bottom left" ] :S.statCorner act:^(int x) { S.statCorner = x; [me did:0]; }]; [self sw:g :@"Background" :&S.statBack]; [self sw:g :@"Text shadow" :&S.statShadow];
}
- (void)audio:(UIView *)p {
    __weak PrefsPage *me = self; Group *g = [self group:@"Output" in:p]; NSArray<NSString *> *n = @[ @"Pre-Render: made ahead of playback, so dense passages play every note", @"Whole song first: all of it is made before it plays, the same sound as in a video", @"Live: made as it plays, within the synthesizer's rendering time" ];
    const int was = !S.prerender ? 2 : S.whole ? 1 : 0; for (int i = 0; i < 3; i++) [g add:[[Check alloc] initWith:n[(NSUInteger)i] on:was == i round:YES act:^(int x) { S.prerender = i < 2; S.whole = i == 1; [me did:2]; [me tab:2]; }] top:0];
    [g add:note(@"Whole song first: how long it takes depends on the song and the device; it then plays without leaving anything out, however dense it is. The sound is kept in a file of about 23 MB a minute (at 48 kHz) while the song is open; where there is no room for it, 60 seconds are made ahead instead. With Pre-Render nothing is left out either, as long as the sound is made in time.") top:4];
    g = [self group:@"Pre-Render" in:p]; [self num:g :@"Render ahead:" :&S.ahead :1 :60 :@"seconds" heard:2]; [self sw:g :@"Auto-degrade when the audio would run out" :&S.degrade heard:1]; [self sw:g :@"Limiter (keeps the audio under full scale)" :&S.synth.limiter heard:1];
    [self sw:g :@"Reverb and chorus" :&S.synth.effects heard:1]; [self slide:g :@"Reverb" :0 :300 :S.synth.reverb * 100 :@"%" act:^(double x) { S.synth.reverb = x / 100; [me did:1]; }]; [self slide:g :@"Chorus" :0 :300 :S.synth.chorus * 100 :@"%" act:^(double x) { S.synth.chorus = x / 100; [me did:1]; }];
    [g add:note(@"100% plays them as the song asks (many songs ask for no chorus at all). Above 100% they are added to every note. The same as in OmniMIDI's settings, and heard about half a second after a change.") top:2];
    g = [self group:@"Pitch" in:p]; [g add:[[PitchView alloc] initWithScreen:_on] top:0];
    g = [self group:@"Art notes" in:p]; [self pick:g :@"Leave out of the sound:" :@[ @"Nothing", @"Art notes", @"Art notes, strictly" ] :S.arts act:^(int x) { S.arts = x; [me did:1]; [me tab:2]; }];
    { const int64_t n = [_on artsLeft]; [g add:note([@"Looks ahead in the song for the notes that are there to be looked at: very many at once, quieter than the music, in walls of neighbouring keys, or on all twelve notes of the scale alike. They are still drawn, but no longer slow the sound down or drown the music. Where nothing else plays, they are heard, and so are soft notes that repeat the tune, as many songs make their reverb of them. With Nothing every note goes to the synthesizer, and OmniMIDI's limit of notes per second doesn't count either; that takes more work, and the loudest notes come first where there are more than there are voices." stringByAppendingString:n < 0 ? @"" : [NSString stringWithFormat:@" Left out of this song so far: %@.", ns(count(n))]]) top:4]; }
    g = [self group:@"Sending" in:p]; [self sw:g :@"Skip notes quieter than the velocity below" :&S.velFloor heard:1]; [self num:g :@"Velocity:" :&S.minVel :1 :127 :@"" heard:1]; [self sw:g :@"Collapse stacked notes" :&S.collapse heard:1];
}
/// The effects, each with its own switch.
- (void)look:(Group *)g :(NSString *)s :(bool *)v { __weak PrefsPage *me = self; Check *c = [[Check alloc] initWith:s on:*v round:NO act:^(int x) { *v = x != 0; saveSettings(); [me did:0]; [me tab:10]; }]; c.enabled = !S.cpuDraw; [g add:c top:0]; }
- (void)looks:(UIView *)p {
    LookSettings &k = S.look; __weak PrefsPage *me = self; NSString *pc = @"%"; Group *g = [self group:@"Graphics effects" in:p];
    [g add:note(S.cpuDraw ? @"The CPU draws the picture now, and the effects need the GPU: choose GPU for Graphics in the GPU / CPU tab." : @"Each effect gives the GPU more to do. If playback gets less smooth, turn some off or lower the anti-aliasing. Videos get the same effects.") top:4];
    if (!S.cpuDraw && S.vidCpu) [g add:note(@"Videos are drawn by the CPU now (GPU / CPU tab): they get no effects.") top:2];
    { const int kind = k.preset(); NSMutableArray<NSString *> *names = [NSMutableArray new]; for (int i = 0; i < LookSettings::PRESETS; i++) [names addObject:@(LookSettings::presetName(i))]; if (kind < 0) [names addObject:@"Your own"];
        Row *r = [Row new]; [r add:text(@"Overall quality:") width:0]; Combo *c = [[Combo alloc] initWith:@"Overall quality:" items:names at:kind < 0 ? LookSettings::PRESETS : kind act:^(int x) { if (x < LookSettings::PRESETS) { S.look.preset(x); saveSettings(); [me did:0]; } [me tab:10]; }]; c.enabled = !S.cpuDraw; [r add:c width:-1]; [g add:r top:6]; }
    [self smooth:g deep:S.trail.on]; [self sw:g :@"Simpler picture while this device can't keep up" :&S.adapt]; [g add:note(@"While playing: without the effects, and then the 3D view drawn smaller than it is shown, until it runs smoothly again. Paused pictures and videos are always as set.") top:2];
    g = [self group:@"Notes and keys" in:p]; [self look:g :@"Glossy notes" :&k.gloss]; if (k.gloss) [self slide:g :@"Gloss" :0 :100 :&k.glossStrength :pc];
    [self look:g :@"Sparks where notes meet the keys" :&k.sparks]; if (k.sparks) { [self slide:g :@"How many" :0 :200 :&k.sparkAmount :pc]; [self slide:g :@"Size" :50 :200 :&k.sparkSize :pc]; }
    [self look:g :@"Playing keys shine (flat view)" :&k.keys]; if (k.keys) [self slide:g :@"Shine" :0 :200 :&k.keyLight :pc]; if (S.trail.on) [g add:note(@"The 3D view has a shine of its own: Aura, in the 3D view tab.") top:2];
    g = [self group:@"Bloom" in:p]; [self look:g :@"Bloom: bright notes glow" :&k.bloom];
    if (k.bloom) { [self slide:g :@"Strength" :0 :200 :&k.bloomStrength :pc]; [self slide:g :@"Size" :0 :100 :&k.bloomSize :pc]; [self slide:g :@"Glows from" :0 :100 :&k.bloomFrom :pc]; [g add:note(@"Glows from: how bright something has to be. Lower makes more of the picture glow.") top:2]; }
    g = [self group:@"Ray tracing (3D view)" in:p]; [self look:g :@"Ray tracing: a glossy floor, and light from the playing keys" :&k.rays];
    if (!S.trail.on) { [g add:note(@"This one is only seen in the 3D view, which is off.") top:2]; [g add:[[Btn alloc] initWith:@"Turn on the 3D view" act:^{ S.trail.on = true; [me did:0]; [me tab:10]; }] top:6]; }
    if (k.rays) { [self pick:g :@"Quality:" :@[ @"Low (4 rays, half size)", @"Medium (8 rays)", @"High (16 rays)" ] :k.quality act:^(int x) { S.look.quality = x; [me did:0]; }]; [self slide:g :@"Reflections" :0 :100 :&k.reflection :pc]; [self slide:g :@"Roughness" :0 :100 :&k.rough :pc]; [self slide:g :@"Light" :0 :200 :&k.light :pc]; }
    [g add:note(@"Rays go from the floor to the notes above it and to the lit keys, and notes in between cast shadows. It works on any GPU, without special ray tracing hardware, and is the slowest effect here.") top:2];
    g = [self group:@"More" in:p]; [self look:g :@"Notes fade into the distance (3D view)" :&k.fade]; if (k.fade) [self slide:g :@"Fade" :0 :100 :&k.fadeStrength :pc];
    [self look:g :@"Darker corners (vignette)" :&k.corners]; if (k.corners) [self slide:g :@"Darkness" :0 :100 :&k.cornerStrength :pc];
    [self look:g :@"Adjust the colours" :&k.colours]; if (k.colours) { [self slide:g :@"Brightness" :50 :150 :&k.brightness :pc]; [self slide:g :@"Contrast" :50 :150 :&k.contrast :pc]; [self slide:g :@"Saturation" :0 :200 :&k.saturation :pc]; }
}
/// What the graphics chip does, and what the processor.
- (void)choose:(Group *)g :(BOOL)gpu act:(ToInt)f { for (int i = 0; i < 2; i++) [g add:[[Check alloc] initWith:i ? @"CPU" : @"GPU" on:gpu == (i == 0) round:YES act:^(int x) { f(i == 0); }] top:0]; }
- (void)chips:(UIView *)p {
    __weak PrefsPage *me = self; Group *g = [self group:@"Synth (the sound)" in:p];
    [self choose:g :S.synth.gpu act:^(int x) {
        PrefsPage *y = me; if (!y) return; const std::string why = x ? Gpu::probe() : ""; if (!why.empty()) { tell(@"The GPU can't make the sound here", [ns(why) stringByAppendingString:@"\n\nThe CPU goes on making it."]); [y tab:9]; return; }
        S.synth.gpu = x != 0; saveSettings(); [y->_on heard:YES]; [y tab:9];
    }];
    if (S.synth.gpu && !Gpu::problem().empty()) [g add:note(ns(Gpu::problem() + " The CPU makes the sound for now.")) top:2]; else if (S.synth.gpu && Gpu::full) [g add:note(@"Your soundfont is larger than the GPU has room for: the CPU plays the notes that don't fit.") top:2];
    [g add:note(@"Both sound the same. The GPU helps most with a great many notes at once, above all with sinc interpolation; ordinary songs can be faster on the CPU. The CPU always follows the notes.") top:2];
    Btn *b = [[Btn alloc] initWith:_testing ? @"Measuring..." : @"Compare their speed" act:^{ [me compare]; }]; b.enabled = [_on song] && !_testing; [g add:b top:8]; if (_speeds || ![_on song]) [g add:note(_speeds ?: @"Open a song to compare them with it.") top:4];
    g = [self group:@"Graphics (the picture)" in:p]; [self choose:g :!S.cpuDraw act:^(int x) { S.cpuDraw = !x; saveSettings(); [me did:0]; [me tab:9]; }];
    [g add:note(@"Both draw the same picture. The GPU is much faster at high resolutions and with anti-aliasing; with the CPU, the GPU only puts the finished picture on the screen.") top:2];
    g = [self group:@"Video rendering" in:p]; [self choose:g :!S.vidCpu act:^(int x) { S.vidCpu = !x; saveSettings(); [me tab:9]; }]; [g add:note(@"What draws the video's pictures. They are always encoded by the video chip: iPadOS has no other encoder for apps.") top:2];
}
- (void)compare {
    std::shared_ptr<Song> song = [_on song]; if (!song || _testing) return;
    _testing = YES; [_on pauseNow]; [self tab:9]; const SynthSettings s = S.forSynth(); const bool collapse = S.collapse; std::shared_ptr<FontList> f = Fonts::now; __weak PrefsPage *me = self;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        std::string t; try { t = compareSynth(song, s, f, collapse); } catch (const std::exception &) { t = "There is not enough memory to measure it."; }
        NSLog(@"SYNTH %s", t.c_str()); dispatch_async(dispatch_get_main_queue(), ^{ PrefsPage *y = me; if (!y) return; y->_testing = NO; y->_speeds = ns(t); if (y->_now == 9) [y tab:9]; });
    });
}
- (void)face:(UIView *)p {
    __weak PrefsPage *me = self; Group *g = [self group:@"Look" in:p]; [self pick:g :@"Light or dark theme:" :@[ @"Dark", @"Light" ] :S.lightTheme act:^(int x) { S.lightTheme = x == 1; me.theme = YES; }]; [g add:[[Check alloc] initWith:@"Liquid Glass" on:S.glass round:NO act:^(int x) { S.glass = x != 0; me.theme = YES; [Home.now restyle]; [me look]; [me tab:3]; }] top:4]; [g add:note(@"Glass bars, windows and buttons, with the notes falling behind them. Needs iPadOS 26 for the real one; before that it is blurred glass. The theme and the toolbar's glass change when Preferences is closed.") top:4];
    g = [self group:@"Frame rate" in:p]; const int most = [_on screenRate]; NSArray<NSString *> *n = @[ [NSString stringWithFormat:@"As the screen shows them (%d)", most], @"Limit", @"Unlimited" ];
    for (int i = 0; i < 3; i++) [g add:[[Check alloc] initWith:n[(NSUInteger)i] on:S.fpsMode == i round:YES act:^(int x) { S.fpsMode = i; [me tab:3]; }] top:0];
    if (S.fpsMode == Settings::LIMIT) [self slide:g :@"Frames a second" :10 :Settings::FPS_MOST :S.fpsLimit :@"" act:^(double x) { S.fpsLimit = (int)x; [me did:0]; }]; [g add:note(@"Past the screen's own rate, the extra pictures are drawn and counted (see Frame rate in Statistics), but the screen can't show them, and they use more battery.") top:2];
    g = [self group:@"Page file" in:p]; NSArray<NSString *> *f = @[ @"Automatic: for songs with more notes than fit in memory", @"Always: uses the least memory", @"Off: notes only in memory (songs that don't fit can't be opened)" ]; for (int i = 0; i < 3; i++) [g add:[[Check alloc] initWith:f[(NSUInteger)i] on:S.paging == i round:YES act:^(int x) { S.paging = i; Song::paging = i; [me tab:3]; }] top:0];
    const int64_t in = [_on paged]; [g add:note([@"The page file is storage used as extra memory, given back when the song is closed. A change counts from the next song opened." stringByAppendingString:in < 0 ? @"" : in > 0 ? ns(" The open song has " + sizeText(in) + " in it.") : @" The open song is in memory."]) top:2];
    g = [self group:@"Window" in:p]; [self sw:g :@"Keep the playback toolbar in full screen" :&S.keepToolbar]; g = [self group:@"Playback" in:p]; [g add:[self num:@"Skip buttons skip:" value:S.skipSecs :0.1 :600 unit:@"seconds" act:^(double x) { S.skipSecs = x; }] top:4]; [self sw:g :@"Start songs paused after loading" :&S.startPaused];
}
- (void)misc:(UIView *)p { __weak PrefsPage *me = self; Group *g = [self group:@"Colours (PFA and Synthesia views)" in:p]; Row *r = [Row new]; [r add:text(@"Background:") width:0]; [r add:[self swatch:S.view.background name:@"Background" act:^(int x) { S.view.background = x; [me did:0]; }] width:44]; [r add:text(@"Bar:") width:0]; [r add:[self swatch:S.view.bar name:@"Bar" act:^(int x) { S.view.bar = x; [me did:0]; }] width:44]; [g add:r top:4]; }
- (void)trail:(UIView *)p {
    TrailSettings &t = S.trail; __weak PrefsPage *me = self; NSString *deg = @"\u00B0"; Group *g = [self group:@"Views" in:p]; NSString *flat = S.view.falling ? @"Synthesia" : @"PFA"; NSArray<NSString *> *views = @[ [flat stringByAppendingString:@" view alone"], @"MIDITrail (3D view) alone", @"PFA and MIDITrail, side by side", @"PFA and MIDITrail, one above the other", @"MIDITrail in front of PFA", @"Synthesia and MIDITrail, side by side", @"Synthesia and MIDITrail, one above the other", @"MIDITrail in front of Synthesia" ]; const int now = !t.on ? 0 : Both::way(S) == Both::OFF ? 1 : 1 + Both::way(S) + (S.view.falling ? 3 : 0);
    for (int i = 0; i < 8; i++) [g add:[[Check alloc] initWith:views[(NSUInteger)i] on:now == i round:YES act:^(int x) { S.trail.on = i > 0; S.both = i > 1; if (i > 1) { S.view.falling = i > 4; S.two = i > 4 ? i - 4 : i - 1; } [me did:0]; [me tab:5]; }] top:0];
    if (Both::way(S) == Both::FRONT) [self slide:g :[flat stringByAppendingString:@" brightness"] :5 :100 :&t.pfaLight :@"%"];
    [g add:note(@"Videos show what is chosen here too. Two views at once are more work to draw than one.") top:2]; [self smooth:g deep:YES]; [g add:note(@"The keys shown, the track colours and the note speed are the same settings for both views.") top:4];
    g = [self group:@"Camera" in:p]; Flow *f = [Flow new]; f.gap = 6; for (int i = 0; i < 6; i++) [f add:[[Btn alloc] initWith:@(TrailSettings::PRESETS[i]) act:^{ S.trail.preset(i); [me did:0]; [me tab:5]; }] width:0]; [g add:f top:4]; [self sw:g :@"Vertical Notes" :&t.vertical];
    [self slide:g :@"FOV" :20 :150 :&t.fov :deg]; [self slide:g :@"Camera Tilt" :0 :90 :&t.angle :deg]; [self slide:g :@"Camera Turn" :-180 :180 :&t.turn :deg]; [self slide:g :@"Camera Spin" :-180 :180 :&t.spin :deg]; [self slide:g :@"Camera X" :-20 :15 :&t.offsetX :@""]; [self slide:g :@"Camera Y" :0 :10 :&t.offsetY :@""]; [self slide:g :@"Camera Z" :-20 :20 :&t.offsetZ :@""]; [self slide:g :@"Notes shown ahead" :0 :20 :&t.distance :@""]; [self slide:g :@"Notes shown behind" :0 :20 :&t.back :@""];
    g = [self group:@"Visuals" in:p]; [self sw:g :@"3D Notes" :&t.box]; [self sw:g :@"Light Shade (sides of 3D Notes)" :&t.lightShade]; [self sw:g :@"Same Width Notes" :&t.sameWidth]; [self sw:g :@"Keyboard Clips Notes" :&t.clip]; [self sw:g :@"On note hit: Change Size" :&t.changeSize]; [self sw:g :@"On note hit: Change Tint" :&t.changeTint];
    [self slide:g :@"Note Width Ratio" :0.5 :1 :&t.noteWidth :@""]; [self sw:g :@"Show Keyboard" :&S.view.keyboard]; [self sw:g :@"Tilt Keys" :&t.tilt]; [self sw:g :@"Strength from Note Velocity" :&t.velocity]; [self slide:g :@"Key Press Speed" :0 :1 :&t.down :@""]; [self slide:g :@"Key Unpress Speed" :0 :1 :&t.up :@""];
    g = [self group:@"Background picture" in:p]; const BOOL has = [NSFileManager.defaultManager fileExistsAtPath:photoFile()]; Flow *b = [Flow new]; b.gap = 6; __block __weak Btn *at; Btn *pick = [[Btn alloc] initWith:has ? @"Change picture..." : @"Choose picture..." act:^{ PrefsPage *x = me; if (x) [x->_on choosePhoto:at]; }]; at = pick; [b add:pick width:0];
    if (has) [b add:[[Btn alloc] initWith:@"Remove picture" act:^{ PrefsPage *x = me; [NSFileManager.defaultManager removeItemAtPath:photoFile() error:nil]; if (x) { [x->_on photo]; [x tab:5]; } }] width:0]; [g add:b top:4]; if (has) [self slide:g :@"Brightness" :5 :100 :&t.picLight :@"%"]; [g add:note(has ? @"Shown behind the notes of the 3D view." : @"Your own picture from Photos, behind the notes of the 3D view.") top:4];
    g = [self group:@"Aura" in:p]; [self sw:g :@"Note Aura Enabled" :&t.aura]; [self slide:g :@"Strength" :1 :3 :&t.auraStrength :@""]; [self slide:g :@"Radius" :1 :100 :&t.auraRadius :@""];
}
- (void)graphs:(UIView *)p {
    GraphSettings &s = S.graphs; __weak PrefsPage *me = self; Group *g = [self group:@"Graphs" in:p]; [self sw:g :@"Show the graphs" :&s.on];
    Row *all = [Row new]; for (int on = 1; on >= 0; on--) [all add:[[Btn alloc] initWith:on ? @"All of them" : @"None of them" act:^{ for (int k = 0; k < Graphs::SERIES; k++) S.graphs.show[k] = on && *Graphs::NAMES[k]; if (on) S.graphs.on = true; [me did:0]; [me tab:6]; }] width:0]; [g add:all top:4];
    NSMutableArray<NSString *> *places = [NSMutableArray new]; for (int i = 0; i < Graphs::SERIES; i++) [places addObject:i == 0 ? @"1st (top)" : i == 1 ? @"2nd" : i == 2 ? @"3rd" : [NSString stringWithFormat:@"%dth", i + 1]];
    for (int i = 0; i < Graphs::SERIES; i++) {
        if (!*Graphs::NAMES[i]) continue;
        if (i == 0 || i == Graphs::FPS) [g add:note(i == 0 ? @"Of the song:" : @"Of the playing (these are not in videos):") top:8];
        Row *r = [Row new]; [r add:[[Check alloc] initWith:@(Graphs::NAMES[i]) on:s.show[i] round:NO act:^(int x) { S.graphs.show[i] = x != 0; [me did:0]; [me tab:6]; }] width:-1]; [r add:[self swatch:s.color[i] name:[@(Graphs::NAMES[i]) stringByAppendingString:@" colour"] act:^(int x) { S.graphs.color[i] = x; [me did:0]; }] width:44]; [g add:r top:6]; if (!s.show[i]) continue;
        Flow *f = [Flow new]; [f add:[[Combo alloc] initWith:@"Drawn as" items:@[ @"Filled", @"A line" ] at:s.line[i] act:^(int x) { S.graphs.line[i] = x == 1; [me did:0]; }] width:104]; [f add:[[Combo alloc] initWith:@"Its text at" items:@[ @"The left", @"The right" ] at:s.right[i] act:^(int x) { S.graphs.right[i] = x == 1; [me did:0]; }] width:114];
        [f add:[[Combo alloc] initWith:@"Place" items:places at:s.place[i] act:^(int x) { int *a = S.graphs.place; for (int j = 0; j < Graphs::SERIES; j++) if (j != i && a[j] == x) a[j] = a[i]; a[i] = x; [me did:0]; [me tab:6]; }] width:114]; [g add:f top:2];
    }
    [g add:note(@"Where there are more than fit, they get lower and go beside each other.") top:6];
    [self pick:g :@"Corner:" :@[ @"Top right", @"Top left", @"Bottom right", @"Bottom left" ] :s.corner act:^(int x) { S.graphs.corner = x; [me did:0]; }]; [self pick:g :@"Bottom:" :@[ @"At zero", @"At the lowest value shown" ] :!s.zero act:^(int x) { S.graphs.zero = x == 0; [me did:0]; }]; NSString *px = @"pixels as at 1080p";
    [self num:g :@"Span:" :&s.spanMs :1 :600000 :@"ms" heard:0]; [self num:g :@"Width of a graph:" :&s.cx :60 :3840 :px heard:0]; [self num:g :@"Height of a graph:" :&s.cy :30 :2160 :px heard:0]; [self num:g :@"Font size:" :&s.fontPx :6 :200 :px heard:0]; [self num:g :@"Scale follows up in:" :&s.growMs :0 :10000 :@"ms (0: at once)" heard:0]; [self num:g :@"Scale follows down in:" :&s.shrinkMs :0 :10000 :@"ms (0: at once)" heard:0];
    [self sw:g :@"Vertical scale" :&s.scale]; Row *r = [Row new]; [r add:[[Check alloc] initWith:@"A line at the highest value shown" on:s.maxLine round:NO act:^(int x) { S.graphs.maxLine = x != 0; [me did:0]; }] width:-1]; [r add:[self swatch:s.maxColor name:@"Highest value line colour" act:^(int x) { S.graphs.maxColor = x; [me did:0]; }] width:44]; [g add:r top:2]; [g add:note(@"The background and text shadow are the statistics box's.") top:4];
}
- (void)changed { Fonts::save(); if (Fonts::edit == Fonts::active && (S.autoLoad || Fonts::edit == 0)) Fonts::reload(); else [self tab:7]; }
static NSString *listName(int i) { return i == 0 ? @"Shared list" : [NSString stringWithFormat:@"List %d", i + 1]; }
- (void)list:(UIView *)p {
    __weak PrefsPage *me = self; auto &l = Fonts::lines(); if (_picked >= (int)l.size()) _picked = -1; const int at = _picked; Group *g = [self group:listName(Fonts::edit) in:p]; NSMutableArray *names = [NSMutableArray new]; for (int i = 0; i < Fonts::LISTS; i++) [names addObject:listName(i)];
    [self pick:g :@"Select list to edit:" :names :Fonts::edit act:^(int x) { PrefsPage *y = me; if (!y) return; Fonts::edit = x; y->_picked = -1; [y tab:7]; }]; Flow *f = [Flow new]; f.gap = 6;
    [f add:[[Btn alloc] initWith:@"Add" act:^{ PrefsPage *x = me; if (x) [x->_on addFonts]; }] width:0]; [f add:[[Btn alloc] initWith:@"Play with this list" act:^{ Fonts::active = Fonts::edit; Fonts::save(); Fonts::reload(); }] width:0]; [f add:[[Btn alloc] initWith:@"(Re)Load list" act:^{ Fonts::reload(); }] width:0]; [f add:[[Btn alloc] initWith:@"Clear" act:^{ [me clear]; }] width:0]; [g add:f top:8];
    for (int i = 0; i < (int)l.size(); i++) {
        const FontLine &e = l[(size_t)i]; const std::string path = Fonts::path(e); std::string s = Fonts::shown(e); if (combine::isFile(path)) s += "  (" + sizeText(combine::fileSize(path)) + ")"; else s += "  - file not found"; if (!e.on) s += "  - off"; if (e.on && !e.error.empty()) s += "  - " + e.error;
        Btn *b = [[Btn alloc] initWith:ns(s) act:^{ PrefsPage *x = me; if (x) { x->_picked = x->_picked == i ? -1 : i; [x tab:7]; } }]; b.lit = i == at; [g add:b top:i ? 4 : 10];
    }
    if (l.empty()) [g add:note(@"This list is empty. Tap Add to choose .sf2 or .sf2v2 files.") top:10]; else [g add:note(@"Tap a SoundFont to change it. The last SoundFont overrides the ones above it.") top:8];
    bool any = false; for (auto &e : Fonts::now->entries) any = any || (e.enabled && e.bank); [g add:text([NSString stringWithFormat:@"Playing with: %@%@", listName(Fonts::active), Fonts::loading ? @"  -  loading..." : any ? @"" : @"  -  no SoundFont loaded, so nothing will sound"]) top:8]; if (at < 0) return;
    g = [self group:ns(Fonts::shown(l[(size_t)at])) in:p]; const FontLine q = l[(size_t)at]; __weak Group *in = g; auto one = [me, at](void (^a)(FontLine &)) { if (at < (int)Fonts::lines().size()) a(Fonts::lines()[(size_t)at]); [me changed]; };
    [in add:[[Check alloc] initWith:@"Enabled" on:q.on round:NO act:^(int x) { one(^(FontLine &e) { e.on = x != 0; }); }] top:0]; [in add:[[Check alloc] initWith:@"Use as XG drumset" on:q.xg round:NO act:^(int x) { one(^(FontLine &e) { e.xg = x != 0; }); }] top:0]; [in add:[[Check alloc] initWith:@"Preload to RAM" on:q.preload round:NO act:^(int x) { one(^(FontLine &e) { e.preload = x != 0; }); }] top:0];
    struct V { NSString *name; int FontLine::*v; int lo, hi; }; static const V vs[] = { { @"Source bank (-1 = all)", &FontLine::sb, -1, 128 }, { @"Source preset (-1 = all)", &FontLine::sp, -1, 127 }, { @"Destination bank", &FontLine::db, 0, 128 }, { @"Destination preset (-1 = all)", &FontLine::dp, -1, 127 }, { @"Destination bank LSB", &FontLine::lsb, 0, 127 } };
    for (const V &x : vs) { int FontLine::*v = x.v; const int had = q.*v; [in add:[self num:x.name value:had :x.lo :x.hi unit:@"" act:^(double y) { if ((int)y != had) one(^(FontLine &e) { e.*v = (int)y; }); }] top:4]; }
    Row *r = [Row new]; auto move = [r, at, me](NSString *t, int d) { const int k = at, j = at + d; __weak PrefsPage *y = me; Btn *b = [[Btn alloc] initWith:t act:^{ PrefsPage *x = y; if (!x || j < 0 || j >= (int)Fonts::lines().size()) return; std::swap(Fonts::lines()[(size_t)k], Fonts::lines()[(size_t)j]); x->_picked = j; [x changed]; }]; b.enabled = at + d >= 0 && at + d < (int)Fonts::lines().size(); [r add:b width:-1]; }; move(@"Up", -1); move(@"Down", 1);
    [r add:[[Btn alloc] initWith:@"Remove" act:^{ [me remove:at]; }] width:-1]; [g add:r top:8];
}
- (void)sure:(NSString *)title :(NSString *)message :(NSString *)what act:(Act)a {
    UIAlertController *c = [UIAlertController alertControllerWithTitle:title message:message preferredStyle:UIAlertControllerStyleAlert]; [c addAction:[UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]]; [c addAction:[UIAlertAction actionWithTitle:what style:UIAlertActionStyleDestructive handler:^(UIAlertAction *x) { a(); }]]; [front() presentViewController:c animated:YES completion:nil];
}
- (void)clear { const int list = Fonts::edit; [self sure:@"Clear this list?" :@"MIDI Suite's copies of files that are in no other list are deleted. The files you added them from are kept." :@"Clear" act:^{ const std::vector<FontLine> gone = Fonts::lists[list]; Fonts::lists[list].clear(); for (auto &f : gone) Fonts::drop(f); self->_picked = -1; [self changed]; }]; }
- (void)remove:(int)at {
    if (at >= (int)Fonts::lines().size()) return;
    const FontLine f = Fonts::lines()[(size_t)at]; const int list = Fonts::edit; [self sure:[NSString stringWithFormat:@"Remove %@?", ns(Fonts::shown(f))] :Fonts::own(f) ? @"It comes back when the app starts with all lists empty." : @"MIDI Suite's copy of it is deleted, unless another list has it too. The file you added it from is kept." :@"Remove" act:^{ auto &l = Fonts::lists[list]; if (at < (int)l.size() && l[(size_t)at].name == f.name) { l.erase(l.begin() + at); Fonts::drop(f); self->_picked = -1; [self changed]; } }];
}
- (void)synth:(UIView *)p {
    SynthSettings &s = S.synth; __weak PrefsPage *me = self; Group *g = [self group:@"Audio engine settings" in:p]; [self num:g :@"Voice limit (1 to 100,000 voices)" :&s.voices :1 :100000 :@"" heard:1]; [self num:g :@"Maximum rendering time in Live mode (Percentage, set to 0% to disable it)" :&s.maxCpu :0 :100 :@"" heard:1];
    static const int hz[] = { 96000, 48000, 44100, 32000, 22050 }; int at = 1; NSMutableArray *hs = [NSMutableArray new]; for (int i = 0; i < 5; i++) { [hs addObject:[NSString stringWithFormat:@"%d", hz[i]]]; if (hz[i] == s.rate) at = i; } [self pick:g :@"Output sample rate (in Hertz)" :hs :at act:^(int x) { S.synth.rate = hz[x]; [me did:2]; }];
    [g add:[[Check alloc] initWith:@"Enable sinc interpolation (Improves audio quality, but increases rendering time)" on:S.sinc round:NO act:^(int x) { S.sinc = x != 0; [me did:1]; [me tab:8]; }] top:6]; if (S.sinc) [self pick:g :@"Conversion quality:" :@[ @"8 point sinc", @"16 point sinc", @"32 point sinc", @"64 point sinc" ] :S.sincPoints == 64 ? 3 : S.sincPoints == 32 ? 2 : S.sincPoints == 16 ? 1 : 0 act:^(int x) { S.sincPoints = 8 << x; [me did:1]; }];
    [self sw:g :@"Enable reverb and chorus (Disabling this can reduce rendering time)" :&s.effects heard:1]; [self slide:g :@"Reverb" :0 :300 :s.reverb * 100 :@"%" act:^(double x) { S.synth.reverb = x / 100; [me did:1]; }]; [self slide:g :@"Chorus" :0 :300 :s.chorus * 100 :@"%" act:^(double x) { S.synth.chorus = x / 100; [me did:1]; }]; [g add:note(@"100% plays them as the song asks (many songs ask for no chorus at all). Above 100% they are added to every note.") top:2];
    [self sw:g :@"Disable stereophonic rendering" :&s.mono heard:1]; [self sw:g :@"Disable fade-out when killing an old note (could cause clicks)" :&s.noFade heard:1]; [self sw:g :@"Always ramp-in the start of a sample in a SoundFont (Disabling it could cause audio clicks)" :&s.rampIn heard:1]; [self sw:g :@"Use linear attack phase in SoundFont modulation envelopes" :&s.linAttMod heard:1]; [self sw:g :@"Use linear decay and release phases in volume envelopes" :&s.linDecVol heard:1];
    [self sw:g :@"Do not limit SF2 generator values to emulate Creative/SoundBlaster hardware" :&s.noGenLimits heard:1]; [self slide:g :@"Volume" :0 :500 :S.knob * 100 :@"%" act:^(double x) { S.knob = x / 100; [me did:1]; }];
    g = [self group:@"Synthesizer settings" in:p]; [self sw:g :@"Only release the oldest instance of a note upon note-off event (Could increase rendering time)" :&s.oldestOff heard:1]; [g add:[[Check alloc] initWith:@"Preload SoundFonts to RAM" on:S.preload round:NO act:^(int x) { S.preload = x != 0; if (x) Fonts::reload(); saveSettings(); }] top:0]; [self sw:g :@"Reload SoundFont list automatically after an edit (The Shared list always is)" :&S.autoLoad heard:1]; [self num:g :@"Rendering threads (each plays a share of the keys)" :&s.threads :1 :8 :@"" heard:2];
    [self num:g :@"Transpose (keys)" :&s.transpose :-127 :127 :@"" heard:1]; [g add:[self num:@"Concert pitch A4 (Hz)" value:440 * std::pow(2, s.cents / 1200) :220 :880 unit:@"" act:^(double x) { S.synth.cents = 1200 * std::log(x / 440) / std::log(2.0); [me did:1]; }] top:6];
    [self num:g :@"Notes per second for each rendering thread, the quietest left out first, so art notes don't slow the sound (0: no limit; not used where Preferences > Audio leaves nothing out)" :&s.nps :0 :1000000 :@"" heard:1];
    [self sw:g :@"Limit key range to 88 keys (Excluding drums channel)" :&s.limit88 heard:1]; [self sw:g :@"Ignore system reset events when the system mode is unchanged" :&s.keepMode heard:1]; [self sw:g :@"Ignore notes in between two velocity values" :&s.ignoreNotes heard:1]; [self num:g :@"Lowest (0-127):" :&s.ignoreLo :0 :127 :@"" heard:1]; [self num:g :@"Highest (0-127):" :&s.ignoreHi :0 :127 :@"" heard:1];
    [self sw:g :@"Override length of note events" :&s.overrideLength heard:1]; [g add:[self num:@"Length (s):" value:s.length :0.01 :60 unit:@"" act:^(double x) { S.synth.length = x; [me did:1]; }] top:0]; [self sw:g :@"Add delay to noteoff events" :&s.delayOff heard:1]; [g add:[self num:@"Length (s):" value:s.offDelay :0.01 :60 unit:@"" act:^(double x) { S.synth.offDelay = x; [me did:1]; }] top:0];
    g = [self group:@"Debug and legacy settings" in:p]; [self sw:g :@"Ignore all MIDI events" :&s.ignoreAll heard:1]; [self sw:g :@"Set all the NoteON events to full velocity" :&s.fullVelocity heard:1]; [g add:[[Btn alloc] initWith:@"Test the synthesizer" act:^{ PrefsPage *x = me; if (x) [x->_on test]; }] top:8];
}
@end
