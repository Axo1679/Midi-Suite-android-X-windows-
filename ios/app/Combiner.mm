// Soundfont Combiner's window: its three pages, and the six of SF2v2. What it reads can be anywhere in Files; what it makes goes to
// Files > On My iPad > MIDI Suite > Combiner.
#import "Fonts.h"
#import "Home.h"
#include "../core/Combine.h"
using combine::Upscale;

typedef std::function<std::string(const combine::Log &)> Job;
struct Item { std::string path; int level = 100; bool open = false; };
enum Want { FILES, BITS, WAVS, CONVERT, EXPORT, SCALE, EQ, FASTER, WANTS };
static NSString *const SUB[] = { @"Convert SF2 to SF2v2", @"Create new SF2v2", @"SF2v2 to SF2", @"Upscale an SF2v2", @"EQ", @"Make faster" }; static const int IO_OF[] = { CONVERT, WAVS, EXPORT, SCALE, EQ, FASTER };
static std::string trimmed(const std::string &s) { size_t a = 0, b = s.size(); while (a < b && (u8)s[a] <= ' ') a++; while (b > a && (u8)s[b - 1] <= ' ') b--; return s.substr(a, b - a); }
static std::string ending(const std::string &p) { return lower(combine::ext(p)); }
static NSString *documents(void) { return NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject; }
static NSString *folderIn(NSString *name) { NSString *f = [documents() stringByAppendingPathComponent:name]; [NSFileManager.defaultManager createDirectoryAtPath:f withIntermediateDirectories:YES attributes:nil error:nil]; return f; }
static std::string levelText(int v) { return v <= 0 ? "Muted" : std::to_string(v) + "%  (" + (v == 100 ? "0.0" : combine::number(20 * std::log10(v / 100.0), 1, 1, true)) + " dB)"; }
static std::string gainText(int v) { return v == 24 ? "0" : combine::number(v / 2.0 - 12, 0, 1, true); }
static std::string keyText(int k) { static const char *const N[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return std::to_string(k) + "  (" + N[k % 12] + std::to_string(k / 12 - 1) + ")"; }

@interface CombinerPage () <UIDocumentPickerDelegate>
@end
@implementation CombinerPage {
    UIScrollView *_scroll; Column *_page; Flow *_tabs; int _now, _sub; BOOL _busy; NSMutableArray<NSURL *> *_open; int _want; bool _folder; NSString *_log[3]; UITextView *_logs; std::vector<std::string> _made[3];
    std::vector<Item> _files; bool _sfz, _renumber; int _split; std::string _name, _out[WANTS];      // (_out: the names typed)
    std::string _in[WANTS], _info[WANTS]; bool _deep, _dither; int _bits; bool _upOpen, _dc, _norm; int _factor, _air, _depth[WANTS]; std::vector<combine::Wav> _wavs; std::string _bank; int _map; int _gain[10], _low, _high, _preset; double _db; bool _pre, _also, _small;
}
- (instancetype)initWithFrame:(CGRect)f {
    if ((self = [super initWithFrame:f])) {
        _open = [NSMutableArray new]; for (int i = 0; i < 3; i++) _log[i] = @""; _sfz = _deep = _dither = _upOpen = _norm = _also = _small = false; _renumber = _dc = _pre = true; _split = _air = _map = _low = _high = _preset = 0; _db = 0; _bits = 2; _factor = 2; _name = "Combined Bank"; _bank = "My SF2v2 bank";
        for (int &g : _gain) g = 24; for (int &d : _depth) d = 0; _depth[WAVS] = 1; _depth[SCALE] = _depth[EQ] = 4; _scroll = [UIScrollView new]; _scroll.keyboardDismissMode = UIScrollViewKeyboardDismissModeInteractive; _scroll.alwaysBounceVertical = YES; [self addSubview:_scroll];
        [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(keyboard:) name:UIKeyboardWillChangeFrameNotification object:nil];
    }
    return self;
}
- (void)dealloc { [NSNotificationCenter.defaultCenter removeObserver:self]; for (NSURL *u in _open) [u stopAccessingSecurityScopedResource]; }
- (void)keyboard:(NSNotification *)n { const CGRect k = [self convertRect:[n.userInfo[UIKeyboardFrameEndUserInfoKey] CGRectValue] fromView:nil]; const CGFloat over = MAX(0, CGRectGetMaxY(_scroll.frame) - k.origin.y); _scroll.contentInset = _scroll.scrollIndicatorInsets = UIEdgeInsetsMake(0, 0, CGRectIsEmpty(k) ? 0 : over, 0); }
- (void)layoutSubviews {
    [super layoutSubviews]; const CGFloat w = self.bounds.size.width, in = w - 20; const CGFloat h = [_tabs sizeThatFits:CGSizeMake(in, 1000)].height; _tabs.frame = CGRectMake(10, 8, in, h); const CGFloat y = h + 16;
    _scroll.frame = CGRectMake(0, y, w, MAX(0, self.bounds.size.height - y)); const CGFloat p = MIN(in, 860), ph = [_page sizeThatFits:CGSizeMake(p, 1e6)].height; _page.frame = CGRectMake((w - p) / 2, 0, p, ph); _scroll.contentSize = CGSizeMake(w, ph + underBar());
}
- (void)page:(int)n { _now = MIN(2, n); if (n >= 3) _sub = MIN(5, n - 3); [self build]; _scroll.contentOffset = CGPointZero; }
- (int)wanted { return _now == 0 ? FILES : _now == 1 ? BITS : IO_OF[_sub]; }

// ------------------------------------------------------------------ parts of the pages

- (void)build {
    const CGPoint at = _scroll.contentOffset; [self endEditing:YES]; self.backgroundColor = look().bg; __weak CombinerPage *me = self; [_tabs removeFromSuperview]; [_page removeFromSuperview]; _tabs = [Flow new]; _tabs.gap = 6; NSArray<NSString *> *names = @[ @"Combine", @"Change bit depth", @"SF2v2" ];
    for (int i = 0; i < 3; i++) { Btn *b = [[Btn alloc] initWith:names[(NSUInteger)i] act:^{ [me page:i]; }]; b.strong = i == _now; [_tabs add:b width:0]; } [self addSubview:_tabs];
    _page = [Column new]; _page.pad = UIEdgeInsetsMake(6, 0, 30, 0); if (_now == 0) [self combine:_page]; else if (_now == 1) [self depths:_page]; else [self format2:_page]; [self ending:_page];
    [_scroll addSubview:_page]; [self setNeedsLayout]; [self layoutIfNeeded]; _scroll.contentOffset = CGPointMake(0, MAX(0, MIN(at.y, _scroll.contentSize.height - _scroll.bounds.size.height)));
}
- (void)head:(Column *)p :(NSString *)title :(NSString *)sub { UILabel *t = text(title); t.font = [UIFont boldSystemFontOfSize:22]; [p add:t top:0]; UILabel *s = text(sub); s.textColor = look().dim; [p add:s top:4]; }
- (void)field:(Column *)p :(NSString *)s :(UIView *)v { Row *r = [Row new]; [r add:text(s) width:110]; [r add:v width:-1]; [p add:r top:10]; }
- (void)box:(Column *)p :(NSString *)s :(bool *)v { [self box:p :s :v again:NO]; }
- (void)box:(Column *)p :(NSString *)s :(bool *)v again:(BOOL)again { __weak CombinerPage *me = self; [p add:[[Check alloc] initWith:s on:*v round:NO act:^(int x) { CombinerPage *y = me; if (!y) return; *v = x != 0; if (again) [y build]; }] top:4]; }
- (void)pick:(Column *)p :(NSString *)s :(NSArray<NSString *> *)items :(int *)v again:(BOOL)again { __weak CombinerPage *me = self; [self field:p :s :[[Combo alloc] initWith:s items:items at:*v act:^(int x) { CombinerPage *y = me; if (!y) return; *v = x; if (again) [y build]; }]]; }
- (void)name:(Column *)p :(int)w :(NSString *)s :(NSString *)end { __weak CombinerPage *me = self; [self field:p :s :[[Edit alloc] initWith:ns(_out[w]) hint:[NSString stringWithFormat:@"A name for the new .%@", end] act:^(NSString *t) { CombinerPage *y = me; if (y) y->_out[w] = t.UTF8String; }]]; }
- (void)go:(Column *)p :(NSString *)s act:(void (^)(CombinerPage *))a { __weak CombinerPage *me = self; Btn *b = [[Btn alloc] initWith:s act:^{ CombinerPage *y = me; if (!y || y->_busy) return; [y endEditing:YES]; a(y); }]; b.strong = YES; b.enabled = !_busy; [p add:b top:16]; }
- (Btn *)small:(NSString *)s act:(void (^)(CombinerPage *))a { __weak CombinerPage *me = self; Btn *b = [[Btn alloc] initWith:s act:^{ CombinerPage *y = me; if (y && !y->_busy) a(y); }]; b.enabled = !_busy; return b; }
/// Under every page: what was made, and the messages.
- (void)ending:(Column *)p {
    if (_busy) { UIActivityIndicatorView *y = [[UIActivityIndicatorView alloc] initWithActivityIndicatorStyle:UIActivityIndicatorViewStyleWhite]; [y startAnimating]; [p add:y top:12]; }
    else if (!_made[_now].empty()) {
        const int n = _now; Flow *f = [Flow new]; bool bank = false; for (auto &x : _made[n]) bank = bank || ending(x) == ".sf2" || ending(x) == ".sf2v2";
        [f add:[self small:@"Share or save elsewhere..." act:^(CombinerPage *y) { [y share]; }] width:0]; if (bank) [f add:[self small:@"Add to OmniMIDI" act:^(CombinerPage *y) { [y toList]; }] width:0]; [p add:f top:12]; [p add:note(@"It is in Files > On My iPad > MIDI Suite > Combiner.") top:6];
    }
    _logs = [UITextView new]; _logs.editable = NO; _logs.text = _log[_now]; _logs.font = [UIFont systemFontOfSize:13]; _logs.textColor = look().text; _logs.backgroundColor = rgb(0x1A1A1A); _logs.layer.borderColor = look().line.CGColor; _logs.layer.borderWidth = 1; _logs.accessibilityLabel = @"Messages"; [p add:[[Pane alloc] initWith:_logs height:150] top:12]; [self toEnd];
}
- (void)toEnd { if (_logs.text.length) [_logs scrollRangeToVisible:NSMakeRange(_logs.text.length - 1, 1)]; }
- (void)line:(NSString *)s { [self line:s on:_now]; }
- (void)line:(NSString *)s on:(int)n { _log[n] = _log[n].length ? [_log[n] stringByAppendingFormat:@"\n%@", s] : s; if (_log[n].length > 60000) _log[n] = [_log[n] substringFromIndex:_log[n].length - 40000]; if (n == _now) { _logs.text = _log[n]; [self toEnd]; } }

// ------------------------------------------------------------------ work

/// Work off the main thread, its messages to the log; one job at a time. dir: where it writes, looked at before and after.
- (void)run:(NSString *)start :(Job)j {
    const int n = _now; _busy = YES; _made[n].clear(); [self line:@"--------------------------------"]; if (start) [self line:start]; [self build]; UIApplication.sharedApplication.idleTimerDisabled = YES; const UIBackgroundTaskIdentifier b = [UIApplication.sharedApplication beginBackgroundTaskWithExpirationHandler:nil]; NSString *dir = folderIn(@"Combiner");
    NSSet *had = [NSSet setWithArray:[NSFileManager.defaultManager contentsOfDirectoryAtPath:dir error:nil] ?: @[]];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        std::string r; bool ok = false; try { r = j([self, n](const std::string &s) { NSString *t = ns(s); dispatch_async(dispatch_get_main_queue(), ^{ [self line:t on:n]; }); }); ok = true; } catch (const std::bad_alloc &) { r = "ERROR: Not enough memory on this device for this job."; } catch (const Fail &e) { r = std::string("ERROR: ") + e.what(); } catch (const std::exception &e) { r = std::string("ERROR: the file is damaged (") + e.what() + ")."; }
        dispatch_async(dispatch_get_main_queue(), ^{
            [self line:ns(r) on:n]; self->_busy = NO; UIApplication.sharedApplication.idleTimerDisabled = NO; if (ok) for (NSString *f in [NSFileManager.defaultManager contentsOfDirectoryAtPath:dir error:nil]) if (![had containsObject:f]) self->_made[n].push_back([dir stringByAppendingPathComponent:f].fileSystemRepresentation);
            if (!self.hidden) [self build]; [UIApplication.sharedApplication endBackgroundTask:b];
        });
    });
}
/// Where to write what is called name; never over a file that is there.
- (std::string)place:(const std::string &)name ext:(const std::string &)e {
    std::string n = trimmed(name); for (char &c : n) if (c == '/' || c == ':') c = '-'; if (n.empty() || n == e) { [self line:@"Type a name for the new file first."]; return ""; }
    if (lower(n).size() < e.size() || lower(n).compare(n.size() - e.size(), e.size(), e) != 0) n += e; const std::string dir = std::string(folderIn(@"Combiner").fileSystemRepresentation) + "/"; std::string p = dir + n;
    for (int i = 2; combine::isFile(p); i++) p = dir + combine::stem(n) + " " + std::to_string(i) + e;
    return p;
}
- (void)share { NSMutableArray *a = [NSMutableArray new]; for (auto &p : _made[_now]) [a addObject:[NSURL fileURLWithPath:@(p.c_str())]]; UIActivityViewController *c = [[UIActivityViewController alloc] initWithActivityItems:a applicationActivities:nil]; c.popoverPresentationController.sourceView = self; c.popoverPresentationController.sourceRect = CGRectMake(self.bounds.size.width / 2, self.bounds.size.height / 2, 1, 1); [front() presentViewController:c animated:YES completion:nil]; }
- (void)toList {
    const int was = Fonts::edit; Fonts::edit = Fonts::active; NSMutableString *bad = [NSMutableString new]; int n = 0; for (auto &p : _made[_now]) if (ending(p) == ".sf2" || ending(p) == ".sf2v2") { NSString *e = Fonts::import([NSURL fileURLWithPath:@(p.c_str())], true); if (e) [bad appendFormat:@"%@\n", e]; else n++; }
    dispatch_async(dispatch_get_main_queue(), ^{ Fonts::edit = was; if (n) Fonts::reload(); if (bad.length) tell(@"Not added", bad); else tell(@"Added", @"It is the last in the list that plays, so it overrides the ones above it. See OmniMIDI > Lists editor."); });
}

// ------------------------------------------------------------------ files to work on

- (void)browse:(int)w { [self browse:w folder:false]; }
- (void)browse:(int)w folder:(bool)folder {
    _want = w; _folder = folder; UIDocumentPickerViewController *p = [[UIDocumentPickerViewController alloc] initWithDocumentTypes:@[ folder ? @"public.folder" : @"public.data" ] inMode:UIDocumentPickerModeOpen]; p.delegate = self; if (@available(iOS 11.0, *)) p.allowsMultipleSelection = !folder && (w == FILES || w == WAVS); [front() presentViewController:p animated:YES completion:nil];
}
- (void)documentPicker:(UIDocumentPickerViewController *)c didPickDocumentsAtURLs:(NSArray<NSURL *> *)u { [self got:u]; }
- (void)documentPicker:(UIDocumentPickerViewController *)c didPickDocumentAtURL:(NSURL *)u { if (@available(iOS 11.0, *)) return; [self got:@[ u ]]; }
/// They stay open until this page goes; one in iCloud is fetched first.
- (void)got:(NSArray<NSURL *> *)all {
    const int w = _want; const bool folder = _folder; if (!all.count) return; _busy = YES; [self line:folder ? @"Copying the folder into MIDI Suite..." : @"Reading..."]; [self build];
    for (NSURL *u in all) if ([u startAccessingSecurityScopedResource]) [_open addObject:u];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        __block NSString *why = nil; __block std::vector<std::string> got;
        for (NSURL *u in all) {
            NSError *e = nil; [[[NSFileCoordinator alloc] initWithFilePresenter:nil] coordinateReadingItemAtURL:u options:NSFileCoordinatorReadingWithoutChanges error:&e byAccessor:^(NSURL *f) {
                if (!folder) { got.push_back(u.fileSystemRepresentation); return; }
                NSFileManager *m = NSFileManager.defaultManager; NSString *dir = folderIn(@"SFZ"), *name = f.lastPathComponent, *to = [dir stringByAppendingPathComponent:name]; for (int i = 2; [m fileExistsAtPath:to]; i++) to = [dir stringByAppendingPathComponent:[NSString stringWithFormat:@"%@ %d", name, i]];
                NSError *bad = nil; if ([m copyItemAtURL:f toURL:[NSURL fileURLWithPath:to] error:&bad]) got = [CombinerPage sfzIn:to]; else why = bad.localizedDescription;
            }];
            if (e) why = e.localizedDescription;
        }
        dispatch_async(dispatch_get_main_queue(), ^{
            self->_busy = NO; if (why) [self line:why]; if (folder && !why && got.empty()) [self line:@"There is no .sfz file in that folder."];
            if (folder && got.size() > 1 && w == BITS) [self which:got want:w]; else if (!got.empty()) [self files:got want:w]; [self build];
        });
    });
}
+ (std::vector<std::string>)sfzIn:(NSString *)dir { std::vector<std::string> o; for (NSString *f in [NSFileManager.defaultManager enumeratorAtPath:dir]) if ([f.pathExtension.lowercaseString isEqualToString:@"sfz"]) o.push_back([dir stringByAppendingPathComponent:f].fileSystemRepresentation); std::sort(o.begin(), o.end()); return o; }
- (void)which:(std::vector<std::string>)l want:(int)w { NSMutableArray *a = [NSMutableArray new]; const size_t skip = strlen(documents().fileSystemRepresentation) + 1; for (auto &p : l) [a addObject:ns(p.size() > skip ? p.substr(skip) : p)]; choose(_tabs, @"Which SFZ?", a, ^(int i) { if (i >= 0) [self files:{ l[(size_t)i] } want:w]; }); }
/// An SFZ names its samples by their place beside it, so it is used with its folder, inside MIDI Suite's own.
- (void)sfz:(int)w {
    NSMutableArray<NSString *> *a = [NSMutableArray arrayWithObject:@"One already in MIDI Suite's folder..."]; if (@available(iOS 13.0, *)) [a addObject:@"Copy in a folder with an SFZ and its samples..."]; __weak CombinerPage *me = self;
    choose(_tabs, @"An SFZ needs the folder with its samples. You can also put it in Files > On My iPad > MIDI Suite.", a, ^(int i) { CombinerPage *y = me; if (!y || i < 0) return; if (i == 1) { [y browse:w folder:true]; return; } const auto l = [CombinerPage sfzIn:documents()]; if (l.empty()) tell(@"No SFZ there", @"There is no .sfz file in MIDI Suite's folder yet."); else dispatch_async(dispatch_get_main_queue(), ^{ [y which:l want:w]; }); });
}
- (void)files:(std::vector<std::string>)l want:(int)w {
    if (w == FILES) {
        const std::string want = _sfz ? ".sfz" : ".sf2"; const bool none = _files.empty();
        for (auto &p : l) { if (ending(p) != want) { [self line:ns("Skipped " + baseName(p) + ": not an " + want + " file.")]; continue; } bool had = false; for (auto &i : _files) had = had || i.path == p; if (had) continue; if (_files.size() >= 10) { [self line:@"Only 10 files are allowed - skipped the rest."]; break; } Item i; i.path = p; _files.push_back(i); }
        if (none && !_files.empty() && _out[FILES].empty()) _out[FILES] = "Combined"; [self build]; return;
    }
    if (w == WAVS) {
        for (auto &p : l) { bool had = false; for (auto &x : _wavs) had = had || x.path == p; if (had) continue; try { _wavs.push_back(combine::probe(p)); } catch (const std::exception &e) { [self line:ns("Skipped " + baseName(p) + ": " + e.what())]; } }
        if (!_wavs.empty() && _out[WAVS].empty()) _out[WAVS] = "NewBank"; [self build]; return;
    }
    static const char *const END[] = { "", "", "", ".sf2", ".sf2v2", ".sf2v2", ".sf2v2", ".sf2v2" }, *const TAIL[] = { "", "", "", "", "_export", "_upscaled", "_eq", "_fast" }; const std::string p = l[0], e = ending(p), name = combine::stem(p);
    if (w == BITS ? e != ".sf2" && e != ".sfz" : e != END[w]) { [self line:ns("That is not an " + std::string(w == BITS ? ".sf2 or .sfz" : END[w]) + " file.")]; return; }
    _busy = YES; _in[w] = p; _info[w] = "Reading..."; if (w != BITS) _out[w] = name + TAIL[w]; [self build];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        std::string s; bool deep = false, ok = true; try { s = e == ".sfz" ? combine::inspectSfz(p) : e == ".sf2" ? combine::inspectSf2(p, &deep) : combine::describeV2(p, &deep); } catch (const std::bad_alloc &) { s = "Couldn't read that file: not enough memory"; ok = false; } catch (const std::exception &x) { s = std::string("Couldn't read that file: ") + x.what(); ok = false; }
        dispatch_async(dispatch_get_main_queue(), ^{
            self->_busy = NO; self->_info[w] = s; if (!ok) self->_in[w].clear(); else if (w == BITS) { self->_deep = deep; self->_bits = e == ".sfz" ? 1 : deep ? 0 : 2; self->_out[BITS].clear(); [self suggest]; } else if (w == EXPORT) self->_depth[EXPORT] = deep; if (!self.hidden) [self build];
        });
    });
}

// ------------------------------------------------------------------ Combine

- (void)combine:(Column *)p {
    __weak CombinerPage *me = self; [self head:p :@"Soundfont Combiner" :@"Merge up to 10 SF2 or SFZ files into one."]; [self field:p :@"Kind of file:" :[[Combo alloc] initWith:@"Kind of file" items:@[ @"SoundFont (.sf2)", @"SFZ (.sfz)" ] at:_sfz act:^(int x) { CombinerPage *y = me; if (!y || (x == 1) == y->_sfz || y->_busy) return; y->_sfz = x == 1; y->_files.clear(); y->_out[FILES].clear(); [y line:[NSString stringWithFormat:@"Mode: %@. File list cleared.", x ? @"SFZ" : @"SF2"]]; [y build]; }]];
    Flow *f = [Flow new]; Btn *add = [self small:@"Add files..." act:^(CombinerPage *y) { if (y->_sfz) [y sfz:FILES]; else [y browse:FILES]; }]; add.enabled = !_busy && _files.size() < 10; [f add:add width:0]; Btn *clear = [self small:@"Clear" act:^(CombinerPage *y) { y->_files.clear(); [y build]; }]; clear.enabled = !_busy && !_files.empty(); [f add:clear width:0]; UILabel *c = text([NSString stringWithFormat:@"%zu / 10 files", _files.size()]); c.textColor = look().dim; [f add:c width:0]; [p add:f top:10];
    for (int i = 0; i < (int)_files.size(); i++) {
        const Item &q = _files[(size_t)i]; Column *b = [Column new]; b.pad = UIEdgeInsetsMake(8, 10, 8, 10); b.layer.borderWidth = 1; b.layer.borderColor = look().line.CGColor; UILabel *t = text(ns(std::to_string(i + 1) + ".  " + baseName(q.path))); t.font = [UIFont boldSystemFontOfSize:15]; [b add:t top:0]; [b add:note(ns(combine::size(combine::fileSize(q.path)))) top:2]; UILabel *lv = text(ns("Level: " + levelText(q.level))); [b add:lv top:2];
        Flow *r = [Flow new]; r.gap = 6; [r add:[self small:@"Level" act:^(CombinerPage *y) { y->_files[(size_t)i].open = !y->_files[(size_t)i].open; [y build]; }] width:0]; Btn *up = [self small:@"Up" act:^(CombinerPage *y) { std::swap(y->_files[(size_t)i], y->_files[(size_t)i - 1]); [y build]; }]; up.enabled = !_busy && i > 0; [r add:up width:0];
        Btn *down = [self small:@"Down" act:^(CombinerPage *y) { std::swap(y->_files[(size_t)i], y->_files[(size_t)i + 1]); [y build]; }]; down.enabled = !_busy && i + 1 < (int)_files.size(); [r add:down width:0]; [r add:[self small:@"Remove" act:^(CombinerPage *y) { y->_files.erase(y->_files.begin() + i); [y build]; }] width:0]; [b add:r top:6];
        if (q.open) { Row *l = [Row new]; Bar *s = [[Bar alloc] initWith:200 value:q.level name:@"Level" changed:^(int v) { CombinerPage *y = me; if (y && i < (int)y->_files.size()) { y->_files[(size_t)i].level = v; lv.text = ns("Level: " + levelText(v)); } }]; s.enabled = !_busy; [l add:s width:-1]; [l add:[self small:@"Reset" act:^(CombinerPage *y) { y->_files[(size_t)i].level = 100; [y build]; }] width:70]; [b add:l top:4]; }
        [p add:b top:8];
    }
    [p add:note(_sfz ? @"Tap Level on a file to set its level. 100% = as recorded; above 100% boosts up to +6 dB, below 100% turns it down." : @"Tap Level on a file to set its level. 100% = as recorded. SF2 can only turn volume down, so to make a file stand out the app lowers the other files relative to the loudest one.") top:8];
    if (!_sfz) {
        [self field:p :@"Bank name:" :[[Edit alloc] initWith:ns(_name) hint:@"" act:^(NSString *t) { CombinerPage *y = me; if (y) y->_name = t.UTF8String; }]]; [self pick:p :@"Big banks:" :@[ @"Auto-split into numbered parts at 4 GB (SF2 maximum)", @"Auto-split into numbered parts at 2 GB (best compatibility)", @"Never split (error if it won't fit in one file)" ] :&_split again:NO];
        [self box:p :@"Renumber presets that clash (e.g. several files all using bank 0 / program 0)" :&_renumber];
    }
    [self name:p :FILES :@"Output file:" :_sfz ? @"sfz" : @"sf2"];
    [self go:p :@"Combine files" act:^(CombinerPage *y) {
        if (y->_files.size() < 2) { [y line:@"Add at least 2 files."]; return; }
        const std::string out = [y place:y->_out[FILES] ext:y->_sfz ? ".sfz" : ".sf2"]; if (out.empty()) return;
        std::vector<std::string> in; std::vector<int> levels; for (auto &i : y->_files) { in.push_back(i.path); levels.push_back(i.level); } const bool sfz = y->_sfz, re = y->_renumber; const std::string nm = trimmed(y->_name); static const int64_t MOST[] = { 4000000000LL, 2000000000LL, 0 }; const int64_t most = MOST[y->_split];
        [y run:nil :[=](const combine::Log &l) { return sfz ? combine::mergeSfz(in, out, levels, l) : combine::mergeSf2(in, out, nm, re, most, levels, l); }];
    }];
}

// ------------------------------------------------------------------ Change bit depth

static const int SF2_BITS[] = { 16, 12, 8, 6, 4 }, SFZ_BITS[] = { 24, 16, 12, 8, 6, 4 };
- (bool)sfzIn { return ending(_in[BITS]) == ".sfz"; }
- (int)bitsNow { return [self sfzIn] ? SFZ_BITS[MIN(5, _bits)] : SF2_BITS[MIN(4, _bits)]; }
/// A name for what comes out, unless another was typed.
- (void)suggest { if (_in[BITS].empty()) return; const std::string stem = combine::stem(_in[BITS]) + "_", &o = _out[BITS]; if (o.empty() || (o.compare(0, stem.size(), stem) == 0 && o.size() < stem.size() + 6 && o.compare(o.size() - 3, 3, "bit") == 0)) _out[BITS] = stem + std::to_string([self bitsNow]) + "bit"; }
- (void)depths:(Column *)p {
    [self head:p :@"Bit Depth Changer" :@"Reduce the bit depth of an SF2 or SFZ - smaller files, or a lo-fi crunch."]; const bool sfz = [self sfzIn]; __weak CombinerPage *me = self;
    Row *r = [Row new]; [r add:text(@"Input file:") width:110]; [r add:text(_in[BITS].empty() ? @"Choose an .sf2 or .sfz file" : ns(baseName(_in[BITS]))) width:-1]; [r add:[self small:@"SF2..." act:^(CombinerPage *y) { [y browse:BITS]; }] width:0]; [r add:[self small:@"SFZ..." act:^(CombinerPage *y) { [y sfz:BITS]; }] width:0]; [p add:r top:12]; if (!_info[BITS].empty()) [p add:text(ns(_info[BITS])) top:6];
    NSArray *items = sfz ? @[ @"24-bit", @"16-bit", @"12-bit  (lo-fi, stored in a 16-bit WAV)", @"8-bit  (real 8-bit WAV)", @"6-bit  (lo-fi, stored in an 8-bit WAV)", @"4-bit  (extreme, stored in an 8-bit WAV)" ] : @[ @"16-bit  (drops the 24-bit extension)", @"12-bit  (lo-fi)", @"8-bit  (lo-fi)", @"6-bit  (crunchy)", @"4-bit  (extreme)" ];
    [self field:p :@"Bit depth:" :[[Combo alloc] initWith:@"Bit depth" items:items at:_bits act:^(int x) { CombinerPage *y = me; if (!y) return; y->_bits = x; [y suggest]; [y build]; }]]; [self box:p :@"Dither (adds a little noise to smooth the crunch)" :&_dither];
    [p add:note(sfz ? @"Every WAV the SFZ uses is converted into a new folder next to the output .sfz; your original files are never touched. 8-bit and lower are saved as real 8-bit WAVs (half the size of 16-bit). Loop points are kept. Samples that aren't WAV (flac, ogg...) stay pointing at the originals."
        : @"An SF2 stores its samples as 16-bit, plus an optional 8-bit extension for 24-bit banks. Choosing 16-bit removes that extension (about a third smaller). 12, 8, 6 and 4-bit keep the same file size but sound progressively crunchier - SF2 has no way to store fewer than 16 bits.") top:10];
    [self name:p :BITS :@"Output file:" :sfz ? @"sfz" : @"sf2"];
    [self go:p :@"Convert" act:^(CombinerPage *y) {
        const std::string in = y->_in[BITS]; if (in.empty()) { [y line:@"Choose an input file first."]; return; } const bool z = [y sfzIn]; const std::string out = [y place:y->_out[BITS] ext:z ? ".sfz" : ".sf2"]; if (out.empty()) return; const int bits = [y bitsNow]; const bool di = y->_dither;
        [y run:ns("Converting " + baseName(in) + " to " + std::to_string(bits) + "-bit ...") :[=](const combine::Log &l) { return z ? combine::depthSfz(in, out, bits, di, l) : combine::depthSf2(in, out, bits, di, l); }];
    }];
}

// ------------------------------------------------------------------ SF2v2

- (Upscale)up { Upscale u; u.factor = _factor; u.removeDc = _dc; u.normalize = _norm; u.exciter = _air; return u; }
static NSArray<NSString *> *depthList(NSString *first) { NSMutableArray *a = [NSMutableArray new]; if (first) [a addObject:first]; for (const char *d : combine::DEPTHS) [a addObject:@(d)]; return a; }
- (void)format2:(Column *)p {
    __weak CombinerPage *me = self; [self head:p :@"SF2v2" :@"A custom soundfont format: no file-size cap beyond your free storage, up to 2,147,483,647 entries per table (limited in practice by memory), and sample depth up to 64-bit float. Only this app and OmniMIDI open SF2v2 - use the SF2v2 to SF2 tab to get a normal SF2 back."];
    Column *b = [Column new]; b.pad = UIEdgeInsetsMake(6, 10, 8, 10); b.backgroundColor = rgb(0x1A1A1A); b.layer.borderWidth = 1; b.layer.borderColor = look().line.CGColor; const Upscale u = [self up]; [b add:[self small:ns("Upscale quality:  " + (u.active() ? u.describe() : "off") + "     (tap to change)") act:^(CombinerPage *y) { y->_upOpen = !y->_upOpen; [y build]; }] top:0];
    if (_upOpen) {
        Row *r = [Row new]; [r add:text(@"Oversampling:") width:110]; [r add:[[Num alloc] initWith:_factor low:1 high:1000 act:^(double x) { CombinerPage *y = me; if (!y || y->_factor == (int)x) return; y->_factor = (int)x; dispatch_async(dispatch_get_main_queue(), ^{ [y build]; }); }] width:76]; [r add:note(@"x    (1 = off, or any whole number up to 1000 - e.g. 2, 8, 16, 100)") width:-1]; [b add:r top:8];
        [self pick:b :@"Synthetic highs:" :@[ @"Off", @"Light", @"Medium", @"Strong" ] :&_air again:YES]; [self box:b :@"Remove DC offset" :&_dc again:YES]; [self box:b :@"Normalize the whole bank to -1 dBFS (one gain for everything, so the balance between sounds is kept)" :&_norm again:YES];
        [b add:note(@"Applies to the Convert, Create and Upscale tabs. Oversampling uses a loop-safe sinc filter: it can't add detail that was never recorded, but a sampler that transposes the sound has less interpolation noise to work with. Synthetic highs invents plausible high frequencies - useful on old low-sample-rate sounds, and it needs 2x or more. Output files and processing time grow with the factor: 100x makes every sample 100 times bigger. Gains flatten out after roughly 8x.") top:6];
    }
    [p add:b top:10]; Flow *f = [Flow new]; f.gap = 6; for (int i = 0; i < 6; i++) { Btn *t = [[Btn alloc] initWith:SUB[i] act:^{ CombinerPage *y = me; if (y) { y->_sub = i; [y build]; } }]; t.lit = i == _sub; [f add:t width:0]; } [p add:f top:12];
    switch (_sub) { case 0: [self convert:p]; break; case 1: [self create:p]; break; case 2: [self toSf2:p]; break; case 3: [self scale:p]; break; case 4: [self eq:p]; break; default: [self faster:p]; }
}
- (void)source:(Column *)p :(int)w :(NSString *)label :(NSString *)hint { Row *r = [Row new]; [r add:text(label) width:110]; [r add:text(_in[w].empty() ? hint : ns(baseName(_in[w]))) width:-1]; [r add:[self small:@"Browse..." act:^(CombinerPage *y) { [y browse:w]; }] width:0]; [p add:r top:12]; if (!_info[w].empty()) [p add:text(ns(_info[w])) top:6]; }
/// The input and the output's path; false after saying what is missing.
- (bool)ready:(int)w ext:(const char *)e in:(std::string &)in out:(std::string &)out { in = _in[w]; if (in.empty()) { [self line:w == CONVERT ? @"Choose an input SF2 first." : @"Choose an input SF2v2 first."]; return false; } out = [self place:_out[w] ext:e]; return !out.empty(); }
- (void)convert:(Column *)p {
    [self source:p :CONVERT :@"Input SF2:" :@"Choose an .sf2 file"]; [self pick:p :@"Sample depth:" :depthList(@"Same as the SF2 (16-bit, or 24-bit if it has the extension)") :&_depth[CONVERT] again:NO]; [self name:p :CONVERT :@"Output SF2v2:" :@"sf2v2"]; [p add:note(@"Higher depths (32-bit, 64-bit float) don't add quality to 16/24-bit samples - they just make the file bigger. They're there for banks you'll process further.") top:8];
    [self go:p :@"Convert" act:^(CombinerPage *y) { std::string in, out; if (![y ready:CONVERT ext:".sf2v2" in:in out:out]) return; const int d = y->_depth[CONVERT] - 1; const Upscale u = [y up]; [y run:ns("Converting " + baseName(in) + " to SF2v2 ...") :[=](const combine::Log &l) { return combine::sf2ToV2(in, out, d, u, l); }]; }];
}
- (void)create:(Column *)p {
    __weak CombinerPage *me = self; Flow *f = [Flow new]; [f add:[self small:@"Add WAV files..." act:^(CombinerPage *y) { [y browse:WAVS]; }] width:0]; [f add:[self small:@"Clear" act:^(CombinerPage *y) { y->_wavs.clear(); [y build]; }] width:0]; UILabel *c = text([NSString stringWithFormat:@"%zu WAV file(s)", _wavs.size()]); c.textColor = look().dim; [f add:c width:0]; [p add:f top:12];
    for (int i = 0; i < (int)_wavs.size(); i++) {
        const combine::Wav &x = _wavs[(size_t)i]; Column *b = [Column new]; b.pad = UIEdgeInsetsMake(8, 10, 8, 10); b.layer.borderWidth = 1; b.layer.borderColor = look().line.CGColor; Row *h = [Row new]; UILabel *t = text(ns(combine::stem(x.path))); t.font = [UIFont boldSystemFontOfSize:15]; [h add:t width:-1]; [h add:[self small:@"Remove" act:^(CombinerPage *y) { y->_wavs.erase(y->_wavs.begin() + i); [y build]; }] width:0]; [b add:h top:0]; [b add:note(ns(x.info())) top:2];
        Row *r = [Row new]; [r add:text(@"Root key") width:70]; UILabel *k = text(ns(keyText(x.root))); [r add:[[Bar alloc] initWith:127 value:x.root name:@"Root key" changed:^(int v) { CombinerPage *y = me; if (y && i < (int)y->_wavs.size()) { y->_wavs[(size_t)i].root = v; k.text = ns(keyText(v)); } }] width:-1]; [r add:k width:84]; [b add:r top:2]; [p add:b top:6];
    }
    [self field:p :@"Bank name:" :[[Edit alloc] initWith:ns(_bank) hint:@"" act:^(NSString *t) { CombinerPage *y = me; if (y) y->_bank = t.UTF8String; }]]; [self pick:p :@"Layout:" :@[ @"Each WAV becomes its own preset", @"All WAVs share one instrument, spread across the keyboard" ] :&_map again:NO]; [self pick:p :@"Sample depth:" :depthList(nil) :&_depth[WAVS] again:NO]; [self name:p :WAVS :@"Output SF2v2:" :@"sf2v2"];
    [self go:p :@"Create SF2v2" act:^(CombinerPage *y) {
        if (y->_wavs.empty()) { [y line:@"Add at least one WAV file."]; return; } const std::string out = [y place:y->_out[WAVS] ext:".sf2v2"]; if (out.empty()) return; const auto l = y->_wavs; const std::string n = trimmed(y->_bank); const bool one = y->_map == 1; const int d = y->_depth[WAVS]; const Upscale u = [y up];
        [y run:[NSString stringWithFormat:@"Creating SF2v2 from %zu WAV file(s) ...", l.size()] :[=](const combine::Log &g) { return combine::build(l, out, n, one, d, u, g); }];
    }];
}
- (void)toSf2:(Column *)p {
    [self source:p :EXPORT :@"Input SF2v2:" :@"Choose an .sf2v2 file"]; [self pick:p :@"SF2 depth:" :@[ @"16-bit", @"24-bit  (adds the SF2 24-bit extension)" ] :&_depth[EXPORT] again:NO]; [self name:p :EXPORT :@"Output SF2:" :@"sf2"]; [p add:note(@"A normal SF2 holds at most 4 GB, 65,535 entries per table and 24-bit audio, so very large SF2v2 banks can't be exported as one SF2 - you'll get a message saying which limit was hit.") top:8];
    [self go:p :@"Export to SF2" act:^(CombinerPage *y) { std::string in, out; if (![y ready:EXPORT ext:".sf2" in:in out:out]) return; const bool d = y->_depth[EXPORT] == 1; [y run:ns("Exporting " + baseName(in) + " to SF2 ...") :[=](const combine::Log &l) { return combine::v2ToSf2(in, out, d, l); }]; }];
}
static NSString *const SAME = @"Same as the SF2v2 (each sample keeps its depth)";
- (void)scale:(Column *)p {
    [self source:p :SCALE :@"Input SF2v2:" :@"Choose an .sf2v2 file"]; [self pick:p :@"Sample depth:" :depthList(SAME) :&_depth[SCALE] again:NO]; [self name:p :SCALE :@"Output SF2v2:" :@"sf2v2"]; [p add:note(@"Runs the upscale settings above on every sample of an existing SF2v2 and saves a new file. 32-bit float is a good depth here so nothing gets rounded back down. Your original file isn't changed.") top:8];
    [self go:p :@"Upscale" act:^(CombinerPage *y) { std::string in, out; if (![y ready:SCALE ext:".sf2v2" in:in out:out]) return; const int d = y->_depth[SCALE] - 1; const Upscale u = [y up]; [y run:ns("Upscaling " + baseName(in) + "  (" + (u.active() ? u.describe() : "no upscale options on - depth conversion only") + ") ...") :[=](const combine::Log &l) { return combine::upscale(in, out, d, u, l); }]; }];
}
- (void)preset:(int)n { _preset = n; for (int i = 0; i < 10; i++) _gain[i] = (combine::Eq::GAINS[n][i] + 12) * 2; _low = combine::Eq::LOW[n]; _high = combine::Eq::HIGH[n]; }
- (void)eq:(Column *)p {
    __weak CombinerPage *me = self; [self source:p :EQ :@"Input SF2v2:" :@"Choose an .sf2v2 file"]; NSMutableArray *names = [NSMutableArray new]; for (const char *n : combine::Eq::NAMES) [names addObject:@(n)];
    Row *r = [Row new]; [r add:text(@"Preset:") width:110]; [r add:[[Combo alloc] initWith:@"Preset" items:names at:_preset act:^(int x) { CombinerPage *y = me; if (y) { [y preset:x]; [y build]; } }] width:-1]; [r add:[self small:@"Reset to flat" act:^(CombinerPage *y) { [y preset:0]; y->_db = 0; [y build]; }] width:0]; [p add:r top:10];
    Row *bands = [Row new]; static NSString *const HZ[] = { @"31", @"62", @"125", @"250", @"500", @"1k", @"2k", @"4k", @"8k", @"16k" };
    for (int i = 0; i < 10; i++) { Column *c = [Column new]; UILabel *v = note(ns(gainText(_gain[i]))), *h = note(HZ[i]); v.textAlignment = h.textAlignment = NSTextAlignmentCenter; v.textColor = look().text; [c add:v top:0]; [c add:[[Tall alloc] initWith:48 value:_gain[i] name:[HZ[i] stringByAppendingString:@" Hz band"] changed:^(int x) { CombinerPage *y = me; if (y) { y->_gain[i] = x; v.text = ns(gainText(x)); } }] top:2]; [c add:h top:2]; [bands add:c width:-1]; }
    [p add:bands top:12]; [p add:note(@"Each slider is a band in Hz, from -12 dB to +12 dB. The lowest and highest bands are shelves (they affect everything below / above them).") top:8]; Flow *f = [Flow new];
    auto num = [&](NSString *s, double v, double lo, double hi, ToNum a) { Row *q = [Row new]; [q add:text(s) width:0]; [q add:[[Num alloc] initWith:v low:lo high:hi act:a] width:76]; [f add:q width:0]; }; num(@"Low cut (Hz):", _low, 0, 20000, ^(double x) { CombinerPage *y = me; if (y) y->_low = (int)x; }); num(@"High cut (Hz):", _high, 0, 24000, ^(double x) { CombinerPage *y = me; if (y) y->_high = (int)x; }); num(@"Output gain (dB):", _db, -24, 24, ^(double x) { CombinerPage *y = me; if (y) y->_db = x; }); [f add:note(@"(0 = off for the cuts)") width:0]; [p add:f top:8];
    [self box:p :@"Auto preamp: lower the whole bank by the biggest boost, so the EQ can't clip" :&_pre]; [self box:p :@"Also apply the Upscale quality settings above (oversampling, DC removal, normalize...)" :&_also]; [self pick:p :@"Sample depth:" :depthList(SAME) :&_depth[EQ] again:NO]; [self name:p :EQ :@"Output SF2v2:" :@"sf2v2"];
    [p add:note(@"The EQ is baked into the samples of a new file, the same on every sample in the bank - your original isn't changed. 32-bit float keeps boosts from being rounded or clipped. Looped samples are filtered so their loop point stays seamless.") top:8];
    [self go:p :@"Apply EQ" act:^(CombinerPage *y) {
        std::string in, out; if (![y ready:EQ ext:".sf2v2" in:in out:out]) return; Upscale u = y->_also ? [y up] : Upscale(); u.useEq = true; combine::Eq &q = u.eq; q.lowCut = y->_low; q.highCut = y->_high; q.outputDb = y->_db; q.autoPreamp = y->_pre; for (int i = 0; i < 10; i++) q.gainDb[i] = y->_gain[i] / 2.0 - 12; const int d = y->_depth[EQ] - 1;
        if (!u.active()) { [y line:@"Nothing to do yet: the EQ is flat. Move a slider, pick a preset, or set a cut."]; return; } [y run:ns("Applying " + q.describe() + " to " + baseName(in) + " ...") :[=](const combine::Log &l) { return combine::upscale(in, out, d, u, l); }];
    }];
}
- (void)faster:(Column *)p {
    [self source:p :FASTER :@"Input SF2v2:" :@"Choose an .sf2v2 file"]; [self name:p :FASTER :@"Output SF2v2:" :@"sf2v2"]; [self box:p :@"Smallest and fastest: also convert the bank itself to 16-bit (your synth plays 16-bit anyway)" :&_small]; [p add:note(@"Adds audio that is already in the form a synthesizer plays, so it loads without converting anything. Without the option above, full-depth audio is kept too and the file grows. Use it on banks made before this feature.") top:8];
    [self go:p :@"Make faster" act:^(CombinerPage *y) { std::string in, out; if (![y ready:FASTER ext:".sf2v2" in:in out:out]) return; const int d = y->_small ? 0 : -1; [y run:ns("Making " + baseName(in) + " faster to load ...") :[=](const combine::Log &l) { return combine::upscale(in, out, d, Upscale(), l); }]; }];
}
@end
