#import "Fonts.h"
#import "UI.h"

std::vector<FontLine> Fonts::lists[LISTS]; int Fonts::active = 0, Fonts::edit = 0; std::shared_ptr<FontList> Fonts::now = std::make_shared<FontList>(); bool Fonts::loading = false; std::function<void()> Fonts::changed;
static dispatch_queue_t queue() { static dispatch_queue_t q = dispatch_queue_create("fonts", DISPATCH_QUEUE_SERIAL); return q; }
static std::atomic<int> turn{0};

NSString *Fonts::folder() {
    NSString *f = [NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject stringByAppendingPathComponent:@"SoundFonts"]; [NSFileManager.defaultManager createDirectoryAtPath:f withIntermediateDirectories:YES attributes:nil error:nil]; return f;
}
std::string Fonts::path(const FontLine &l) { NSString *p = own(l) ? [NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:ns(l.name.substr(1))] : [folder() stringByAppendingPathComponent:ns(l.name)]; return p.fileSystemRepresentation; }
static bool read(NSString *s, FontLine &l) { int on, xg, pre, n = 0; const char *c = s.UTF8String; if (sscanf(c, "%d|%d|%d|%d|%d|%d|%d|%d|%n", &on, &xg, &pre, &l.sb, &l.sp, &l.db, &l.dp, &l.lsb, &n) < 8 || !n || !c[n]) return false; l.on = on; l.xg = xg; l.preload = pre; l.name = c + n; return true; }
void Fonts::start() {
    NSUserDefaults *d = NSUserDefaults.standardUserDefaults; bool any = false;
    for (int i = 0; i < LISTS; i++) { NSArray<NSString *> *a = [d stringArrayForKey:[NSString stringWithFormat:@"fonts.%d", i]]; any = any || a; for (NSString *s in a) { FontLine l; if (read(s, l)) lists[i].push_back(l); } }
    if (!any) { NSArray<NSString *> *a = [d stringArrayForKey:@"fonts"]; if (!a.count) a = @[ @"100|*TimGM6mb.sf2" ]; for (NSString *s in a) if (s.length > 4) { FontLine l; l.on = [s characterAtIndex:0] == '1'; l.xg = [s characterAtIndex:1] == '1'; l.preload = [s characterAtIndex:2] == '1'; l.name = [s substringFromIndex:4].UTF8String; lists[0].push_back(l); } }        // (the first version's one list)
    active = (int)MAX(0, MIN(LISTS - 1, [d integerForKey:@"fontList"])); edit = active; reload();
}
void Fonts::save() {
    NSUserDefaults *d = NSUserDefaults.standardUserDefaults; [d setInteger:active forKey:@"fontList"];
    for (int i = 0; i < LISTS; i++) { NSMutableArray *a = [NSMutableArray new]; for (const FontLine &l : lists[i]) [a addObject:[NSString stringWithFormat:@"%d|%d|%d|%d|%d|%d|%d|%d|%@", l.on, l.xg, l.preload, l.sb, l.sp, l.db, l.dp, l.lsb, ns(l.name)]]; [d setObject:a forKey:[NSString stringWithFormat:@"fonts.%d", i]]; }
}
void Fonts::drop(const FontLine &l) { if (own(l)) return; for (auto &x : lists) for (auto &y : x) if (y.name == l.name) return; [NSFileManager.defaultManager removeItemAtPath:@(path(l).c_str()) error:nil]; }
void Fonts::reload() {
    const int list = active; const std::vector<FontLine> want = lists[list]; const bool all = S.preload; const int mine = ++turn; loading = true; if (changed) changed();
    std::vector<std::string> paths; for (const FontLine &l : want) paths.push_back(path(l));
    std::shared_ptr<FontList> old = now;
    dispatch_async(queue(), ^{
        if (mine != turn) return;
        auto f = std::make_shared<FontList>(); std::vector<std::string> errors(want.size());
        for (size_t i = 0; i < want.size(); i++) {
            FontList::Entry e; e.path = paths[i]; e.enabled = want[i].on; e.xg = want[i].xg; e.preload = want[i].preload; e.sb = want[i].sb; e.sp = want[i].sp; e.db = want[i].db; e.dp = want[i].dp; e.lsb = want[i].lsb;
            try {
                File there(e.path);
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
            now = f; loading = false; auto &l = lists[list]; for (size_t i = 0; i < l.size() && i < errors.size(); i++) if (l[i].name == want[i].name) l[i].error = errors[i];
            if (changed) changed();
        });
        for (auto &e : f->entries) if (e.bank && (all || e.preload)) e.bank->preload([mine] { return mine == turn; });
    });
}
NSString *Fonts::import(NSURL *from, bool link) {
    NSString *end = from.pathExtension.lowercaseString; bool named = [end isEqualToString:@"sf2"] || [end isEqualToString:@"sf2v2"];
    NSString *stem = from.lastPathComponent.stringByDeletingPathExtension, *name = from.lastPathComponent, *kind = from.pathExtension; if (!named) { const bool may = [from startAccessingSecurityScopedResource]; char b[12] = {}; if (FILE *f = fopen(from.fileSystemRepresentation, "rb")) { if (fread(b, 1, 12, f) < 12) b[0] = 0; fclose(f); } if (may) [from stopAccessingSecurityScopedResource]; if (memcmp(b, "RIFF", 4) || memcmp(b + 8, "sfbk", 4)) return @"This is not a SoundFont (.sf2 or .sf2v2)."; stem = name; kind = @"sf2"; name = [name stringByAppendingString:@".sf2"]; }        // (one whose name doesn't say so)
    NSFileManager *m = NSFileManager.defaultManager; for (int i = 2; [m fileExistsAtPath:[folder() stringByAppendingPathComponent:name]]; i++) name = [NSString stringWithFormat:@"%@ %d.%@", stem, i, kind];
    const bool open = [from startAccessingSecurityScopedResource]; __block NSError *bad = nil; NSError *e = nil; NSURL *to = [NSURL fileURLWithPath:[folder() stringByAppendingPathComponent:name]];
    if (link) [m linkItemAtURL:from toURL:to error:&bad]; else [[[NSFileCoordinator alloc] initWithFilePresenter:nil] coordinateReadingItemAtURL:from options:NSFileCoordinatorReadingWithoutChanges error:&e byAccessor:^(NSURL *u) { [m copyItemAtURL:u toURL:to error:&bad]; }];
    if (open) [from stopAccessingSecurityScopedResource];
    if (e || bad) { [m removeItemAtURL:to error:nil]; return (e ?: bad).localizedDescription; }
    const std::string n = name.UTF8String; dispatch_async(dispatch_get_main_queue(), ^{ FontLine l; l.name = n; lines().push_back(l); save(); }); return nil;
}
