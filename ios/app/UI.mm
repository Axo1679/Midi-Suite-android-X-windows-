#include <unistd.h>
#include <limits.h>
#include <stdlib.h>
#import "UI.h"
#include <objc/message.h>

Settings S;
static Look L;
Look &look() { return L; }
NSString *ns(const std::string &s) { NSString *r = [[NSString alloc] initWithBytes:s.data() length:s.size() encoding:NSUTF8StringEncoding]; return r ?: ([[NSString alloc] initWithBytes:s.data() length:s.size() encoding:NSISOLatin1StringEncoding] ?: @""); }
UIColor *rgb(int c) { return [UIColor colorWithRed:(c >> 16 & 255) / 255.0 green:(c >> 8 & 255) / 255.0 blue:(c & 255) / 255.0 alpha:1]; }
void setLook(bool light) {
    L.dark = !light;
    if (light) { L.bg = rgb(0xF0F0F0); L.text = rgb(0); L.dim = rgb(0x5A5A5A); L.btn = rgb(0xE1E1E1); L.btnDown = rgb(0xCCE4F7); L.btnLine = rgb(0xADADAD); L.field = rgb(0xFFFFFF); L.fieldLine = rgb(0x7A7A7A); L.accent = rgb(0x0078D7); L.line = rgb(0xD0D0D0); }
    else { L.bg = rgb(0x202020); L.text = rgb(0xFFFFFF); L.dim = rgb(0xB0B0B0); L.btn = rgb(0x333333); L.btnDown = rgb(0x505050); L.btnLine = rgb(0x6B6B6B); L.field = rgb(0x2B2B2B); L.fieldLine = rgb(0x6B6B6B); L.accent = rgb(0x4CC2FF); L.line = rgb(0x4A4A4A); }
}
void setOmniLook(void) { setLook(true); L.accent = rgb(0x0067C0); }
void setMemoryLook(void) { setLook(false); L.bg = rgb(0x2B2B2B); L.field = rgb(0x202020); L.dim = rgb(0xC8C8C8); L.btnLine = rgb(0x555555); }
void setCombinerLook(void) { setLook(false); L.bg = rgb(0); L.dim = rgb(0xA6A6A6); L.btnDown = rgb(0x666666); L.btnLine = rgb(0x333333); L.field = rgb(0); L.fieldLine = rgb(0x999999); L.accent = rgb(0x0078D7); L.line = rgb(0x3A3A3A); }
UIView *glass(CGFloat radius) {
    UIVisualEffect *e = nil; if (@available(iOS 26.0, *)) { Class k = NSClassFromString(@"UIGlassEffect"); if (k) e = [k new]; } const bool real = e != nil;     // (some older systems hold an unfinished class of that name)
    if (!e) e = [UIBlurEffect effectWithStyle:L.dark ? UIBlurEffectStyleDark : UIBlurEffectStyleExtraLight];
    UIVisualEffectView *v = [[UIVisualEffectView alloc] initWithEffect:e]; v.userInteractionEnabled = NO; v.layer.cornerRadius = radius;
    if (@available(iOS 13.0, *)) v.overrideUserInterfaceStyle = L.dark ? UIUserInterfaceStyleDark : UIUserInterfaceStyleLight;     // (the page's, not the app's own dark: the text on it is black on a light page)
    if (!real) { v.contentView.backgroundColor = L.dark ? [UIColor colorWithWhite:0.17 alpha:0.5] : [UIColor colorWithWhite:0.97 alpha:0.65]; v.clipsToBounds = YES; v.layer.borderWidth = 0.5; v.layer.borderColor = [UIColor colorWithWhite:L.dark ? 1 : 0 alpha:0.18].CGColor; return v; }
    // (its corners, by iPadOS 26's own way; not named here, so the app can still be built for iOS 10)
    Class r = NSClassFromString(@"UICornerRadius"), c = NSClassFromString(@"UICornerConfiguration"); const SEL a = NSSelectorFromString(@"fixedRadius:"), b = NSSelectorFromString(@"configurationWithUniformRadius:"), to = NSSelectorFromString(@"setCornerConfiguration:");
    if (r && c && [r respondsToSelector:a] && [c respondsToSelector:b] && [v respondsToSelector:to]) { id x = ((id (*)(id, SEL, CGFloat))objc_msgSend)(r, a, radius); id y = ((id (*)(id, SEL, id))objc_msgSend)(c, b, x); ((void (*)(id, SEL, id))objc_msgSend)(v, to, y); }
    return v;
}
static CGFloat high(UIView *v, CGFloat w) { return ceil([v sizeThatFits:CGSizeMake(MAX(1, w), CGFLOAT_MAX)].height); }

@implementation Column { NSMutableArray<UIView *> *_all; NSMutableArray<NSNumber *> *_gaps; }
- (instancetype)initWithFrame:(CGRect)f { if ((self = [super initWithFrame:f])) { _all = [NSMutableArray new]; _gaps = [NSMutableArray new]; } return self; }
- (void)add:(UIView *)v top:(CGFloat)gap { [_all addObject:v]; [_gaps addObject:@(gap)]; [self addSubview:v]; }
- (CGFloat)run:(CGFloat)w place:(BOOL)place {
    CGFloat y = _pad.top; const CGFloat in = w - _pad.left - _pad.right;
    for (NSUInteger i = 0; i < _all.count; i++) { UIView *v = _all[i]; if (v.hidden) continue; y += _gaps[i].doubleValue; const CGFloat h = high(v, in); if (place) v.frame = CGRectMake(_pad.left, y, in, h); y += h; }
    return y + _pad.bottom;
}
- (CGSize)sizeThatFits:(CGSize)s { return CGSizeMake(s.width, [self run:s.width place:NO]); }
- (void)layoutSubviews { [super layoutSubviews]; [self run:self.bounds.size.width place:YES]; }
@end

@implementation Row { NSMutableArray<UIView *> *_all; NSMutableArray<NSNumber *> *_w; }
- (instancetype)initWithFrame:(CGRect)f { if ((self = [super initWithFrame:f])) { _all = [NSMutableArray new]; _w = [NSMutableArray new]; } return self; }
- (void)add:(UIView *)v width:(CGFloat)w { [_all addObject:v]; [_w addObject:@(w)]; [self addSubview:v]; }
- (CGSize)run:(CGSize)s place:(BOOL)place {
    const CGFloat gap = 8; CGFloat used = 0, tall = 0; NSMutableArray<NSNumber *> *wide = [NSMutableArray new]; int fill = 0;
    for (NSUInteger i = 0; i < _all.count; i++) { CGFloat w = _w[i].doubleValue; if (w < 0) { fill++; w = 0; } else if (w == 0) w = MIN(s.width, ceil([_all[i] sizeThatFits:CGSizeMake(s.width, CGFLOAT_MAX)].width)); [wide addObject:@(w)]; used += w + (i ? gap : 0); }
    for (NSUInteger i = 0; i < _all.count; i++) { if (_w[i].doubleValue < 0) wide[i] = @(MAX(20, (s.width - used) / fill)); tall = MAX(tall, high(_all[i], wide[i].doubleValue)); }
    if (place) { CGFloat x = 0; for (NSUInteger i = 0; i < _all.count; i++) { const CGFloat w = wide[i].doubleValue, h = MIN(s.height, high(_all[i], w)); _all[i].frame = CGRectMake(x, round((s.height - h) / 2), w, h); x += w + gap; } }
    return CGSizeMake(fill ? s.width : used, tall);
}
- (CGSize)sizeThatFits:(CGSize)s { return [self run:s place:NO]; }
- (void)layoutSubviews { [super layoutSubviews]; [self run:self.bounds.size place:YES]; }
@end

@implementation Flow { NSMutableArray<UIView *> *_all; NSMutableArray<NSNumber *> *_w; }
- (instancetype)initWithFrame:(CGRect)f { if ((self = [super initWithFrame:f])) { _all = [NSMutableArray new]; _w = [NSMutableArray new]; _gap = 8; } return self; }
- (void)add:(UIView *)v width:(CGFloat)w { [_all addObject:v]; [_w addObject:@(w)]; [self addSubview:v]; }
- (CGFloat)run:(CGFloat)wide place:(BOOL)place {
    CGFloat x = 0, y = 0, line = 0;
    for (NSUInteger i = 0; i < _all.count; i++) {
        CGFloat w = _w[i].doubleValue; if (w == 0) w = ceil([_all[i] sizeThatFits:CGSizeMake(wide, CGFLOAT_MAX)].width); w = MIN(w, wide); const CGFloat h = high(_all[i], w);
        if (x > 0 && x + w > wide) { x = 0; y += line + _gap; line = 0; }
        if (place) _all[i].frame = CGRectMake(x, y, w, h);
        x += w + _gap; line = MAX(line, h);
    }
    return y + line;
}
- (CGSize)sizeThatFits:(CGSize)s { return CGSizeMake(s.width, [self run:s.width place:NO]); }
- (void)layoutSubviews { [super layoutSubviews]; [self run:self.bounds.size.width place:YES]; }
@end

@implementation Columns
- (CGFloat)run:(CGFloat)w place:(BOOL)place {
    const int n = w >= 760 && self.subviews.count > 1 ? 2 : 1; const CGFloat gap = 14, one = (w - gap * (n - 1)) / n; CGFloat y[2] = { 0, 0 };
    for (UIView *v in self.subviews) { const int c = n == 2 && y[1] < y[0] ? 1 : 0; const CGFloat h = high(v, one); if (place) v.frame = CGRectMake(c * (one + gap), y[c], one, h); y[c] += h + 12; }
    return MAX(y[0], y[1]);
}
- (CGSize)sizeThatFits:(CGSize)s { return CGSizeMake(s.width, [self run:s.width place:NO]); }
- (void)layoutSubviews { [super layoutSubviews]; [self run:self.bounds.size.width place:YES]; }
@end

@implementation Group { UILabel *_title; }
- (instancetype)initWith:(NSString *)title {
    if ((self = [super initWithFrame:CGRectZero])) { self.pad = UIEdgeInsetsMake(10, 12, 12, 12); self.layer.borderWidth = 1; self.layer.borderColor = L.line.CGColor; if (S.glass) { self.layer.cornerRadius = 18; self.layer.borderWidth = 0.5; self.layer.borderColor = [UIColor colorWithWhite:L.dark ? 1 : 0 alpha:0.16].CGColor; self.backgroundColor = [UIColor colorWithWhite:L.dark ? 1 : 0 alpha:0.04]; } _title = text(title); _title.font = [UIFont boldSystemFontOfSize:14]; _title.accessibilityTraits |= UIAccessibilityTraitHeader; [self add:_title top:0]; }
    return self;
}
@end

@implementation Btn { UILabel *_label; }
- (instancetype)initWith:(NSString *)title act:(Act)a {
    if ((self = [super initWithFrame:CGRectZero])) {
        _act = [a copy]; _label = text(title); _label.textAlignment = NSTextAlignmentCenter; _label.numberOfLines = 1; _label.adjustsFontSizeToFitWidth = YES; _label.minimumScaleFactor = 0.7; [self addSubview:_label]; self.layer.borderWidth = 1;
        self.isAccessibilityElement = YES; self.accessibilityTraits = UIAccessibilityTraitButton; self.title = title; [self addTarget:self action:@selector(hit) forControlEvents:UIControlEventTouchUpInside]; [self paint];
    }
    return self;
}
- (void)hit { if (_act) _act(); }
- (BOOL)accessibilityActivate { if (!self.enabled) return NO; [self hit]; return YES; }
- (void)setTitle:(NSString *)t { _title = [t copy]; _label.text = t; self.accessibilityLabel = t; [self setNeedsLayout]; }
- (void)paint {
    self.backgroundColor = self.highlighted || _lit ? L.btnDown : _strong && self.enabled ? L.accent : _plain ? UIColor.clearColor : L.btn; self.layer.borderColor = _plain ? UIColor.clearColor.CGColor : L.btnLine.CGColor; _label.textColor = self.enabled ? L.text : L.dim;
    if (S.glass) {
        const CGFloat w = L.dark ? 1 : 0; self.layer.cornerRadius = 19; self.layer.borderWidth = 0.5; self.layer.borderColor = _plain ? UIColor.clearColor.CGColor : [UIColor colorWithWhite:w alpha:0.2].CGColor;
        self.backgroundColor = self.highlighted || _lit ? [UIColor colorWithWhite:w alpha:0.3] : _strong && self.enabled ? [L.accent colorWithAlphaComponent:0.75] : _plain ? UIColor.clearColor : [UIColor colorWithWhite:w alpha:0.11];
    }
    if (self.enabled) self.accessibilityTraits &= ~UIAccessibilityTraitNotEnabled; else self.accessibilityTraits |= UIAccessibilityTraitNotEnabled;
}
- (void)setHighlighted:(BOOL)h { [super setHighlighted:h]; [self paint]; }
- (void)setEnabled:(BOOL)e { [super setEnabled:e]; [self paint]; }
- (void)setLit:(BOOL)l { _lit = l; [self paint]; }
- (void)setStrong:(BOOL)s { _strong = s; [self paint]; }
- (void)setPlain:(BOOL)p { _plain = p; [self paint]; }
- (CGSize)sizeThatFits:(CGSize)s { const CGSize t = [_label sizeThatFits:s]; return CGSizeMake(ceil(t.width) + 24 + (_arrow ? 14 : 0), 38); }
- (void)layoutSubviews { [super layoutSubviews]; _label.frame = CGRectInset(self.bounds, 8, 2); if (_arrow) { CGRect f = _label.frame; f.size.width -= 12; _label.frame = f; } }
@end

@implementation Combo { NSArray<NSString *> *_items; ToInt _to; NSString *_name; UILabel *_mark; }
- (instancetype)initWith:(NSString *)name items:(NSArray<NSString *> *)items at:(int)at act:(ToInt)a {
    if ((self = [super initWith:items[(NSUInteger)MAX(0, MIN((int)items.count - 1, at))] act:nil])) {
        _items = items; _to = [a copy]; _name = name; self.arrow = YES; self.accessibilityLabel = [NSString stringWithFormat:@"%@: %@", name, self.title]; _mark = text(@"\u25BE"); _mark.textColor = L.dim; [self addSubview:_mark];
        __weak Combo *me = self;
        self.act = ^{ Combo *c = me; if (c) choose(c, c->_name, c->_items, ^(int i) { Combo *d = me; if (!d || i < 0) return; d.title = d->_items[(NSUInteger)i]; d.accessibilityLabel = [NSString stringWithFormat:@"%@: %@", d->_name, d.title]; d->_to(i); }); };
    }
    return self;
}
- (void)layoutSubviews { [super layoutSubviews]; _mark.frame = CGRectMake(self.bounds.size.width - 18, 0, 16, self.bounds.size.height); }
@end

@implementation Check { UILabel *_label; ToInt _to; }
- (instancetype)initWith:(NSString *)title on:(BOOL)on round:(BOOL)round act:(ToInt)a {
    if ((self = [super initWithFrame:CGRectZero])) {
        _on = on; _round = round; _to = [a copy]; _label = text(title); [self addSubview:_label]; self.opaque = NO; self.backgroundColor = UIColor.clearColor; self.contentMode = UIViewContentModeRedraw; self.isAccessibilityElement = YES; self.accessibilityLabel = title; [self say];
        [self addTarget:self action:@selector(hit) forControlEvents:UIControlEventTouchUpInside];
    }
    return self;
}
- (void)say { self.accessibilityTraits = UIAccessibilityTraitButton | (_on ? UIAccessibilityTraitSelected : 0); }
- (void)setOn:(BOOL)on { _on = on; [self say]; [self setNeedsDisplay]; }
- (void)setHighlighted:(BOOL)h { [super setHighlighted:h]; [self setNeedsDisplay]; }
- (void)hit { if (_round && _on) return; self.on = _round ? YES : !_on; if (_to) _to(_on ? 1 : 0); }
- (BOOL)accessibilityActivate { [self hit]; return YES; }
- (CGSize)sizeThatFits:(CGSize)s { const CGSize t = [_label sizeThatFits:CGSizeMake(MAX(20, s.width - 30), CGFLOAT_MAX)]; return CGSizeMake(MIN(s.width, ceil(t.width) + 30), MAX(36, ceil(t.height) + 10)); }
- (void)layoutSubviews { [super layoutSubviews]; _label.frame = CGRectMake(30, 0, self.bounds.size.width - 30, self.bounds.size.height); }
- (void)drawRect:(CGRect)r {
    const CGRect b = CGRectMake(1, round((self.bounds.size.height - 20) / 2), 20, 20); UIBezierPath *p = _round ? [UIBezierPath bezierPathWithOvalInRect:b] : [UIBezierPath bezierPathWithRect:b];
    [(self.highlighted ? L.btnDown : _on && !_round ? L.accent : L.field) setFill]; [p fill]; [(_on ? L.accent : L.fieldLine) setStroke]; p.lineWidth = 1.5; [p stroke]; if (!_on) return;
    if (_round) { [L.accent setFill]; [[UIBezierPath bezierPathWithOvalInRect:CGRectInset(b, 5, 5)] fill]; return; }
    UIBezierPath *t = [UIBezierPath new]; [t moveToPoint:CGPointMake(b.origin.x + 4.5, b.origin.y + 10.5)]; [t addLineToPoint:CGPointMake(b.origin.x + 8.5, b.origin.y + 14.5)]; [t addLineToPoint:CGPointMake(b.origin.x + 15.5, b.origin.y + 6)]; t.lineWidth = 2; [(L.dark ? UIColor.blackColor : UIColor.whiteColor) setStroke]; [t stroke];
}
@end

@implementation Bar
- (instancetype)initWith:(int)most value:(int)v name:(NSString *)name changed:(ToInt)c {
    if ((self = [super initWithFrame:CGRectZero])) {
        self.maximumValue = most; self.value = v; self.accessibilityLabel = name; _changed = [c copy]; self.minimumTrackTintColor = L.accent; self.maximumTrackTintColor = L.line;
        [self addTarget:self action:@selector(move) forControlEvents:UIControlEventValueChanged]; [self addTarget:self action:@selector(let) forControlEvents:UIControlEventTouchUpInside | UIControlEventTouchUpOutside | UIControlEventTouchCancel];
    }
    return self;
}
- (void)move { if (_changed) _changed((int)lroundf(self.value)); if (!self.tracking && _released) _released((int)lroundf(self.value)); }      // (not tracking: VoiceOver)
- (void)let { if (_released) _released((int)lroundf(self.value)); }
- (CGSize)sizeThatFits:(CGSize)s { return CGSizeMake(s.width, 40); }
@end

@implementation Num { double _v, _lo, _hi; ToNum _to; }
- (instancetype)initWith:(double)v low:(double)lo high:(double)hi act:(ToNum)a {
    if ((self = [super initWithFrame:CGRectZero])) {
        _v = v; _lo = lo; _hi = hi; _to = [a copy]; self.delegate = self; self.text = ns(decimal(v, 4)); self.textColor = L.text; self.backgroundColor = L.field; self.layer.borderColor = L.fieldLine.CGColor; self.layer.borderWidth = 1; self.font = [UIFont systemFontOfSize:15];
        self.textAlignment = NSTextAlignmentCenter; self.keyboardType = UIKeyboardTypeNumbersAndPunctuation; self.returnKeyType = UIReturnKeyDone; self.autocorrectionType = UITextAutocorrectionTypeNo; self.keyboardAppearance = L.dark ? UIKeyboardAppearanceDark : UIKeyboardAppearanceLight;
    }
    return self;
}
- (BOOL)textFieldShouldReturn:(UITextField *)t { [t resignFirstResponder]; return NO; }
- (void)textFieldDidBeginEditing:(UITextField *)t { dispatch_async(dispatch_get_main_queue(), ^{ [t selectAll:nil]; }); }
- (void)textFieldDidEndEditing:(UITextField *)t {
    if (_done) { _done(); return; }
    NSScanner *s = [NSScanner scannerWithString:[t.text stringByReplacingOccurrencesOfString:@"," withString:@"."]]; double x = 0;
    if ([s scanDouble:&x] && std::isfinite(x)) _v = MAX(_lo, MIN(_hi, x));
    t.text = ns(decimal(_v, 4)); if (_to) _to(_v);
}
- (CGSize)sizeThatFits:(CGSize)s { return CGSizeMake(76, 34); }
@end

@implementation Edit { void (^_to)(NSString *); }
- (instancetype)initWith:(NSString *)s hint:(NSString *)hint act:(void (^)(NSString *))a {
    if ((self = [super initWithFrame:CGRectZero])) {
        _to = [a copy]; self.delegate = self; self.text = s; self.textColor = L.text; self.backgroundColor = L.field; self.layer.borderColor = L.fieldLine.CGColor; self.layer.borderWidth = 1; self.font = [UIFont systemFontOfSize:15]; self.attributedPlaceholder = [[NSAttributedString alloc] initWithString:hint attributes:@{ NSForegroundColorAttributeName: L.dim }];
        self.returnKeyType = UIReturnKeyDone; self.autocorrectionType = UITextAutocorrectionTypeNo; self.autocapitalizationType = UITextAutocapitalizationTypeNone; self.leftView = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 8, 1)]; self.leftViewMode = UITextFieldViewModeAlways; self.clearButtonMode = UITextFieldViewModeWhileEditing; [self addTarget:self action:@selector(typed) forControlEvents:UIControlEventEditingChanged];
    }
    return self;
}
- (void)typed { if (_to) _to(self.text ?: @""); }
- (BOOL)textFieldShouldReturn:(UITextField *)t { [t resignFirstResponder]; return NO; }
- (CGSize)sizeThatFits:(CGSize)s { return CGSizeMake(s.width, 36); }
@end

@implementation Pane { UIView *_v; CGFloat _h; }
- (instancetype)initWith:(UIView *)v height:(CGFloat)h { if ((self = [super initWithFrame:CGRectZero])) { _v = v; _h = h; [self addSubview:v]; } return self; }
- (CGSize)sizeThatFits:(CGSize)s { return CGSizeMake(s.width, _h); }
- (void)layoutSubviews { [super layoutSubviews]; _v.frame = self.bounds; }
@end

@implementation Tall { Bar *_bar; }
- (instancetype)initWith:(int)most value:(int)v name:(NSString *)name changed:(ToInt)c { if ((self = [super initWithFrame:CGRectZero])) { _bar = [[Bar alloc] initWith:most value:v name:name changed:c]; _bar.transform = CGAffineTransformMakeRotation(-M_PI_2); [self addSubview:_bar]; } return self; }
- (CGSize)sizeThatFits:(CGSize)s { return CGSizeMake(s.width, 170); }
- (void)layoutSubviews { [super layoutSubviews]; const CGSize s = self.bounds.size; _bar.bounds = CGRectMake(0, 0, s.height, MIN(s.width, 40)); _bar.center = CGPointMake(s.width / 2, s.height / 2); }
@end

UILabel *text(NSString *s) { UILabel *l = [UILabel new]; l.text = s; l.textColor = L.text; l.font = [UIFont systemFontOfSize:15]; l.numberOfLines = 0; return l; }
UILabel *note(NSString *s) { UILabel *l = text(s); l.textColor = L.dim; l.font = [UIFont systemFontOfSize:13]; return l; }
UIViewController *front(void) { UIViewController *c = UIApplication.sharedApplication.delegate.window.rootViewController; while (c.presentedViewController && !c.presentedViewController.isBeingDismissed) c = c.presentedViewController; return c; }
void choose(UIView *at, NSString *title, NSArray<NSString *> *items, ToInt a) {
    UIAlertController *c = [UIAlertController alertControllerWithTitle:title message:nil preferredStyle:UIAlertControllerStyleActionSheet];
    for (NSUInteger i = 0; i < items.count; i++) [c addAction:[UIAlertAction actionWithTitle:items[i] style:UIAlertActionStyleDefault handler:^(UIAlertAction *x) { a((int)i); }]];
    [c addAction:[UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:^(UIAlertAction *x) { a(-1); }]];
    c.popoverPresentationController.sourceView = at; c.popoverPresentationController.sourceRect = at.bounds; [front() presentViewController:c animated:YES completion:nil];
}
void tell(NSString *title, NSString *message) {
    UIAlertController *c = [UIAlertController alertControllerWithTitle:title message:message preferredStyle:UIAlertControllerStyleAlert]; [c addAction:[UIAlertAction actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:nil]]; [front() presentViewController:c animated:YES completion:nil];
}

// ------------------------------------------------------------------ choosing files

UIDocumentPickerViewController *filePicker(NSString *type, BOOL more, id<UIDocumentPickerDelegate> to) {
    // (always a copy of the file, which any app may have: its own place is often closed to apps that were not installed by the App Store. A whole folder is never handed over as a copy)
    const BOOL folder = [type isEqualToString:@"public.folder"]; UIDocumentPickerViewController *p = nil;
    if (@available(iOS 14.0, *)) {
        Class c = NSClassFromString(@"UTType"); NSMutableArray *kinds = [NSMutableArray new];
        for (NSString *s in folder ? @[ type ] : @[ @"public.item", @"public.data" ]) { id t = [c respondsToSelector:@selector(typeWithIdentifier:)] ? [c performSelector:@selector(typeWithIdentifier:) withObject:s] : nil; if (t) [kinds addObject:t]; }
        if (kinds.count) p = [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:kinds asCopy:!folder];
    }
    if (!p) p = [[UIDocumentPickerViewController alloc] initWithDocumentTypes:folder ? @[ type ] : @[ @"public.item", @"public.data" ] inMode:folder ? UIDocumentPickerModeOpen : UIDocumentPickerModeImport];
    p.delegate = to; if (@available(iOS 11.0, *)) p.allowsMultipleSelection = more; return p;
}
void dropCopy(NSURL *u) {
    char a[PATH_MAX], b[PATH_MAX]; if (!realpath(u.fileSystemRepresentation, a) || !realpath(NSTemporaryDirectory().fileSystemRepresentation, b)) return;
    const size_t n = strlen(b); if (n > 1 && !strncmp(a, b, n)) unlink(a);
}
