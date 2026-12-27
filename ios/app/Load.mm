// What PFAviz++'s loading window shows: the time, the counts, how far each stage is, and the counting's details. The port of the Android app's LoadView.java.
#import "Screen.h"
#include <mach/mach.h>

int64_t ownMemory(void) { task_vm_info_data_t i; mach_msg_type_number_t n = TASK_VM_INFO_COUNT; return task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&i, &n) == KERN_SUCCESS ? (int64_t)i.phys_footprint : 0; }
static const CGFloat WIDE = 534, HIGH = 442;
static NSString *size(double b) { const double m = b / 1048576; return m >= 10240 ? [NSString stringWithFormat:@"%.1f GB", m / 1024] : m >= 1000 ? [NSString stringWithFormat:@"%.2f GB", m / 1024] : m >= 100 ? [NSString stringWithFormat:@"%.0f MB", m] : [NSString stringWithFormat:@"%.1f MB", m]; }
/// 1,234,567 as 1.23M.
static NSString *compact(int64_t n) { if (n < 100000) return ns(count(n)); int i = 0; double v = n / 1e3; while (v >= 999.5 && i < 3) { v /= 1000; i++; } return [NSString stringWithFormat:v >= 99.95 ? @"%.0f%c" : v >= 9.995 ? @"%.1f%c" : @"%.2f%c", v, "KMBT"[i]]; }
static NSString *secs(double s) { return [NSString stringWithFormat:@"%.1f s", s]; }

static bool at_(const Loading &l) { return l.stage() < Loading::STAGES; }
@implementation LoadPic { std::shared_ptr<Loading> _l; NSString *_name; NSTimer *_timer; double _bars[Loading::STAGES + 1], _end, _looked, _told; int64_t _memory, _peak; CGFloat _s; }
- (instancetype)initWith:(std::shared_ptr<Loading>)l title:(NSString *)t {
    if ((self = [super initWithFrame:CGRectZero])) { _l = l; _name = t; self.opaque = NO; self.backgroundColor = UIColor.clearColor; self.contentMode = UIViewContentModeRedraw; self.isAccessibilityElement = YES; self.accessibilityLabel = [@"Loading " stringByAppendingString:t]; }
    return self;
}
- (CGSize)sizeThatFits:(CGSize)s { return CGSizeMake(s.width, ceil(HIGH * MIN(1.15, s.width / WIDE))); }
- (void)didMoveToWindow {
    [super didMoveToWindow]; [_timer invalidate]; _timer = nil; if (!self.window) return;
    __weak LoadPic *me = self; _timer = [NSTimer timerWithTimeInterval:1 / 20.0 repeats:YES block:^(NSTimer *t) { LoadPic *x = me; if (x) [x setNeedsDisplay]; else [t invalidate]; }]; [NSRunLoop.mainRunLoop addTimer:_timer forMode:NSRunLoopCommonModes];
}
- (void)rect:(CGFloat)x :(CGFloat)y :(CGFloat)w :(CGFloat)h round:(CGFloat)r color:(int)c { [rgb(c) setFill]; [[UIBezierPath bezierPathWithRoundedRect:CGRectMake(x * _s, y * _s, w * _s, h * _s) cornerRadius:r * _s] fill]; }
/// Its left end at x, or its right end where right; y: the baseline.
- (void)text:(NSString *)t :(CGFloat)x :(CGFloat)y size:(CGFloat)px bold:(BOOL)b color:(int)c right:(BOOL)right room:(CGFloat)room {
    UIFont *f = b ? [UIFont boldSystemFontOfSize:px * _s] : [UIFont systemFontOfSize:px * _s]; NSDictionary *a = @{ NSFontAttributeName: f, NSForegroundColorAttributeName: rgb(c) }; CGFloat w = [t sizeWithAttributes:a].width;
    if (w > room * _s) { NSUInteger n = t.length; NSString *u = t; while (n > 1 && w > room * _s) { n--; u = [[t substringToIndex:n] stringByAppendingString:@"..."]; w = [u sizeWithAttributes:a].width; } t = u; }
    [t drawAtPoint:CGPointMake(x * _s - (right ? w : 0), y * _s - f.ascender) withAttributes:a];
}
- (CGFloat)head:(NSString *)t :(CGFloat)y dim:(int)dim line:(int)line { [self text:t :0 :y + 8 size:11 bold:YES color:dim right:NO room:WIDE]; [self rect:0 :y + 15 :WIDE :1 round:0 color:line]; return y + 20; }
- (void)drawRect:(CGRect)r {
    const Loading &l = *_l; _s = self.bounds.size.width / WIDE; if (self.bounds.size.height / HIGH < _s) _s = self.bounds.size.height / HIGH; const double now = seconds(); const bool dark = look().dark; if (now - _looked > 0.1) { _looked = now; _memory = ownMemory(); _peak = MAX(_peak, _memory); if (now - _told > 1 && at_(l)) { _told = now; busy([NSString stringWithFormat:@"opening \u201C%@\u201D (%s)", _name, Loading::NAMES[l.stage()]]); } }
    const int ink = dark ? 0xEBEBEB : 0x1C1C1E, dim = dark ? 0x96969B : 0x6C6E76, blue = dark ? 0x60A5FA : 0x2563EB, tile = dark ? 0x2C2C2E : 0xF4F5F8, track = dark ? 0x3E3E42 : 0xE2E5EB, line = dark ? 0x3A3A3C : 0xE6E7EB, at = l.stage();
    [self text:_name :0 :19 size:20 bold:YES color:ink right:NO room:WIDE]; CGFloat y = 26;
    NSString *say = _status ?: at == Loading::READ && l.unpacked > 0 ? @"Unpacking..." : at >= Loading::BUILD && at <= Loading::PAIR && l.paged > 0 ? [NSString stringWithFormat:@"%s (page file, %@)...", Loading::NAMES[at], size(l.paged)] : at < Loading::STAGES ? [NSString stringWithFormat:@"%s...", Loading::NAMES[at]] : @"Done";
    [self text:say :0 :y + 17 size:13 bold:NO color:blue right:NO room:WIDE]; y += 32; if (at < Loading::STAGES || _end == 0) _end = now - l.started;
    NSArray<NSString *> *v = @[ secs(_end), compact(l.notes), compact(l.events), _memory > 0 ? size(_memory) : @"-" ], *n = @[ @"Elapsed", @"Notes", @"Events", @"Memory" ];
    for (int i = 0; i < 4; i++) { const CGFloat x = i * 136; [self rect:x :y :126 :62 round:4 color:tile]; [self text:v[(NSUInteger)i] :x + 12 :y + 31 size:20 bold:YES color:ink right:NO room:106]; [self text:n[(NSUInteger)i] :x + 12 :y + 50 size:12 bold:NO color:dim right:NO room:106]; }
    y = [self head:@"PROGRESS" :y + 82 dim:dim line:line];
    for (int i = 0; i <= Loading::STAGES; i++, y += 23) {
        const bool all = i == Loading::STAGES, on = !all && i == at; const double to = all ? l.overall() : l.part(i); double &b = _bars[i]; b = to >= 1 || std::fabs(to - b) < 0.002 ? to : b + (to - b) * 0.5;
        [self text:all ? @"Overall" : @(Loading::NAMES[i]) :0 :y + 15 size:13 bold:on color:on ? blue : ink right:NO room:176]; [self rect:181 :y + 7 :159 :6 round:3 color:track]; if (b > 0) [self rect:181 :y + 7 :MAX(6, 159 * b) :6 round:3 color:blue];
        if (all) [self text:[NSString stringWithFormat:@"%.0f%%", to * 100] :424 :y + 15 size:13 bold:NO color:ink right:YES room:80];
        else if (l.begun(i)) { [self text:secs(l.secs(i)) :424 :y + 15 size:13 bold:NO color:ink right:YES room:80]; [self text:l.ended(i) ? @"done" : i == Loading::READ && l.unpacked > 0 && l.unpackAll == 0 ? size(l.unpacked) : l.total[i] > 0 || (i == Loading::READ && l.unpacked > 0) ? [NSString stringWithFormat:@"%.0f%%", to * 100] : @"" :WIDE :y + 15 size:12 bold:NO color:dim right:YES room:100]; }
    }
    y = [self head:@"COUNTING" :y + 12 dim:dim line:line]; const double bytes = l.done[Loading::COUNT], took = l.secs(Loading::COUNT);
    NSArray<NSString *> *a = @[ @"Tracks counted", @"Read", @"Speed", @"Peak memory" ], *b = @[ [NSString stringWithFormat:@"%@ of %@ found", ns(count(l.tracksDone)), ns(count(l.tracks))], [NSString stringWithFormat:@"%@ of %@", size(bytes), size(l.total[Loading::COUNT])], [NSString stringWithFormat:@"%.0f MB/s", took > 0 ? bytes / 1048576 / took : 0], _peak > 0 ? size(_peak) : @"-" ];
    for (NSUInteger i = 0; i < 4; i++, y += 23) { [self text:a[i] :0 :y + 15 size:13 bold:NO color:ink right:NO room:176]; [self text:b[i] :181 :y + 15 size:13 bold:NO color:ink right:NO room:350]; }
}
@end
