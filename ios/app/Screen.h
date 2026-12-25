// PFAviz++'s window: menus, playback toolbar, position bar and the picture.
#import "UI.h"
#include "../core/Painter.h"

/// The picture, drawn with OpenGL ES.
@interface Picture : UIView
@property(nonatomic) double fps;
/// Points to pixels of the picture.
@property(nonatomic) CGFloat scale;
- (void)song:(std::shared_ptr<Song>)s;
- (void)setClock:(std::function<int64_t()>)c;
- (void)setAfter:(Act)a;
/// Drawn again and again, or once.
- (void)running:(BOOL)on;
- (void)redraw;
- (void)away:(BOOL)away;
- (int)screenRate;
- (const std::vector<Graphs::Text> &)texts;
@end

@interface Screen : UIViewController
- (void)openURL:(NSURL *)u;
/// A setting that is seen, heard, or needs the sound started anew has changed.
- (void)seen;
- (void)heard:(BOOL)restart;
- (void)rebuild;
- (void)closePrefs;
- (void)away:(BOOL)away;
- (int)screenRate;
- (void)addFonts;
- (void)command:(int)c;
@end

@interface PrefsPage : UIView
- (instancetype)initWith:(Screen *)s;
- (void)tab:(int)n;
/// Whether the page is better with the picture beside it.
- (BOOL)beside;
@property(nonatomic) BOOL restart, theme;
@end
void saveSettings(void);
/// A see-through black cover with a box in its middle.
@interface Cover : UIView
- (instancetype)initWith:(Column *)c width:(CGFloat)w;
@end
