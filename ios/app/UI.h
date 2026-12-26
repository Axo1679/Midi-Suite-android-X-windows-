// The app's controls: PFAviz++'s window look, from UIKit's own parts. Sizes come from sizeThatFits: throughout; no storyboards.
#import <UIKit/UIKit.h>
#include "../core/Settings.h"

typedef void (^Act)(void); typedef void (^ToInt)(int); typedef void (^ToNum)(double);
struct Look { UIColor *bg, *text, *dim, *btn, *btnDown, *btnLine, *field, *fieldLine, *accent, *line; bool dark; };
Look &look();
void setLook(bool light);
/// The Combiner's look, and OmniMIDI's.
void setMemoryLook(void); void setCombinerLook(void); void setOmniLook(void);
extern Settings S;
NSString *ns(const std::string &s);
UIColor *rgb(int c);

/// Its parts one under another.
@interface Column : UIView
@property(nonatomic) UIEdgeInsets pad;
- (void)add:(UIView *)v top:(CGFloat)gap;
@end
/// Its parts beside one another: each its own width (0), a given one, or what is left (-1).
@interface Row : UIView
- (void)add:(UIView *)v width:(CGFloat)w;
@end
/// Its parts beside one another, on as many lines as it takes.
@interface Flow : UIView
@property(nonatomic) CGFloat gap;
- (void)add:(UIView *)v width:(CGFloat)w;
@end
/// Groups in one column, or two where there is room.
@interface Columns : UIView
@end
@interface Group : Column
- (instancetype)initWith:(NSString *)title;
@end
@interface Btn : UIControl
@property(nonatomic, copy) Act act;
/// strong: in the accent colour.
@property(nonatomic) BOOL lit, plain, arrow, strong;
@property(nonatomic, copy) NSString *title;
- (instancetype)initWith:(NSString *)title act:(Act)a;
@end
@interface Check : UIControl
@property(nonatomic) BOOL on, round;
- (instancetype)initWith:(NSString *)title on:(BOOL)on round:(BOOL)round act:(ToInt)a;
@end
@interface Bar : UISlider
@property(nonatomic, copy) ToInt changed, released;
- (instancetype)initWith:(int)most value:(int)v name:(NSString *)name changed:(ToInt)c;
@end
@interface Num : UITextField <UITextFieldDelegate>
@property(nonatomic, copy) Act done;
- (instancetype)initWith:(double)v low:(double)lo high:(double)hi act:(ToNum)a;
@end
/// A button with a list of choices.
@interface Combo : Btn
- (instancetype)initWith:(NSString *)name items:(NSArray<NSString *> *)items at:(int)at act:(ToInt)a;
@end
/// A line of text to write in.
@interface Edit : UITextField <UITextFieldDelegate>
- (instancetype)initWith:(NSString *)s hint:(NSString *)hint act:(void (^)(NSString *))a;
@end
/// A view with a height of its own.
@interface Pane : UIView
- (instancetype)initWith:(UIView *)v height:(CGFloat)h;
@end
/// An upright slider.
@interface Tall : UIView
- (instancetype)initWith:(int)most value:(int)v name:(NSString *)name changed:(ToInt)c;
@end
/// Liquid Glass, from iPadOS 26 on, or blurred glass before it: a view to lie behind others.
UIView *glass(CGFloat radius);
/// How much of a page lies under the glass bar at the window's bottom; 0 without it.
CGFloat underBar(void);
UILabel *text(NSString *s);
UILabel *note(NSString *s);
UIViewController *front(void);
/// A list of choices beside a view; -1: none was made.
void choose(UIView *at, NSString *title, NSArray<NSString *> *items, ToInt a);
/// Choosing files of some kind; more: several at once. They are read where they are; but inside another app that runs this one (LiveContainer), or once that was not allowed (filesByCopy), iOS only lets us have copies.
UIDocumentPickerViewController *filePicker(NSString *type, BOOL more, id<UIDocumentPickerDelegate> to);
extern BOOL filesByCopy;
/// Deletes a file if it is such a copy.
void dropCopy(NSURL *u);
void tell(NSString *title, NSString *message);
