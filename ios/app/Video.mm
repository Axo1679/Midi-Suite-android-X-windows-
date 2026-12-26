// Makes a video of the open song with the iPad's own encoder: the frames are drawn off the screen, the sound is made beside them by the synthesizer.
#import "Fonts.h"
#import "Home.h"
#import "Video.h"
#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <OpenGLES/EAGL.h>
#include <OpenGLES/ES2/gl.h>
#include <unistd.h>
#include "../core/Arts.h"

static const int RATE = 48000, BLOCK = Synth::MAX_FRAMES / 2;
/// The app goes to the background: no drawing until it is back. (held by the drawing for each frame, and by the app while it is away)
static std::mutex GRAPHICS;
void videoAway(BOOL away) { static BOOL held = NO; if (away == held) return; held = away; if (away) GRAPHICS.lock(); else GRAPHICS.unlock(); }

/// The song's sound from a time on, block by block.
struct VideoSound {
    std::shared_ptr<Song> song; Synth synth; Events ev; Arts arts; const int64_t from; const int least; const bool collapse; std::vector<int> at{ 0 }, msg{ Synth::RESET_GM }, last; int64_t block = 0; float l[BLOCK], r[BLOCK];
    VideoSound(std::shared_ptr<Song> s, const SynthSettings &set, std::shared_ptr<FontList> f, int64_t from, int least, bool collapse, int how) : song(s), synth(set, f), ev(s), arts(s->tracks), from(from), least(least), collapse(collapse), last(2048, -1) { arts.how = how; ev.seek(from); }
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

/// The words over the picture: the statistics box and the graphs'.
static void words(CVPixelBufferRef b, const Settings &s, const Song &song, int64_t t, int w, int h, float density, const Graphs *g) {
    const int lines = s.vidStats ? s.stats & ~(31 << 9) : 0; const bool plots = g && !g->texts.empty(); if (!lines && !plots) return;
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB(); CGContextRef c = CGBitmapContextCreate(CVPixelBufferGetBaseAddress(b), (size_t)w, (size_t)h, 8, CVPixelBufferGetBytesPerRow(b), space, (uint32_t)kCGImageAlphaPremultipliedFirst | (uint32_t)kCGBitmapByteOrder32Little); CGColorSpaceRelease(space); if (!c) return;
    CGContextTranslateCTM(c, 0, h); CGContextScaleCTM(c, 1, -1); UIGraphicsPushContext(c);
    auto write = [&s](NSString *x, CGFloat a, CGFloat y, UIFont *f, UIColor *k, CGFloat d) { if (s.statShadow) [x drawAtPoint:CGPointMake(a + d, y + d) withAttributes:@{ NSFontAttributeName: f, NSForegroundColorAttributeName: rgb(0x404040) }]; [x drawAtPoint:CGPointMake(a, y) withAttributes:@{ NSFontAttributeName: f, NSForegroundColorAttributeName: k }]; };
    if (lines) {
        std::string v[Stats::LINES]; Stats::values(v, song, t, s.vidFps); const CGFloat k = s.statPx * density / 15; UIFont *f = [UIFont systemFontOfSize:15 * k]; NSDictionary *a = @{ NSFontAttributeName: f }; CGFloat most = 0; int n = 0;
        for (int i = 0; i < Stats::LINES; i++) if (lines >> i & 1) { n++; most = MAX(most, [@(Stats::LABELS[i]) sizeWithAttributes:a].width + [ns(v[i]) sizeWithAttributes:a].width + 12 * k); }
        const CGFloat wide = MAX(156 * k, most + 12 * k), high = (6 + 16 * n) * k, keys = s.view.keyboard && !s.trail.on ? h * 0.26 : 0, x = s.statCorner & 1 ? 0 : w - wide; CGFloat y = s.statCorner & 2 ? h - keys - high : 0;
        if (s.statBack) { [[UIColor colorWithWhite:0 alpha:0.5] setFill]; UIRectFillUsingBlendMode(CGRectMake(x, y, wide, high), kCGBlendModeNormal); }
        y += 3 * k; for (int i = 0; i < Stats::LINES; i++) if (lines >> i & 1) { NSString *q = ns(v[i]); const CGFloat top = y + 13 * k - f.ascender; write(@(Stats::LABELS[i]), x + 6 * k, top, f, UIColor.whiteColor, k); write(q, x + wide - 6 * k - [q sizeWithAttributes:a].width, top, f, UIColor.whiteColor, k); y += 16 * k; }
    }
    if (plots) for (const Graphs::Text &x : g->texts) { UIFont *f = [UIFont systemFontOfSize:x.px]; write(ns(x.s), x.x, x.y + x.px * 0.95 - f.ascender, f, rgb(x.rgb), x.px / 15); }
    UIGraphicsPopContext(); CGContextRelease(c);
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
    AVAssetWriterInputPixelBufferAdaptor *to = [AVAssetWriterInputPixelBufferAdaptor assetWriterInputPixelBufferAdaptorWithAssetWriterInput:vi sourcePixelBufferAttributes:@{ (__bridge NSString *)kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA), (__bridge NSString *)kCVPixelBufferWidthKey: @(w), (__bridge NSString *)kCVPixelBufferHeightKey: @(h) }];
    if (![out startWriting]) return out.error.localizedDescription ?: @"The encoder could not be opened."; [out startSessionAtSourceTime:kCMTimeZero];

    EAGLContext *gl = [[EAGLContext alloc] initWithAPI:kEAGLRenderingAPIOpenGLES2]; if (!gl || ![EAGLContext setCurrentContext:gl]) return @"The graphics chip can't be used now.";
    NSData *a = [NSData dataWithContentsOfFile:[NSBundle.mainBundle pathForResource:@"aura" ofType:@"raw"]]; std::vector<u8> aura(4096); if (a.length >= 4096) memcpy(aura.data(), a.bytes, 4096);
    std::unique_ptr<Painter> paint; { std::lock_guard<std::mutex> g(GRAPHICS); paint.reset(new Painter(aura.data(), [](const std::string &x, float px) { return (float)[ns(x) sizeWithAttributes:@{ NSFontAttributeName: [UIFont systemFontOfSize:px] }].width; })); loadPhoto(*paint); paint->soft = s.vidCpu; }
    Scene scene(_song); Trail trail(_song, &scene); const int64_t first = _song->firstNoteUs - 3000000; const int ssaa = s.vidSsaa ? s.vidSsaa : s.trail.on ? s.ssTrail : s.ssPfa;
    SynthSettings ss = s.forSynth(); ss.rate = RATE; ss.threads = MAX(ss.threads, 2); std::unique_ptr<VideoSound> snd(new VideoSound(_song, ss, _fonts, first, s.velFloor ? s.minVel : 0, s.collapse, s.arts));
    AudioStreamBasicDescription d = {}; d.mSampleRate = RATE; d.mFormatID = kAudioFormatLinearPCM; d.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked; d.mBytesPerPacket = d.mBytesPerFrame = 4; d.mFramesPerPacket = 1; d.mChannelsPerFrame = 2; d.mBitsPerChannel = 16; CMAudioFormatDescriptionRef fmt = nullptr; CMAudioFormatDescriptionCreate(kCFAllocatorDefault, &d, 0, nullptr, 0, nullptr, nullptr, &fmt);
    int64_t frame = 0, sound = 0; bool vdone = false, adone = false; NSString *why = nil; std::vector<int16_t> pcm(BLOCK * 2 * 8);
    while (!(vdone && adone) && !why) @autoreleasepool {
        bool did = false; if (out.status == AVAssetWriterStatusFailed) { why = out.error.localizedDescription ?: @"The encoder stopped."; break; }
        const int64_t end = vdone ? frame : _frames; const double vt = (double)frame / s.vidFps, at = (double)sound / RATE;
        if (!vdone && (_stop || frame >= _frames)) { [vi markAsFinished]; vdone = true; continue; }
        if (!adone && at >= (double)end / s.vidFps) { [ai markAsFinished]; adone = true; continue; }
        if (!adone && (vdone || at < vt + 1) && ai.readyForMoreMediaData) {
            const int n = BLOCK * 8; for (int i = 0; i < 8; i++) { snd->next(); for (int k = 0; k < BLOCK; k++) { const double left = (_song->totalUs + 500000 - (first + (sound + i * BLOCK + k) * 1000000 / RATE)) / 500000.0; const float g = (float)MAX(0, MIN(1, left)) * 32767; pcm[(size_t)(i * BLOCK + k) * 2] = (int16_t)lrintf(MAX(-1.f, MIN(1.f, snd->l[k])) * g); pcm[(size_t)(i * BLOCK + k) * 2 + 1] = (int16_t)lrintf(MAX(-1.f, MIN(1.f, snd->r[k])) * g); } }
            CMBlockBufferRef bb = nullptr; CMSampleBufferRef sb = nullptr; const size_t bytes = (size_t)n * 4;
            if (CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, nullptr, bytes, kCFAllocatorDefault, nullptr, 0, bytes, kCMBlockBufferAssureMemoryNowFlag, &bb) != kCMBlockBufferNoErr || CMBlockBufferReplaceDataBytes(pcm.data(), bb, 0, bytes) != kCMBlockBufferNoErr
                || CMAudioSampleBufferCreateReadyWithPacketDescriptions(kCFAllocatorDefault, bb, fmt, n, CMTimeMake(sound, RATE), nullptr, &sb) != noErr || ![ai appendSampleBuffer:sb]) why = out.error.localizedDescription ?: @"The sound could not be written.";
            if (sb) CFRelease(sb); if (bb) CFRelease(bb); sound += n; did = true;
        }
        if (!why && !vdone && (adone || vt <= at + 0.5) && vi.readyForMoreMediaData) {
            CVPixelBufferRef b = nullptr; if (!to.pixelBufferPool || CVPixelBufferPoolCreatePixelBuffer(kCFAllocatorDefault, to.pixelBufferPool, &b) != kCVReturnSuccess) { why = out.error.localizedDescription ?: @"There is not enough free memory for a video this large. Choose a smaller size."; break; }
            const int64_t t = first + (int64_t)llround(frame * 1e6 / s.vidFps); CVPixelBufferLockBaseAddress(b, 0); bool ok; { std::lock_guard<std::mutex> g(GRAPHICS); [EAGLContext setCurrentContext:gl]; ok = paint->grab((u8 *)CVPixelBufferGetBaseAddress(b), CVPixelBufferGetBytesPerRow(b), w, h, &scene, &trail, _song.get(), t, density, s, ssaa); }
            if (ok) words(b, s, *_song, t, w, h, density, s.graphs.on ? &paint->graphs : nullptr);
            CVPixelBufferUnlockBaseAddress(b, 0); if (!ok) why = @"The graphics chip has no room for a video this large. Choose a smaller size."; else if (![to appendPixelBuffer:b withPresentationTime:CMTimeMake(frame, s.vidFps)]) why = out.error.localizedDescription ?: @"A picture could not be written.";
            CVPixelBufferRelease(b); _frame = ++frame; did = true;
        }
        if (!did) usleep(1500);
    }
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
