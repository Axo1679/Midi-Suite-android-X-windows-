// Mem Reduct's window as a page: how full the memory is, and a button that frees what this app no longer needs. iOS lets no app clean the others' memory.
#import "Home.h"
#include <mach/mach.h>
#include <malloc/malloc.h>
#include <os/proc.h>
#include <unistd.h>

static NSString *size(int64_t b) { return b >= 1LL << 30 ? [NSString stringWithFormat:@"%.2f GB", b / 1073741824.0] : b >= 10 << 20 ? [NSString stringWithFormat:@"%.0f MB", b / 1048576.0] : [NSString stringWithFormat:@"%.1f MB", b / 1048576.0]; }
/// What programs could still get without another being closed: free, and what is only kept because it may be of use again.
static int64_t freeMemory(void) {
    vm_statistics64_data_t v; mach_msg_type_number_t n = HOST_VM_INFO64_COUNT; const host_t host = mach_host_self(); vm_size_t page = 0; if (host_page_size(host, &page) != KERN_SUCCESS || host_statistics64(host, HOST_VM_INFO64, (host_info64_t)&v, &n) != KERN_SUCCESS) return 0;
    return ((int64_t)v.free_count + (int64_t)v.external_page_count + (int64_t)v.purgeable_count) * (int64_t)page;
}
int64_t leftMemory(void) { const int64_t n = notes::memoryLeft(); return n == INT64_MAX ? MAX((int64_t)0, (int64_t)NSProcessInfo.processInfo.physicalMemory / 2 - ownMemory()) : n; }
static int careful = 0;     // (how often it was ended for using too much: half as much from then on, each time)
static NSString *version(void) { return [NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleVersion"] ?: @""; }
void budgets(void) { const int64_t left = leftMemory(), may = ownMemory() + left; Song::memory = MIN(may * 2 / 5, left / 2) >> careful; Song::lack = may / 5; SoundBank::budget = (may / 5) >> careful; }
void busy(NSString *what) {
    static NSString *now = nil; NSUserDefaults *d = NSUserDefaults.standardUserDefaults; if (!what && !now) return;
    now = what; if (what) crashNote(what); if (what) [d setObject:@[ what, @((double)ownMemory()), @((double)leftMemory()) ] forKey:@"busy"]; else [d removeObjectForKey:@"busy"];
}
NSString *endedAt(void) {
    NSUserDefaults *d = NSUserDefaults.standardUserDefaults; if ([[d stringForKey:@"carefulOf"] isEqualToString:version()]) careful = (int)MAX(0, MIN(3, [d integerForKey:@"careful"]));
    NSArray *a = [d arrayForKey:@"busy"]; [d removeObjectForKey:@"busy"]; if (a.count != 3 || ![a[0] isKindOfClass:NSString.class] || ![a[1] isKindOfClass:NSNumber.class] || ![a[2] isKindOfClass:NSNumber.class]) return nil;
    const double used = [a[1] doubleValue], left = [a[2] doubleValue]; NSString *s = [NSString stringWithFormat:@"MIDI Suite was closed while it was %@. It used %@ of memory just before, and iPadOS would have given it %@ more.", a[0], size((int64_t)used), size((int64_t)left)];
    if (left > used * 0.6) return [s stringByAppendingString:@" So it was not for want of memory: please report it, with the song's name, if it happens again."];
    careful = MIN(3, careful + 1); [d setInteger:careful forKey:@"careful"]; [d setObject:version() forKey:@"carefulOf"]; return [s stringByAppendingString:@" iPadOS closes apps that need too much. From now on MIDI Suite keeps fewer notes in memory, and more of them in the page file."];
}
@implementation MemoryPage { UIScrollView *_scroll; Column *_page; NSMutableArray<UILabel *> *_cells; Btn *_clean; UILabel *_said; NSTimer *_timer; BOOL _busy; }
- (instancetype)initWithFrame:(CGRect)f { if ((self = [super initWithFrame:f])) { _scroll = [UIScrollView new]; _scroll.alwaysBounceVertical = YES; [self addSubview:_scroll]; } return self; }
- (void)part:(NSString *)name rows:(NSArray<NSString *> *)rows {
    UILabel *h = text([@"  " stringByAppendingString:name]); h.font = [UIFont boldSystemFontOfSize:15]; h.backgroundColor = look().field; UIView *box = [[Pane alloc] initWith:h height:30]; [_page add:box top:12];
    for (NSString *s in rows) { Row *r = [Row new]; UILabel *a = text(s); a.textColor = look().dim; a.textAlignment = NSTextAlignmentRight; UILabel *b = text(@" "); [_cells addObject:b]; [r add:a width:-1]; [r add:b width:-1]; [_page add:r top:6]; }
}
- (void)build {
    __weak MemoryPage *me = self; self.backgroundColor = look().bg; NSString *was = _said.text ?: @" "; [_page removeFromSuperview]; _page = [Column new]; _page.pad = UIEdgeInsetsMake(12, 14, 20, 14); _cells = [NSMutableArray new];
    UILabel *t = text(@"Memory"); t.font = [UIFont boldSystemFontOfSize:18]; [_page add:t top:0]; [self part:@"Physical memory" rows:@[ @"Used", @"Available", @"Total" ]]; [self part:@"MIDI Suite" rows:@[ @"Used", @"iPadOS still gives it" ]];
    _clean = [[Btn alloc] initWith:_busy ? @"Cleaning..." : @"Clean memory" act:^{ [me clean]; }]; _clean.enabled = !_busy; [_page add:_clean top:18]; _said = text(was); _said.textAlignment = NSTextAlignmentCenter; [_page add:_said top:8];
    [_page add:[[Check alloc] initWith:@"Also close the open song (this frees the most)" on:S.memClose round:NO act:^(int x) { S.memClose = x != 0; saveSettings(); }] top:8];
    [_page add:note(@"iPadOS looks after the other apps' memory itself and lets no app clean it, so this button frees what MIDI Suite holds and no longer needs.") top:8]; [_scroll addSubview:_page]; [self fill]; [self setNeedsLayout];
}
- (void)layoutSubviews { [super layoutSubviews]; _scroll.frame = self.bounds; const CGFloat w = MIN(480, self.bounds.size.width), h = [_page sizeThatFits:CGSizeMake(w, 1e6)].height; _page.frame = CGRectMake(round((self.bounds.size.width - w) / 2), 0, w, h); _scroll.contentSize = CGSizeMake(self.bounds.size.width, h + underBar()); }
- (void)fill {
    if (_cells.count < 5) return;
    const int64_t all = (int64_t)NSProcessInfo.processInfo.physicalMemory, left = MIN(all, freeMemory()), own = ownMemory(); const int p = (int)lround((all - left) * 100.0 / all);
    UIColor *c = p >= 90 ? rgb(0xEC1C24) : p >= 70 ? rgb(0xFF8040) : look().text; _cells[0].text = [NSString stringWithFormat:@"%d%%  (%@)", p, size(all - left)]; _cells[1].text = size(left); _cells[2].text = size(all); for (NSUInteger i = 0; i < 3; i++) _cells[i].textColor = c;
    _cells[3].text = size(own); int64_t more = 0; if (@available(iOS 13.0, *)) more = (int64_t)os_proc_available_memory(); _cells[4].text = more > 0 ? size(more) : @"not known";
}
- (void)setHidden:(BOOL)h {
    [super setHidden:h]; [_timer invalidate]; _timer = nil; if (h) return;
    __weak MemoryPage *me = self; _timer = [NSTimer scheduledTimerWithTimeInterval:1 repeats:YES block:^(NSTimer *t) { MemoryPage *x = me; if (x) [x fill]; else [t invalidate]; }];
}
- (void)clean {
    if (_busy) return;
    _busy = YES; _clean.title = @"Cleaning..."; _clean.enabled = NO; _said.text = @" "; const int64_t was = ownMemory(); if (S.memClose) [Home.now.player command:2]; else [Home.now.player less];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        [NSURLCache.sharedURLCache removeAllCachedResponses]; malloc_zone_pressure_relief(nullptr, 0); usleep(400000); malloc_zone_pressure_relief(nullptr, 0); const int64_t less = was - ownMemory();
        dispatch_async(dispatch_get_main_queue(), ^{ self->_busy = NO; self->_clean.title = @"Clean memory"; self->_clean.enabled = YES; self->_said.text = less < 1 << 20 ? @"Cleaned. There was nothing more to free." : [@"Cleaned: " stringByAppendingString:size(less)]; [self fill]; [self setNeedsLayout]; });
    });
}
@end
