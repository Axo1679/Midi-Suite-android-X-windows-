// Makes a video of the open song with the iPad's own encoder: the frames are drawn off the screen, the sound is made beside them by the synthesizer.
#import "Fonts.h"
#import "Home.h"
#import "Video.h"
#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <OpenGLES/EAGL.h>
#include <OpenGLES/ES2/gl.h>
#include <OpenGLES/ES2/glext.h>
#include <condition_variable>
#include <deque>
#include <functional>
#include <thread>
#include <unistd.h>
#include "../core/Arts.h"

static const int RATE = 48000, BLOCK = Synth::MAX_FRAMES / 2;
/// The app goes to the background: no drawing until it is back. (held by the drawing for each frame, and by the app while it is away)
static std::mutex GRAPHICS;
void videoAway(BOOL away) { static BOOL held = NO; if (away == held) return; held = away; if (away) GRAPHICS.lock(); else GRAPHICS.unlock(); }

/// The song's sound from a time on, block by block.
struct VideoSound {
    std::shared_ptr<Song> song; Synth synth; Events ev; Arts arts; const int64_t from; const int least; const bool collapse; std::vector<int> at{ 0 }, msg{ Synth::RESET_GM }, last; int64_t block = 0; float l[BLOCK], r[BLOCK];
    VideoSound(std::shared_ptr<Song> s, const SynthSettings &set, std::shared_ptr<FontList> f, int64_t from, int least, bool collapse, int how) : song(s), synth(set, f), ev(s), arts(s), from(from), least(least), collapse(collapse), last(2048, -1) { arts.how = how; synth.every = how == Arts::OFF; ev.seek(from); }
    void next() {
        const int64_t us = from + block * BLOCK * 1000000 / RATE, to = from + (block + 1) * BLOCK * 1000000 / RATE; block++;
        for (; ev.more(); ev.next()) {
            const int64_t t = ev.time * (int64_t)song->unit; if (t >= to) break;
            const int m = (int)ev.msg; if ((m & 0xF0) == 0x90 && (m >> 16) > 0) { if ((m >> 16) < least) continue; const int k = (m & 15) << 7 | (m >> 8 & 127); if (collapse && last[(size_t)k] == ev.time) continue; last[(size_t)k] = ev.time; }
            if (!arts.takes(ev.track, ev.msg, t / 1000)) continue;
            at.push_back((int)std::max(0.0, std::min(BLOCK - 1.0, (t - us) * 1e-6 * RATE))); msg.push_back(m);
        }
        synth.render(at.data(), msg.data(), (int)at.size(), l, r, BLOCK); at.clear(); msg.clear();
    }
};

std::string compareSynth(std::shared_ptr<Song> song, SynthSettings s, std::shared_ptr<FontList> f, bool collapse) {
    int64_t from = song->firstNoteUs, most = -1; const int64_t all = std::max<int64_t>(1, song->totalUs), span = 4000000; for (int i = 0; i < 400; i++) { const int64_t t = all * i / 400, n = song->passed(t + span) - song->passed(t); if (n > most) { most = n; from = t; } }
    std::string say = "At this song's densest part: "; std::vector<float> made[2]; s.rate = RATE;
    for (int i = 0; i < 2; i++) {
        s.gpu = i == 1; std::unique_ptr<VideoSound> v(new VideoSound(song, s, f, std::max(song->firstNoteUs, from - 1000000), 0, collapse, S.arts)); if (i && !v->synth.onGpu()) return "The GPU can't make the sound here: " + Gpu::problem();
        const double block = (double)BLOCK / RATE; double x = 0; for (; x < 1; x += block) v->next();       // (the notes before it, and the samples)
        const double a = seconds(); for (x = 0; x < 4 && seconds() - a < 5; x += block) { v->next(); made[i].insert(made[i].end(), v->l, v->l + BLOCK); }
        say += (i ? ", GPU " : "CPU ") + decimal(x / (seconds() - a), 1) + "x"; if (i && !v->synth.onGpu()) return "The GPU stopped making the sound: " + Gpu::problem();
    }
    double e = 0, d = 0; for (size_t i = 0; i < std::min(made[0].size(), made[1].size()); i++) { const double p = made[0][i], q = made[1][i]; e += p * p; d += (p - q) * (p - q); }
    return say + " as fast as it plays (more is better)." + (d <= e * 1e-6 ? " They sound the same." : " They don't sound the same here: better use the CPU.");
}

/// The words over the picture: the statistics box (0) or the graphs' (1). Without c: only where they are.
static CGRect words(int part, CGContextRef c, const Settings &s, const Song &song, int64_t t, int w, int h, float density, const Graphs &g) {
    const int lines = s.vidStats ? s.stats & ~(255 << 9) : 0; if (part == 0 ? !lines : !s.graphs.on || g.texts.empty()) return CGRectNull;
    if (c) UIGraphicsPushContext(c); CGRect all = CGRectNull;
    const auto write = [&s, c](NSString *x, CGFloat a, CGFloat y, UIFont *f, UIColor *k, CGFloat d) { if (!c) return; if (s.statShadow) [x drawAtPoint:CGPointMake(a + d, y + d) withAttributes:@{ NSFontAttributeName: f, NSForegroundColorAttributeName: rgb(0x404040) }]; [x drawAtPoint:CGPointMake(a, y) withAttributes:@{ NSFontAttributeName: f, NSForegroundColorAttributeName: k }]; };
    if (part == 0) {
        std::string v[Stats::LINES]; Stats::values(v, song, t, s.vidFps); const CGFloat k = s.statPx * density / 15; UIFont *f = [UIFont systemFontOfSize:15 * k]; NSDictionary *a = @{ NSFontAttributeName: f }; CGFloat most = 0; int n = 0;
        for (int i = 0; i < Stats::LINES; i++) if (lines >> i & 1) { n++; most = MAX(most, [@(Stats::LABELS[i]) sizeWithAttributes:a].width + [ns(v[i]) sizeWithAttributes:a].width + 12 * k); }
        const CGFloat wide = MAX(156 * k, most + 12 * k), high = (6 + 16 * n) * k, keys = h * Both::keys(s, s.statCorner & 1), x = s.statCorner & 1 ? 0 : w - wide; CGFloat y = s.statCorner & 2 ? h - keys - high : 0; all = CGRectMake(x, y, wide, high);
        if (c && s.statBack) { [[UIColor colorWithWhite:0 alpha:0.5] setFill]; UIRectFillUsingBlendMode(all, kCGBlendModeNormal); }
        if (c) { y += 3 * k; for (int i = 0; i < Stats::LINES; i++) if (lines >> i & 1) { NSString *q = ns(v[i]); const CGFloat top = y + 13 * k - f.ascender; write(@(Stats::LABELS[i]), x + 6 * k, top, f, UIColor.whiteColor, k); write(q, x + wide - 6 * k - [q sizeWithAttributes:a].width, top, f, UIColor.whiteColor, k); y += 16 * k; } }
    } else for (const Graphs::Text &x : g.texts) { UIFont *f = [UIFont systemFontOfSize:x.px]; NSString *q = ns(x.s); const CGFloat top = x.y + x.px * 0.95 - f.ascender; if (!c) { const CGSize z = [q sizeWithAttributes:@{ NSFontAttributeName: f }]; all = CGRectUnion(all, CGRectMake(x.x, top, z.width + x.px / 5, z.height + x.px / 5)); } write(q, x.x, top, f, rgb(x.rgb), x.px / 15); }
    if (c) UIGraphicsPopContext(); return all;
}
/// Onto a finished picture in memory.
static void words(CVPixelBufferRef b, const Settings &s, const Song &song, int64_t t, int w, int h, float density, const Graphs &g) {
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB(); CGContextRef c = CGBitmapContextCreate(CVPixelBufferGetBaseAddress(b), (size_t)w, (size_t)h, 8, CVPixelBufferGetBytesPerRow(b), space, (uint32_t)kCGImageAlphaPremultipliedFirst | (uint32_t)kCGBitmapByteOrder32Little); CGColorSpaceRelease(space); if (!c) return;
    CGContextTranslateCTM(c, 0, h); CGContextScaleCTM(c, 1, -1); for (int i = 0; i < 2; i++) words(i, c, s, song, t, w, h, density, g); CGContextRelease(c);
}
/// The same words as pictures for the graphics chip, only as large as they are. For the thread with its context.
struct Labels {
    GLuint texture[2] = {}; std::vector<u8> px; std::vector<Painter::Lay> lay;
    void make(const Settings &s, const Song &song, int64_t t, int w, int h, float density, const Graphs &g) {
        lay.clear();
        for (int i = 0; i < 2; i++) {
            const CGRect r = CGRectIntersection(CGRectIntegral(words(i, nullptr, s, song, t, w, h, density, g)), CGRectMake(0, 0, w, h)); if (CGRectIsNull(r) || r.size.width < 1 || r.size.height < 1) continue;
            const int x = (int)r.origin.x, y = (int)r.origin.y, W = (int)r.size.width, H = (int)r.size.height; px.assign((size_t)W * H * 4, 0); CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB(); CGContextRef c = CGBitmapContextCreate(px.data(), (size_t)W, (size_t)H, 8, (size_t)W * 4, space, (uint32_t)kCGImageAlphaPremultipliedLast | (uint32_t)kCGBitmapByteOrder32Big); CGColorSpaceRelease(space); if (!c) continue;
            CGContextTranslateCTM(c, -x, H + y); CGContextScaleCTM(c, 1, -1); words(i, c, s, song, t, w, h, density, g); CGContextRelease(c);
            glActiveTexture(GL_TEXTURE0); if (!texture[i]) glGenTextures(1, &texture[i]); glBindTexture(GL_TEXTURE_2D, texture[i]); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data()); lay.push_back({ texture[i], x, y, W, H });
        }
    }
};
/// The sound, made on a thread of its own up to 20 seconds before it is wanted.
class SoundAhead {
public:
    enum { MANY = BLOCK * 8 }; typedef std::vector<int16_t> Piece;
    SoundAhead(std::unique_ptr<VideoSound> v, std::function<double(int64_t)> loud) : snd(std::move(v)), loud(std::move(loud)), t([this] { work(); }) {}
    ~SoundAhead() { { std::lock_guard<std::mutex> l(m); over = true; } go.notify_all(); t.join(); }
    /// The next piece; false: it is not there yet.
    bool take(Piece &p) { std::lock_guard<std::mutex> l(m); if (bad) std::rethrow_exception(bad); if (made.empty()) return false; p = std::move(made.front()); made.pop_front(); go.notify_all(); return true; }
private:
    void work() {
        try {
            for (int64_t at = 0; ; ) {
                { std::unique_lock<std::mutex> l(m); go.wait(l, [&] { return over || made.size() < 20 * RATE / MANY; }); if (over) return; }
                Piece p((size_t)MANY * 2); for (int i = 0; i < 8; i++) { snd->next(); for (int k = 0; k < BLOCK; k++, at++) { const float g = (float)loud(at) * 32767; p[(size_t)(i * BLOCK + k) * 2] = (int16_t)lrintf(MAX(-1.f, MIN(1.f, snd->l[k])) * g); p[(size_t)(i * BLOCK + k) * 2 + 1] = (int16_t)lrintf(MAX(-1.f, MIN(1.f, snd->r[k])) * g); } }
                std::lock_guard<std::mutex> l(m); made.push_back(std::move(p));
            }
        } catch (...) { std::lock_guard<std::mutex> l(m); bad = std::current_exception(); }
    }
    std::unique_ptr<VideoSound> snd; std::function<double(int64_t)> loud; std::mutex m; std::condition_variable go; std::deque<Piece> made; bool over = false; std::exception_ptr bad; std::thread t;
};
/// A picture on its way: drawn, but perhaps not finished yet by the graphics chip.
struct Flight { CVPixelBufferRef b = nullptr; CVOpenGLESTextureRef t = nullptr; GLsync done = nullptr; int64_t f = 0; void end() { if (done) glDeleteSyncAPPLE(done); if (t) CFRelease(t); if (b) CVPixelBufferRelease(b); done = nullptr; t = nullptr; b = nullptr; } };
/// Whether two pictures are the same, but for a hair.
static bool alike(CVPixelBufferRef a, CVPixelBufferRef b, int w, int h) {
    int64_t d = 0, n = 0; CVPixelBufferLockBaseAddress(a, kCVPixelBufferLock_ReadOnly); CVPixelBufferLockBaseAddress(b, kCVPixelBufferLock_ReadOnly); const u8 *p = (const u8 *)CVPixelBufferGetBaseAddress(a), *q = (const u8 *)CVPixelBufferGetBaseAddress(b); const size_t i = CVPixelBufferGetBytesPerRow(a), j = CVPixelBufferGetBytesPerRow(b);
    if (p && q) for (int y = 0; y < h; y += 3) for (int x = 0; x < w; x += 3) for (int k = 0; k < 3; k++, n++) d += std::abs(p[y * i + x * 4 + k] - q[y * j + x * 4 + k]);
    CVPixelBufferUnlockBaseAddress(b, kCVPixelBufferLock_ReadOnly); CVPixelBufferUnlockBaseAddress(a, kCVPixelBufferLock_ReadOnly); return n > 0 && d <= n * 2;
}

@implementation Making { std::shared_ptr<Song> _song; Settings _set; std::shared_ptr<FontList> _fonts; std::atomic<int64_t> _frame; std::atomic<bool> _stop, _over; int64_t _frames; double _from; }
- (instancetype)initWith:(std::shared_ptr<Song>)song file:(NSURL *)f limit:(double)secs {
    if ((self = [super init])) { _song = song; _set = S; _fonts = Fonts::now; _file = f; const int64_t all = song->totalUs + 500000 - (song->firstNoteUs - 3000000), us = secs > 0 ? MIN(all, (int64_t)(secs * 1e6)) : all; _frames = us * _set.vidFps / 1000000 + 1; _from = seconds(); }
    return self;
}
- (int64_t)frame { return _frame; } - (int64_t)frames { return _frames; } - (BOOL)over { return _over; } - (void)stop { _stop = true; } - (double)seconds { return seconds() - _from; }
- (void)start { _from = seconds(); NSThread *t = [[NSThread alloc] initWithTarget:self selector:@selector(work) object:nil]; t.stackSize = 4 << 20; t.qualityOfService = NSQualityOfServiceUserInitiated; [t start]; }
- (void)work { @autoreleasepool { NSString *s = nil; try { s = [self make]; } catch (const std::bad_alloc &) { s = @"There is not enough free memory for a video this large. Choose a smaller size."; } catch (const std::exception &e) { s = ns(e.what()); } if (s) [NSFileManager.defaultManager removeItemAtURL:_file error:nil]; _why = s; _over = true; } }
/// The error's words, or nothing.
- (NSString *)make {
    const Settings &s = _set; const int w = s.vidW, h = s.vidH; const float density = h / 720.f; NSError *e = nil; AVAssetWriter *out = [AVAssetWriter assetWriterWithURL:_file fileType:AVFileTypeMPEG4 error:&e]; if (!out) return e.localizedDescription ?: @"The video file can't be made.";
    NSString *codec = AVVideoCodecH264; if (s.vidHevc) { if (@available(iOS 11.0, *)) codec = AVVideoCodecTypeHEVC; }
    NSMutableDictionary *press = [@{ AVVideoAverageBitRateKey: @((double)s.vidRate * 1e6), AVVideoMaxKeyFrameIntervalKey: @(s.vidFps * 2), AVVideoExpectedSourceFrameRateKey: @(s.vidFps) } mutableCopy]; if (![codec isEqualToString:AVVideoCodecH264]) { } else press[AVVideoProfileLevelKey] = AVVideoProfileLevelH264HighAutoLevel;
    NSDictionary *vs = @{ AVVideoCodecKey: codec, AVVideoWidthKey: @(w), AVVideoHeightKey: @(h), AVVideoCompressionPropertiesKey: press, AVVideoColorPropertiesKey: @{ AVVideoColorPrimariesKey: AVVideoColorPrimaries_ITU_R_709_2, AVVideoTransferFunctionKey: AVVideoTransferFunction_ITU_R_709_2, AVVideoYCbCrMatrixKey: AVVideoYCbCrMatrix_ITU_R_709_2 } };
    NSDictionary *as = @{ AVFormatIDKey: @(kAudioFormatMPEG4AAC), AVSampleRateKey: @(RATE), AVNumberOfChannelsKey: @2, AVEncoderBitRateKey: @256000 };
    if (![out canApplyOutputSettings:vs forMediaType:AVMediaTypeVideo]) return s.vidHevc ? @"This device can't make HEVC videos of this size. Choose H.264 or a smaller size." : @"This device can't make videos of this size. Choose a smaller one.";
    AVAssetWriterInput *vi = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeVideo outputSettings:vs], *ai = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeAudio outputSettings:as]; vi.expectsMediaDataInRealTime = NO; ai.expectsMediaDataInRealTime = NO;
    if (![out canAddInput:vi] || ![out canAddInput:ai]) return @"This device can't make a video like this."; [out addInput:vi]; [out addInput:ai];
    AVAssetWriterInputPixelBufferAdaptor *to = [AVAssetWriterInputPixelBufferAdaptor assetWriterInputPixelBufferAdaptorWithAssetWriterInput:vi sourcePixelBufferAttributes:@{ (__bridge NSString *)kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA), (__bridge NSString *)kCVPixelBufferWidthKey: @(w), (__bridge NSString *)kCVPixelBufferHeightKey: @(h), (__bridge NSString *)kCVPixelBufferIOSurfacePropertiesKey: @{}, (__bridge NSString *)kCVPixelBufferOpenGLESCompatibilityKey: @YES }];
    if (![out startWriting]) return out.error.localizedDescription ?: @"The encoder could not be opened."; [out startSessionAtSourceTime:kCMTimeZero];

    EAGLContext *gl = [[EAGLContext alloc] initWithAPI:kEAGLRenderingAPIOpenGLES2]; if (!gl || ![EAGLContext setCurrentContext:gl]) return @"The graphics chip can't be used now.";
    NSData *a = [NSData dataWithContentsOfFile:[NSBundle.mainBundle pathForResource:@"aura" ofType:@"raw"]]; std::vector<u8> aura(4096); if (a.length >= 4096) memcpy(aura.data(), a.bytes, 4096);
    std::unique_ptr<Painter> paint; { std::lock_guard<std::mutex> g(GRAPHICS); paint.reset(new Painter(aura.data(), [](const std::string &x, float px) { return (float)[ns(x) sizeWithAttributes:@{ NSFontAttributeName: [UIFont systemFontOfSize:px] }].width; })); loadPhoto(*paint); paint->soft = s.vidCpu; }
    const int64_t first = _song->firstNoteUs - 3000000; const int ssaa = s.vidSsaa ? s.vidSsaa : Both::samples(s); paint->own = !s.vidSsaa;
    SynthSettings ss = s.forSynth(); ss.rate = RATE; ss.threads = MAX(ss.threads, 2); const int64_t quiet = _song->totalUs + 500000; SoundAhead snd(std::unique_ptr<VideoSound>(new VideoSound(_song, ss, _fonts, first, s.velFloor ? s.minVel : 0, s.collapse, s.arts)), [first, quiet](int64_t k) { return MAX(0.0, MIN(1.0, (quiet - (first + k * 1000000 / RATE)) / 500000.0)); });
    AudioStreamBasicDescription d = {}; d.mSampleRate = RATE; d.mFormatID = kAudioFormatLinearPCM; d.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked; d.mBytesPerPacket = d.mBytesPerFrame = 4; d.mFramesPerPacket = 1; d.mChannelsPerFrame = 2; d.mBitsPerChannel = 16; CMAudioFormatDescriptionRef fmt = nullptr; CMAudioFormatDescriptionCreate(kCFAllocatorDefault, &d, 0, nullptr, 0, nullptr, nullptr, &fmt);
    const int fps = s.vidFps; const auto when = [first, fps](int64_t f) { return first + (int64_t)llround(f * 1e6 / fps); };
    std::unique_ptr<Early> early; std::unique_ptr<Scene> scene; std::unique_ptr<Trail> trail; if (s.vidCpu) { scene.reset(new Scene(_song)); trail.reset(new Trail(_song, scene.get())); } else early.reset(new Early(_song, s, w, h, MAX(1, MIN(+Painter::MOST, paint->own ? Both::samples(s, false, ssaa) : ssaa)), _frames, when));
    // (the graphics chip draws right into the encoder's pictures, several on their way at once: nothing has to be fetched from it. Where it can't, or it does not come out right, they are fetched as before)
    CVOpenGLESTextureCacheRef cache = nullptr; GLuint fb = 0; bool fast = !s.vidCpu && CVOpenGLESTextureCacheCreate(kCFAllocatorDefault, nullptr, gl, nullptr, &cache) == kCVReturnSuccess && cache; Labels labels; std::deque<Flight> way; int64_t drawn = 0;
    int64_t frame = 0, sound = 0; bool vdone = false, adone = false; NSString *why = nil; SoundAhead::Piece pcm;
    const auto buffer = [&]() -> CVPixelBufferRef { CVPixelBufferRef b = nullptr; if (!to.pixelBufferPool || CVPixelBufferPoolCreatePixelBuffer(kCFAllocatorDefault, to.pixelBufferPool, &b) != kCVReturnSuccess) { why = out.error.localizedDescription ?: @"There is not enough free memory for a video this large. Choose a smaller size."; return nullptr; } return b; };
    // picture f as before: fetched into memory
    const auto slow = [&](CVPixelBufferRef b, int64_t f, Early::Shot *e) {
        CVPixelBufferLockBaseAddress(b, 0); u8 *p = (u8 *)CVPixelBufferGetBaseAddress(b); const size_t row = CVPixelBufferGetBytesPerRow(b); bool ok; { std::lock_guard<std::mutex> g(GRAPHICS); [EAGLContext setCurrentContext:gl]; ok = e ? paint->grab(p, row, w, h, *e, _song.get(), when(f), density, s, ssaa) : paint->grab(p, row, w, h, scene.get(), trail.get(), _song.get(), when(f), density, s, ssaa); }
        if (ok) words(b, s, *_song, when(f), w, h, density, paint->graphs); CVPixelBufferUnlockBaseAddress(b, 0); if (!ok) why = @"The graphics chip has no room for a video this large. Choose a smaller size."; return ok;
    };
    // picture f with the graphics chip alone
    const auto quick = [&](Flight &x, int64_t f, Early::Shot &e) {
        std::lock_guard<std::mutex> g(GRAPHICS); [EAGLContext setCurrentContext:gl]; while (glGetError() != GL_NO_ERROR) { }
        if (CVOpenGLESTextureCacheCreateTextureFromImage(kCFAllocatorDefault, cache, x.b, nullptr, GL_TEXTURE_2D, GL_RGBA, w, h, 0x80E1, GL_UNSIGNED_BYTE, 0, &x.t) != kCVReturnSuccess || !x.t) return false;
        const GLuint name = CVOpenGLESTextureGetName(x.t); glBindTexture(GL_TEXTURE_2D, name); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        if (!fb) glGenFramebuffers(1, &fb); glBindFramebuffer(GL_FRAMEBUFFER, fb); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, name, 0); if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return false;
        if (!paint->hidden(w, h, e, _song.get(), when(f), density, s, ssaa)) return false;
        labels.make(s, *_song, when(f), w, h, density, paint->graphs); paint->send(fb, w, h, labels.lay); if (glGetError() != GL_NO_ERROR) return false;
        x.done = glFenceSyncAPPLE(GL_SYNC_GPU_COMMANDS_COMPLETE_APPLE, 0); glFlush(); return x.done != nullptr;
    };
    const auto finished = [&](Flight &x, bool wait) { std::lock_guard<std::mutex> g(GRAPHICS); if (!x.done) return true; [EAGLContext setCurrentContext:gl]; const GLenum r = glClientWaitSyncAPPLE(x.done, GL_SYNC_FLUSH_COMMANDS_BIT_APPLE, wait ? 4000000 : 0); if (r == GL_WAIT_FAILED_APPLE) glFinish(); return r != GL_TIMEOUT_EXPIRED_APPLE; };
    try {
    while (!(vdone && adone) && !why) @autoreleasepool {
        bool did = false; if (out.status == AVAssetWriterStatusFailed) { why = out.error.localizedDescription ?: @"The encoder stopped."; break; }
        const int64_t end = vdone ? frame : _frames; const double vt = (double)frame / fps, at = (double)sound / RATE;
        if (!vdone && (_stop || frame >= _frames)) { [vi markAsFinished]; vdone = true; continue; }
        if (!adone && at >= (double)end / fps) { [ai markAsFinished]; adone = true; continue; }
        if (!adone && (vdone || at < vt + 1) && ai.readyForMoreMediaData && snd.take(pcm)) {
            const int n = SoundAhead::MANY; CMBlockBufferRef bb = nullptr; CMSampleBufferRef sb = nullptr; const size_t bytes = (size_t)n * 4;
            if (CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, nullptr, bytes, kCFAllocatorDefault, nullptr, 0, bytes, kCMBlockBufferAssureMemoryNowFlag, &bb) != kCMBlockBufferNoErr || CMBlockBufferReplaceDataBytes(pcm.data(), bb, 0, bytes) != kCMBlockBufferNoErr
                || CMAudioSampleBufferCreateReadyWithPacketDescriptions(kCFAllocatorDefault, bb, fmt, n, CMTimeMake(sound, RATE), nullptr, &sb) != noErr || ![ai appendSampleBuffer:sb]) why = out.error.localizedDescription ?: @"The sound could not be written.";
            if (sb) CFRelease(sb); if (bb) CFRelease(bb); sound += n; did = true;
        }
        // --- the next picture
        if (!why && !vdone && !_stop && drawn < _frames && way.size() < (fast ? 3u : 1u)) {
            Flight x; x.f = drawn; if (!(x.b = buffer())) break;
            Early::Shot *e = early ? &early->take(drawn) : nullptr; bool ok = true;
            if (fast && !quick(x, drawn, *e)) { CVPixelBufferRef b = x.b; x.b = nullptr; { std::lock_guard<std::mutex> g(GRAPHICS); [EAGLContext setCurrentContext:gl]; x.end(); } x.b = b; fast = false; NSLog(@"VIDEO the pictures are fetched"); ok = slow(x.b, drawn, e); }
            else if (fast && (drawn == 0 || drawn == fps * 4)) {     // (compared with the sure way, twice)
                { std::lock_guard<std::mutex> g(GRAPHICS); [EAGLContext setCurrentContext:gl]; glFinish(); } CVPixelBufferRef b = buffer(); if (!b) { x.end(); break; }
                ok = slow(b, drawn, e); if (ok && !alike(x.b, b, w, h)) { std::swap(x.b, b); fast = false; } NSLog(@"VIDEO picture %lld %@", (long long)drawn, fast ? @"stays with the GPU" : @"did not come out right: they are fetched"); CVPixelBufferRelease(b);
            } else if (!fast) ok = slow(x.b, drawn, e);
            if (early) { early->n = paint->flatUsed; early->done(drawn); } if (!ok) { x.end(); break; }
            way.push_back(x); drawn++; did = true;
        }
        // --- the oldest one, once it is finished
        if (!why && !vdone && !way.empty() && (adone || vt <= at + 0.5) && vi.readyForMoreMediaData && finished(way.front(), !did)) {
            Flight x = way.front(); way.pop_front(); if (![to appendPixelBuffer:x.b withPresentationTime:CMTimeMake(x.f, fps)]) why = out.error.localizedDescription ?: @"A picture could not be written.";
            { std::lock_guard<std::mutex> g(GRAPHICS); [EAGLContext setCurrentContext:gl]; x.end(); if (cache && (x.f & 63) == 63) CVOpenGLESTextureCacheFlush(cache, 0); } _frame = ++frame; did = true;
        }
        if (!did) usleep(1000);
    }
    } catch (const std::bad_alloc &) { why = @"There is not enough free memory for a video this large. Choose a smaller size."; } catch (const std::exception &e) { why = ns(e.what()); }
    early.reset();
    { std::lock_guard<std::mutex> g(GRAPHICS); [EAGLContext setCurrentContext:gl]; for (Flight &x : way) x.end(); if (fb) glDeleteFramebuffers(1, &fb); glDeleteTextures(2, labels.texture); if (cache) { CVOpenGLESTextureCacheFlush(cache, 0); CFRelease(cache); } }
    if (fmt) CFRelease(fmt);
    { std::lock_guard<std::mutex> g(GRAPHICS); [EAGLContext setCurrentContext:gl]; paint.reset(); [EAGLContext setCurrentContext:nil]; }
    if (!why && frame == 0) why = @"Stopped before the first picture: nothing was saved.";
    if (why) { [out cancelWriting]; return why; }
    dispatch_semaphore_t done = dispatch_semaphore_create(0); [out finishWritingWithCompletionHandler:^{ dispatch_semaphore_signal(done); }]; dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
    return out.status == AVAssetWriterStatusCompleted ? nil : out.error.localizedDescription ?: @"The video could not be finished.";
}
@end

// ------------------------------------------------------------------ the window

@implementation VideoBox { std::shared_ptr<Song> _song; Column *_in; Cover *_cover; Making *_making; NSTimer *_timer; UILabel *_line, *_small; UIProgressView *_bar; Btn *_stop; NSURL *_file; double _limit; }
- (instancetype)initWith:(std::shared_ptr<Song>)s { if ((self = [super initWithFrame:CGRectZero])) { _song = s; self.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight; [self ask]; } return self; }
- (void)show:(Column *)c width:(CGFloat)w { [_cover removeFromSuperview]; _in = c; _cover = [[Cover alloc] initWith:c width:w]; [self addSubview:_cover]; [self setNeedsLayout]; }
- (void)layoutSubviews { [super layoutSubviews]; _cover.frame = self.bounds; }
- (Row *)row:(NSString *)a :(NSArray<NSString *> *)items :(int)at act:(ToInt)f { Row *r = [Row new]; [r add:text(a) width:130]; [r add:[[Combo alloc] initWith:a items:items at:at act:f] width:-1]; return r; }
- (void)ask {
    static const int Z[][2] = { { 1280, 720 }, { 1920, 1080 }, { 2560, 1440 }, { 3840, 2160 }, { 1080, 1920 }, { 1080, 1080 } }, R[] = { 24, 30, 60, 120 }, M[] = { 8, 15, 30, 60, 120 }; int z = 1, r = 2, m = 2; for (int i = 0; i < 6; i++) if (Z[i][0] == S.vidW && Z[i][1] == S.vidH) z = i; for (int i = 0; i < 4; i++) if (R[i] == S.vidFps) r = i; for (int i = 0; i < 5; i++) if (M[i] == S.vidRate) m = i;
    S.vidW = Z[z][0]; S.vidH = Z[z][1]; S.vidFps = R[r]; S.vidRate = M[m]; __weak VideoBox *me = self; Column *c = [Column new]; UILabel *h = text(@"Render Song to Video"); h.font = [UIFont boldSystemFontOfSize:17]; [c add:h top:0]; [c add:note(ns(_song->name)) top:4];
    [c add:[self row:@"Size:" :@[ @"1280 x 720 (HD)", @"1920 x 1080 (Full HD)", @"2560 x 1440", @"3840 x 2160 (4K)", @"1080 x 1920 (upright)", @"1080 x 1080 (square)" ] :z act:^(int i) { S.vidW = Z[i][0]; S.vidH = Z[i][1]; }] top:12]; [c add:[self row:@"Frames a second:" :@[ @"24", @"30", @"60", @"120" ] :r act:^(int i) { S.vidFps = R[i]; }] top:8];
    [c add:[self row:@"Codec:" :@[ @"H.264 (plays everywhere)", @"HEVC (H.265)" ] :S.vidHevc act:^(int i) { S.vidHevc = i == 1; }] top:8]; [c add:[self row:@"Quality:" :@[ @"Small file (8 Mbit/s)", @"Medium (15 Mbit/s)", @"High (30 Mbit/s)", @"Very high (60 Mbit/s)", @"Highest (120 Mbit/s)" ] :m act:^(int i) { S.vidRate = M[i]; }] top:8];
    [c add:[self row:@"Anti-aliasing:" :@[ @"As on the screen", @"Off", @"2x2 (4 samples)", @"3x3 (9 samples)", @"4x4 (16 samples)" ] :S.vidSsaa act:^(int i) { S.vidSsaa = i; }] top:8]; [c add:[[Check alloc] initWith:@"Show the statistics" on:S.vidStats round:NO act:^(int x) { S.vidStats = x != 0; }] top:6];
    [c add:note(@"The view, colours, note speed and graphs are as on the screen. The video goes to the Files app: On My iPad > MIDI Suite > Videos.") top:6]; Row *b = [Row new]; Btn *go = [[Btn alloc] initWith:@"Start rendering" act:^{ [me begin]; }]; go.strong = YES; [b add:[[Btn alloc] initWith:@"Cancel" act:^{ saveSettings(); [me removeFromSuperview]; }] width:-1]; [b add:go width:-1]; [c add:b top:14]; [self show:c width:460];
}
- (void)limit:(double)s { _limit = s; [self begin]; }
- (void)begin {
    saveSettings(); [Home.now.player pauseNow]; NSFileManager *m = NSFileManager.defaultManager; NSURL *d = [[m URLsForDirectory:NSDocumentDirectory inDomains:NSUserDomainMask].firstObject URLByAppendingPathComponent:@"Videos" isDirectory:YES]; [m createDirectoryAtURL:d withIntermediateDirectories:YES attributes:nil error:nil];
    NSString *n = [[ns(_song->name) componentsSeparatedByCharactersInSet:[NSCharacterSet characterSetWithCharactersInString:@"/:\\"]] componentsJoinedByString:@"-"]; if (n.pathExtension.length && n.pathExtension.length <= 4) n = n.stringByDeletingPathExtension; if (!n.length) n = @"Video"; if (n.length > 100) n = [n substringToIndex:100];
    _file = [d URLByAppendingPathComponent:[n stringByAppendingString:@".mp4"]]; for (int i = 2; [m fileExistsAtPath:_file.path]; i++) _file = [d URLByAppendingPathComponent:[NSString stringWithFormat:@"%@ (%d).mp4", n, i]];
    __weak VideoBox *me = self; Column *c = [Column new]; UILabel *h = text(@"Making the video"); h.font = [UIFont boldSystemFontOfSize:17]; [c add:h top:0]; [c add:note(_file.lastPathComponent) top:4]; _bar = [[UIProgressView alloc] initWithProgressViewStyle:UIProgressViewStyleDefault]; [c add:_bar top:16]; _line = text(@"Starting..."); [c add:_line top:12]; _small = note(@" "); [c add:_small top:2];
    [c add:note(@"Keep MIDI Suite open until it is done: iPadOS stops the video when you go to another app.") top:10]; _stop = [[Btn alloc] initWith:@"Stop, and keep what is done" act:^{ VideoBox *x = me; if (x) { [x->_making stop]; x->_stop.enabled = NO; } }]; [c add:_stop top:14]; [self show:c width:420];
    _making = [[Making alloc] initWith:_song file:_file limit:_limit]; UIApplication.sharedApplication.idleTimerDisabled = YES; [_making start]; _timer = [NSTimer scheduledTimerWithTimeInterval:0.25 repeats:YES block:^(NSTimer *t) { VideoBox *x = me; if (x) [x look]; else [t invalidate]; }];
}
- (void)look {
    const int64_t n = _making.frame, all = _making.frames; const double s = _making.seconds, rate = s > 0.5 ? n / s : 0; _bar.progress = (float)((double)n / MAX((int64_t)1, all)); _line.text = [NSString stringWithFormat:@"%@ of %@ frames (%.0f%%)", ns(count(n)), ns(count(all)), n * 100.0 / MAX((int64_t)1, all)];
    if (rate > 0) { const int left = (int)((all - n) / rate); _small.text = [NSString stringWithFormat:@"%.1f frames a second, about %d:%02d left", rate, left / 60, left % 60]; } if (!_making.over) return;
    [_timer invalidate]; _timer = nil; UIApplication.sharedApplication.idleTimerDisabled = NO; __weak VideoBox *me = self; NSString *why = _making.why; Column *c = [Column new]; UILabel *h = text(why ? @"The video was not made" : @"The video is ready"); h.font = [UIFont boldSystemFontOfSize:17]; [c add:h top:0];
    if (why) [c add:text(why) top:10]; else { NSNumber *b = [NSFileManager.defaultManager attributesOfItemAtPath:_file.path error:nil][NSFileSize]; NSLog(@"VIDEO %@ %lld bytes, %lld frames in %.1f s", _file.lastPathComponent, b.longLongValue, (long long)n, s); [c add:text([NSString stringWithFormat:@"%@, %.1f MB\n\nIt is in the Files app: On My iPad > MIDI Suite > Videos.", _file.lastPathComponent, b.doubleValue / 1048576]) top:10]; }
    if (why) NSLog(@"VIDEO FAILED %@", why);
    Row *r = [Row new]; if (!why) { __block __weak Btn *at; Btn *b = [[Btn alloc] initWith:@"Share or save to Photos..." act:^{ [me share:at]; }]; at = b; [r add:b width:-1]; } [r add:[[Btn alloc] initWith:@"Close" act:^{ [me removeFromSuperview]; }] width:why ? -1 : 100]; [c add:r top:14]; [self show:c width:460];
}
- (void)share:(UIView *)at { UIActivityViewController *a = [[UIActivityViewController alloc] initWithActivityItems:@[ _file ] applicationActivities:nil]; a.popoverPresentationController.sourceView = at ?: self; a.popoverPresentationController.sourceRect = (at ?: self).bounds; [front() presentViewController:a animated:YES completion:nil]; }
- (void)dealloc { [_timer invalidate]; }
@end
