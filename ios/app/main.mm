#import "Fonts.h"
#import "Home.h"
#include <pthread/qos.h>

void metalChip();
@interface App : UIResponder <UIApplicationDelegate>
@property(nonatomic, strong) UIWindow *window;
@end
@implementation App { Home *_home; Screen *_screen; NSString *_ended; }
- (BOOL)application:(UIApplication *)a didFinishLaunchingWithOptions:(NSDictionary *)o {
    NSString *crashed = crashWatch(); NSFileManager *m = NSFileManager.defaultManager; NSString *t = NSTemporaryDirectory(); for (NSString *f in [m contentsOfDirectoryAtPath:t error:nil]) if ([f hasPrefix:@"song"] || [f hasPrefix:@"notes"]) [m removeItemAtPath:[t stringByAppendingPathComponent:f] error:nil];
    Crew::begin = [](bool calm) { pthread_set_qos_class_self_np(calm ? QOS_CLASS_USER_INITIATED : QOS_CLASS_USER_INTERACTIVE, 0); };
    _ended = endedAt(); if (crashed) _ended = _ended ? [_ended stringByAppendingString:@"\n\nMore is in Help > Crash log."] : crashed; budgets(); metalChip();
    S.load([NSUserDefaults.standardUserDefaults stringForKey:@"settings"].UTF8String ?: ""); setLook(S.lightTheme); Fonts::start();
    Song::paging = S.paging; _home = [Home new]; _screen = _home.player; self.window = [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds]; self.window.rootViewController = _home; [self.window makeKeyAndVisible];
    // (for the test run in the simulator: opens the demo song, then a page of the menus)
    NSArray<NSString *> *g = NSProcessInfo.processInfo.arguments; const bool test = [[g componentsJoinedByString:@" "] containsString:@"--command="]; NSString *ended = test ? nil : self->_ended; if (ended) dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)1e9), dispatch_get_main_queue(), ^{ tell(@"Closed last time", ended); });
    for (NSString *x in g) if ([x hasPrefix:@"--command="]) { const int c = [x substringFromIndex:10].intValue; dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(c == 1 ? 0.5e9 : 6e9)), dispatch_get_main_queue(), ^{ if (c >= 500 && c < 600) [self->_home show:(c - 500) / 10 page:c % 10]; else [self->_screen command:c]; }); }
    crashMark(YES); [NSTimer scheduledTimerWithTimeInterval:5 repeats:YES block:^(NSTimer *t) { if (a.applicationState == UIApplicationStateActive) crashMark(YES); }];
    return YES;
}
- (BOOL)application:(UIApplication *)a openURL:(NSURL *)u options:(NSDictionary<UIApplicationOpenURLOptionsKey, id> *)o { [_home dismissViewControllerAnimated:NO completion:nil]; [_screen openURL:u]; return YES; }
- (void)applicationWillResignActive:(UIApplication *)a { saveSettings(); }
- (void)applicationDidEnterBackground:(UIApplication *)a { [_screen away:YES]; busy(nil); crashMark(NO); }
- (void)applicationWillTerminate:(UIApplication *)a { busy(nil); crashMark(NO); }
- (void)applicationDidReceiveMemoryWarning:(UIApplication *)a { SoundBank::budget = SoundBank::budget / 2; [_screen less]; }
- (void)applicationWillEnterForeground:(UIApplication *)a { [_screen away:NO]; crashMark(YES); }
@end
int main(int argc, char **argv) { @autoreleasepool { return UIApplicationMain(argc, argv, nil, NSStringFromClass(App.class)); } }
