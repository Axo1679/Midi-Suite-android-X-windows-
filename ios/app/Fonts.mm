#import "Fonts.h"
#import "UI.h"

std::vector<FontLine> Fonts::lines; std::shared_ptr<FontList> Fonts::now = std::make_shared<FontList>(); bool Fonts::loading = false; std::function<void()> Fonts::changed;
static dispatch_queue_t queue() { static dispatch_queue_t q = dispatch_queue_create("fonts", DISPATCH_QUEUE_SERIAL); return q; }
static std::atomic<int> turn{0};

NSString *Fonts::folder() {
    NSString *f = [NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject stringByAppendingPathComponent:@"SoundFonts"]; [NSFileManager.defaultManager createDirectoryAtPath:f withIntermediateDirectories:YES attributes:nil error:nil]; return f;
}
std::string Fonts::path(const FontLine &l) { NSString *p = own(l) ? [NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:ns(l.name.substr(1))] : [folder() stringByAppendingPathComponent:ns(l.name)]; return p.fileSystemRepresentation; }
void Fonts::start() {
    NSArray<NSString *> *a = [NSUserDefaults.standardUserDefaults stringArrayForKey:@"fonts"]; if (!a.count) a = @[ @"100|*TimGM6mb.sf2" ];
    for (NSString *s in a) if (s.length > 4) { FontLine l; l.on = [s characterAtIndex:0] == '1'; l.xg = [s characterAtIndex:1] == '1'; l.preload = [s characterAtIndex:2] == '1'; l.name = [s substringFromIndex:4].UTF8String; lines.push_back(l); }
    reload();
}
void Fonts::save() { NSMutableArray *a = [NSMutableArray new]; for (const FontLine &l : lines) [a addObject:[NSString stringWithFormat:@"%d%d%d|%@", l.on, l.xg, l.preload, ns(l.name)]]; [NSUserDefaults.standardUserDefaults setObject:a forKey:@"fonts"]; }
void Fonts::reload() {
    const std::vector<FontLine> want = lines; const bool all = S.preload; const int mine = ++turn; loading = true; if (changed) changed();
    std::vector<std::string> paths; for (const FontLine &l : want) paths.push_back(path(l));
    std::shared_ptr<FontList> old = now;
    dispatch_async(queue(), ^{
        if (mine != turn) return;
        auto f = std::make_shared<FontList>(); std::vector<std::string> errors(want.size()); std::vector<int64_t> sizes(want.size());
        for (size_t i = 0; i < want.size(); i++) {
            FontList::Entry e; e.path = paths[i]; e.enabled = want[i].on; e.xg = want[i].xg; e.preload = want[i].preload;
            try {
                sizes[i] = File(e.path).size;
                if (e.enabled) {
                    for (auto &x : old->entries) if (x.bank && x.path == e.path) e.bank = x.bank;
                    for (auto &x : f->entries) if (x.bank && x.path == e.path) e.bank = x.bank;
                    if (!e.bank) e.bank = std::make_shared<SoundBank>(e.path);
                }
            } catch (std::exception &x) { errors[i] = dynamic_cast<std::bad_alloc *>(&x) ? "Not enough memory." : x.what(); }
            f->entries.push_back(e);
        }
        dispatch_async(dispatch_get_main_queue(), ^{
            if (mine != turn) return;
            now = f; loading = false; for (size_t i = 0; i < lines.size() && i < errors.size(); i++) if (lines[i].name == want[i].name) { lines[i].error = errors[i]; lines[i].size = sizes[i]; }
            if (changed) changed();
        });
        for (auto &e : f->entries) if (e.bank && (all || e.preload)) e.bank->preload([mine] { return mine == turn; });
    });
}
NSString *Fonts::import(NSURL *from) {
    NSString *end = from.pathExtension.lowercaseString; if (![end isEqualToString:@"sf2"] && ![end isEqualToString:@"sf2v2"]) return @"Only .sf2 and .sf2v2 files can be added.";
    NSString *stem = from.lastPathComponent.stringByDeletingPathExtension, *name = from.lastPathComponent; NSFileManager *m = NSFileManager.defaultManager; for (int i = 2; [m fileExistsAtPath:[folder() stringByAppendingPathComponent:name]]; i++) name = [NSString stringWithFormat:@"%@ %d.%@", stem, i, from.pathExtension];
    const bool open = [from startAccessingSecurityScopedResource]; __block NSError *bad = nil; NSError *e = nil; NSURL *to = [NSURL fileURLWithPath:[folder() stringByAppendingPathComponent:name]];
    [[[NSFileCoordinator alloc] initWithFilePresenter:nil] coordinateReadingItemAtURL:from options:NSFileCoordinatorReadingWithoutChanges error:&e byAccessor:^(NSURL *u) { [m copyItemAtURL:u toURL:to error:&bad]; }];
    if (open) [from stopAccessingSecurityScopedResource];
    if (e || bad) { [m removeItemAtURL:to error:nil]; return (e ?: bad).localizedDescription; }
    const std::string n = name.UTF8String; dispatch_async(dispatch_get_main_queue(), ^{ FontLine l; l.name = n; lines.push_back(l); save(); }); return nil;
}
