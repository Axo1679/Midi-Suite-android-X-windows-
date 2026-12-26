#import "Home.h"

static __weak Home *HOME;
@implementation Home { UIView *_bar; NSMutableArray<UIButton *> *_tabs; PrefsPage *_omni; CombinerPage *_combiner; BOOL _full; int _omniPage; }
+ (Home *)now { return HOME; }
- (instancetype)init { if ((self = [super init])) { HOME = self; _player = [Screen new]; _omniPage = 7; } return self; }
- (void)viewDidLoad {
    [super viewDidLoad]; self.view.backgroundColor = rgb(0x141414); [self addChildViewController:_player]; [self.view addSubview:_player.view]; [_player didMoveToParentViewController:self];
    _bar = [UIView new]; _bar.backgroundColor = rgb(0x141414); [self.view addSubview:_bar]; _tabs = [NSMutableArray new]; NSArray<NSString *> *names = @[ @"Player", @"Soundfont Combiner", @"OmniMIDI" ];
    for (int i = 0; i < 3; i++) { UIButton *b = [UIButton buttonWithType:UIButtonTypeCustom]; b.tag = i; b.titleLabel.font = [UIFont systemFontOfSize:14]; b.titleLabel.adjustsFontSizeToFitWidth = YES; [b setTitle:names[(NSUInteger)i] forState:UIControlStateNormal]; [b addTarget:self action:@selector(tapped:) forControlEvents:UIControlEventTouchUpInside]; [_bar addSubview:b]; [_tabs addObject:b]; }
    [self mark];
}
- (void)mark { for (int i = 0; i < 3; i++) { UIButton *b = _tabs[(NSUInteger)i]; const bool on = i == _shown; [b setTitleColor:on ? UIColor.whiteColor : rgb(0x9A9A9A) forState:UIControlStateNormal]; b.backgroundColor = on ? rgb(0x2E2E2E) : UIColor.clearColor; b.accessibilityTraits = UIAccessibilityTraitButton | (on ? UIAccessibilityTraitSelected : 0); } }
- (void)tapped:(UIButton *)b { [self show:(int)b.tag page:-1]; }
- (void)show:(int)n page:(int)page {
    if (n < 0 || n > 2) return;
    [self.view endEditing:YES]; if (_full) [_player leaveFull]; _shown = n; saveSettings(); [self mark];
    if (n == 0) { setLook(S.lightTheme); [_player seen]; [_player becomeFirstResponder]; }
    else if (n == 1) { setCombinerLook(); if (!_combiner) { _combiner = [CombinerPage new]; [self.view insertSubview:_combiner belowSubview:_bar]; } if (page >= 0) [_combiner page:page]; else [_combiner build]; }
    else { setOmniLook(); if (!_omni) { _omni = [[PrefsPage alloc] initWith:_player omni:YES]; [self.view insertSubview:_omni belowSubview:_bar]; } if (page >= 0) _omniPage = 7 + MIN(1, page); else if (_omni.now >= 7) _omniPage = _omni.now; _omni.hidden = NO; [_omni look]; [_omni tab:_omniPage]; }
    _player.view.hidden = n != 0; _combiner.hidden = n != 1; _omni.hidden = n != 2; self.view.backgroundColor = n == 0 ? rgb(0x141414) : look().bg; [self setNeedsStatusBarAppearanceUpdate]; if (@available(iOS 11.0, *)) [self setNeedsUpdateOfHomeIndicatorAutoHidden]; [self.view setNeedsLayout];
}
- (void)full:(BOOL)f { _full = f; [self setNeedsStatusBarAppearanceUpdate]; if (@available(iOS 11.0, *)) [self setNeedsUpdateOfHomeIndicatorAutoHidden]; [self.view setNeedsLayout]; }
- (UIViewController *)childViewControllerForStatusBarHidden { return _shown == 0 ? _player : nil; }
- (UIViewController *)childViewControllerForStatusBarStyle { return _shown == 0 ? _player : nil; }
- (UIViewController *)childViewControllerForHomeIndicatorAutoHidden { return _shown == 0 ? _player : nil; }
- (UIStatusBarStyle)preferredStatusBarStyle { if (_shown != 2) return UIStatusBarStyleLightContent; if (@available(iOS 13.0, *)) return UIStatusBarStyleDarkContent; return UIStatusBarStyleDefault; }
- (void)viewSafeAreaInsetsDidChange { [super viewSafeAreaInsetsDidChange]; [self.view setNeedsLayout]; }
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews]; const CGRect all = self.view.bounds; UIEdgeInsets e = UIEdgeInsetsZero; CGFloat top = 0; if (@available(iOS 11.0, *)) e = self.view.safeAreaInsets; else { e.top = self.topLayoutGuide.length; top = _full ? 0 : e.top; }     // (before iOS 11 the Player does not know of the status bar)
    const CGFloat h = _full ? 0 : 46 + e.bottom, low = all.size.height - h; _bar.hidden = _full; _bar.frame = CGRectMake(0, low, all.size.width, h); _player.view.frame = CGRectMake(0, top, all.size.width, low - top);
    const CGRect in = CGRectMake(e.left, e.top, all.size.width - e.left - e.right, MAX(1, low - e.top)); _combiner.frame = in; _omni.frame = in;
    const CGFloat w = in.size.width / 3; for (int i = 0; i < 3; i++) _tabs[(NSUInteger)i].frame = CGRectMake(e.left + round(w * i), 0, round(w * (i + 1)) - round(w * i), 46);
}
@end
