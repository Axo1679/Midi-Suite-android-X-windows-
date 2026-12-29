// The crash log: "Crash log.txt" in the app's folder (Files > On My iPad > MIDI Suite), and in Help > Crash log. While the app dies only the little that is allowed then is written down, into a file
// that is open already; the next start puts it into words, with what the app was at. Where iPadOS itself ended the app nothing of it runs any more: then the mark that it was in front is still there.
#import "Fonts.h"
#import "Home.h"
#include <cxxabi.h>
#include <execinfo.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/utsname.h>
#include <unistd.h>

static int raw = -1; static volatile sig_atomic_t dying = 0; static std::terminate_handler before = nullptr; static NSUncaughtExceptionHandler *others = nullptr;
static const int SIGNALS[] = { SIGABRT, SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTRAP };
static NSString *kept(NSString *name) { return [[NSSearchPathForDirectoriesInDomains(NSCachesDirectory, NSUserDomainMask, YES) firstObject] stringByAppendingPathComponent:name]; }
static NSString *logFile(void) { return [NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject stringByAppendingPathComponent:@"Crash log.txt"]; }
static NSString *read(NSString *f) { NSData *d = [NSData dataWithContentsOfFile:f]; if (!d.length) return @""; std::string s((const char *)d.bytes, d.length); for (char &c : s) if ((unsigned char)c > 126 || (c < 32 && c != '\n')) c = '?'; return @(s.c_str()); }

// ------------------------------------------------------------------ while it dies

static void put(const char *s) { size_t n = 0; while (s[n]) n++; if (raw >= 0 && write(raw, s, n) < 0) return; }
static void number(uint64_t v, int base) { char b[24]; int i = 23; b[i] = 0; do { b[--i] = "0123456789abcdef"[v % (uint64_t)base]; v /= (uint64_t)base; } while (v && i); put(b + i); }
static void ended(int s, siginfo_t *i, void *) {
    if (!dying) {
        dying = 1; put("signal "); number((uint64_t)s, 10); put(" at 0x"); number(i ? (uint64_t)(uintptr_t)i->si_addr : 0, 16); put("\n");
        void *at[64]; const int n = backtrace(at, 64); if (raw >= 0) { backtrace_symbols_fd(at, n, raw); fsync(raw); }
    }
    signal(s, SIG_DFL); raise(s);       // (so that iPadOS keeps its own report too)
}
static void thrown(NSException *e) {
    if (!dying) { put("exception "); put(e.name.UTF8String ?: "?"); put(": "); put(e.reason.UTF8String ?: "?"); put("\n"); for (NSString *s in e.callStackSymbols) { put(s.UTF8String ?: "?"); put("\n"); } if (raw >= 0) fsync(raw); dying = 1; }
    if (others) others(e);
}
static void uncaught() {
    if (!dying) if (std::exception_ptr p = std::current_exception()) { try { std::rethrow_exception(p); } catch (const std::exception &e) { put("error "); put(typeid(e).name()); put(": "); put(e.what()); put("\n"); } catch (NSException *) { /* told by thrown */ } catch (...) { put("error of an unknown kind\n"); } }
    if (before) before(); abort();
}

// ------------------------------------------------------------------ what it is at

static NSString *doing = @""; static BOOL inFront = YES;
void crashNote(NSString *what) { doing = [what copy] ?: @""; crashMark(inFront); }
void crashMark(BOOL front) {
    inFront = front; if (raw < 0) return; if (!front) { [NSFileManager.defaultManager removeItemAtPath:kept(@"in-front.txt") error:nil]; return; }
    const Settings &s = S; NSString *view = !s.trail.on ? s.view.falling ? s.view.neon ? @"Synthesia view, neon" : @"Synthesia view, classic" : @"PFA view" : Both::way(s) == Both::OFF ? @"3D view" : s.view.falling ? @"Synthesia and 3D view" : @"PFA and 3D view";
    NSString *t = [NSString stringWithFormat:@"%@\n%@\n%@, SSAA %d, picture by the %@, sound by the %@, %d voices, page file %d, sound %@\n%lld MB used, %lld MB more allowed\n", NSDate.date, doing, view, s.trail.on ? s.ssTrail : s.ssPfa, s.cpuDraw ? @"CPU" : @"GPU", s.synth.gpu ? @"GPU" : @"CPU", s.synth.voices, s.paging, s.whole ? @"made whole first" : s.prerender ? @"made ahead" : @"live", (long long)(ownMemory() >> 20), (long long)(leftMemory() >> 20)];
    [t writeToFile:kept(@"in-front.txt") atomically:YES encoding:NSUTF8StringEncoding error:nil];
}

// ------------------------------------------------------------------ at the next start

/// Names as they are written in the program.
static std::string plain(const std::string &l) {
    std::string o; for (size_t i = 0; i < l.size();) { size_t e = i; while (e < l.size() && l[e] != ' ') e++; std::string w = l.substr(i, e - i); if (w.size() > 3 && (!w.compare(0, 2, "_Z") || !w.compare(0, 3, "__Z"))) { int bad = 1; char *n = abi::__cxa_demangle(w.c_str() + (w[1] == '_'), nullptr, nullptr, &bad); if (!bad && n) w = n; free(n); } o += w; while (e < l.size() && l[e] == ' ') { o += ' '; e++; } i = e; } return o;
}
static NSString *meaning(int s) {
    switch (s) { case SIGSEGV: case SIGBUS: return @"it reached for memory that isn't there"; case SIGABRT: return @"it stopped itself after an error"; case SIGILL: case SIGTRAP: return @"it came to something that must not happen"; case SIGFPE: return @"a wrong calculation"; default: return @"unknown"; }
}
NSString *crashWatch(void) {
    NSFileManager *m = NSFileManager.defaultManager; NSString *told = read(kept(@"crash.txt")), *was = read(kept(@"in-front.txt")), *say = nil; NSDate *when = [m attributesOfItemAtPath:kept(told.length ? @"crash.txt" : @"in-front.txt") error:nil][NSFileModificationDate] ?: NSDate.date;
    if (told.length || was.length) {
        struct utsname u; uname(&u); NSMutableString *t = [NSMutableString new]; NSDateFormatter *d = [NSDateFormatter new]; d.dateFormat = @"yyyy-MM-dd HH:mm:ss"; NSDictionary *info = NSBundle.mainBundle.infoDictionary;
        [t appendFormat:@"==== %@ ====\nMIDI Suite %@ (%@), %s, %@ %@%@\n", [d stringFromDate:when], info[@"CFBundleShortVersionString"], info[@"CFBundleVersion"], u.machine, UIDevice.currentDevice.systemName, UIDevice.currentDevice.systemVersion, [NSUserDefaults respondsToSelector:NSSelectorFromString(@"lcGuestAppId")] ? @", in LiveContainer" : @""];
        int s = 0; const std::string r = told.UTF8String; const size_t at = r.find("signal "); if (at != std::string::npos) s = atoi(r.c_str() + at + 7);
        if (told.length) { [t appendFormat:@"The app crashed%@.\n", s ? [NSString stringWithFormat:@": %@ (signal %d)", meaning(s), s] : @""]; say = @"MIDI Suite crashed last time."; }
        else { [t appendString:@"iPadOS ended the app while it was in front. No error in the app itself was seen: most often it needed more memory than iPadOS gives it, or it did not answer for too long.\n"]; say = @"iPadOS ended MIDI Suite last time, most often because it needed too much memory."; }
        if (was.length) [t appendFormat:@"\nIt was at (time, song, settings, memory):\n%@", was]; if (told.length) { [t appendString:@"\nWhere in the program:\n"]; size_t a = 0; while (a < r.size()) { size_t e = r.find('\n', a); if (e == std::string::npos) e = r.size(); [t appendFormat:@"%@\n", @(plain(r.substr(a, e - a)).c_str()) ?: @"?"]; a = e + 1; } }
        [t appendString:@"\n"]; NSString *old = [NSString stringWithContentsOfFile:logFile() encoding:NSUTF8StringEncoding error:nil] ?: @""; if (old.length > 200000) old = [old substringToIndex:200000]; [[t stringByAppendingString:old] writeToFile:logFile() atomically:YES encoding:NSUTF8StringEncoding error:nil];
        say = [say stringByAppendingString:@" What is known about it is in \"Crash log.txt\": Help > Crash log, or the Files app, On My iPad > MIDI Suite."];
    }
    [m removeItemAtPath:kept(@"in-front.txt") error:nil]; [m createDirectoryAtPath:kept(@"") withIntermediateDirectories:YES attributes:nil error:nil];
    raw = open(kept(@"crash.txt").fileSystemRepresentation, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    void *first[4]; backtrace(first, 4);       // (it gets what it needs ready the first time)
    others = NSGetUncaughtExceptionHandler(); NSSetUncaughtExceptionHandler(&thrown); before = std::set_terminate(uncaught);
    static char room[65536]; stack_t k = {}; k.ss_sp = room; k.ss_size = sizeof room; sigaltstack(&k, nullptr);
    struct sigaction a = {}; a.sa_sigaction = ended; a.sa_flags = SA_SIGINFO | SA_ONSTACK; sigemptyset(&a.sa_mask); for (int s : SIGNALS) sigaction(s, &a, nullptr);
    return say;
}
NSString *crashLog(void) { return [NSString stringWithContentsOfFile:logFile() encoding:NSUTF8StringEncoding error:nil]; }
NSURL *crashFile(void) { return [NSURL fileURLWithPath:logFile()]; }
