// PFAviz++'s window: menus, playback toolbar, position bar and the picture.
#import "UI.h"
#include "../core/Painter.h"

/// The picture, drawn with OpenGL ES.
@interface Picture : UIView
@property(nonatomic) double fps, gpu;       // (gpu: the share of the time the graphics chip is at work for these pictures, in percent)
/// How much finer the picture is drawn just now than it is shown.
- (double)finer;
/// The picture behind the 3D view is another now.
- (void)photo;
/// Points to pixels of the picture.
@property(nonatomic) CGFloat scale;
- (void)song:(std::shared_ptr<Song>)s;
- (void)setClock:(std::function<int64_t()>)c;
- (void)setAfter:(Act)a;
/// Drawn again and again, or once.
- (void)running:(BOOL)on;
- (void)redraw;
/// Draws the song's fullest moments unseen, so nothing has to be made ready while it plays.
- (void)warm;
/// Around the graphs, in points; empty without them.
- (CGRect)graphs;
- (void)away:(BOOL)away;
- (int)screenRate;
- (const std::vector<Graphs::Text> &)texts;
@end

@class Screen;
/// The semitone and pitch controls: in a window of their own from the player, and in Preferences > Audio.
@interface PitchView : Column
- (instancetype)initWithScreen:(Screen *)s;
@end
@interface Screen : UIViewController
- (void)openURL:(NSURL *)u;
/// A setting that is seen, heard, or needs the sound started anew has changed.
- (void)seen;
- (void)heard:(BOOL)restart;
- (void)rebuild;
- (void)photo;
- (void)choosePhoto:(UIView *)at;
- (double)finer;
- (void)closePrefs;
- (void)away:(BOOL)away;
/// Gives back what memory the open song can do without.
- (void)less;
- (int)screenRate;
- (void)addFonts;
- (void)command:(int)c;
- (void)leaveFull;
/// Plays a chord with the synthesizer as it is set.
- (void)test;
- (void)pauseNow;
- (std::shared_ptr<Song>)song;
/// Bytes of the open song in the page file; -1 without a song.
- (int64_t)paged;
/// How many art notes were left out of the open song's sound; -1: none is open.
- (int64_t)artsLeft;
@end

@interface PrefsPage : UIView
/// omni: OmniMIDI's two pages (7 its lists, 8 its settings) instead of the Player's.
- (instancetype)initWith:(Screen *)s omni:(BOOL)omni;
- (void)tab:(int)n;
/// Measures how fast the processor and the graphics chip make the open song's sound.
- (void)compare;
@property(nonatomic, readonly) int now;
/// Takes on the look that is set now.
- (void)look;
/// Whether the page is better with the picture beside it.
- (BOOL)beside;
@property(nonatomic) BOOL restart, theme;
@end
void saveSettings(void);
/// This app's memory, in bytes; and how much more iPadOS gives it (before iOS 13, which doesn't say: what is left of half of the device's).
int64_t ownMemory(void);
int64_t leftMemory(void);
/// Sets how much of it notes and soundfonts may take: anew before each song, for that is not the same on every iPad, nor in every version of iPadOS.
void budgets(void);
/// Writes down what the app is at (nil: nothing that matters), so that the next start can tell if iPadOS ended it in the middle of that.
void busy(NSString *what);
/// What was written down and never taken back, in words for the user; nil: all was well.
NSString *endedAt(void);
/// The crash log (Crash.mm): from the start on crashes are written down; gives what to say if the app crashed or was ended last time, or nil.
NSString *crashWatch(void);
/// What the app is at, such as the song; and whether it is in front, with what is known now.
void crashNote(NSString *what); void crashMark(BOOL front);
/// All of the log, or nil; and its file.
NSString *crashLog(void); NSURL *crashFile(void);
/// What the loading window shows; status: said instead of the stage's name.
@interface LoadPic : UIView
- (instancetype)initWith:(std::shared_ptr<Loading>)l title:(NSString *)t;
@property(nonatomic, copy) NSString *status;
@end
/// A see-through black cover with a box in its middle.
@interface Cover : UIView
- (instancetype)initWith:(Column *)c width:(CGFloat)w;
@end
