// The window: the Player, Soundfont Combiner, OmniMIDI and Memory, and the bar at the bottom to go from one to another.
#import "Screen.h"

@interface Home : UIViewController
@property(nonatomic, readonly) Screen *player;
+ (Home *)now;
/// 0 Player, 1 Soundfont Combiner, 2 OmniMIDI, 3 Memory; page: one of its own, or -1 for the last.
- (void)show:(int)n page:(int)page;
@property(nonatomic, readonly) int shown;
/// The picture over all of the screen, without the bar.
- (void)full:(BOOL)f;
/// Liquid Glass was turned on or off.
- (void)restyle;
@end

/// Mem Reduct's window.
@interface MemoryPage : UIView
- (void)build;
@end
/// Soundfont Combiner's pages.
@interface CombinerPage : UIView
/// 0 Combine, 1 Change bit depth, 2 SF2v2 and, from 3 on, a page of that.
- (void)page:(int)n;
- (void)build;
@end
