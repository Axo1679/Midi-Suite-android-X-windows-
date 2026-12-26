// Videos of songs.
#pragma once
#import "UI.h"
#include "../core/Painter.h"

/// One video being made, on a thread of its own.
@interface Making : NSObject
/// secs: only that much from the song's start; 0: all of it.
- (instancetype)initWith:(std::shared_ptr<Song>)song file:(NSURL *)f limit:(double)secs;
- (void)start; - (void)stop;
@property(nonatomic, readonly) NSURL *file;
@property(nonatomic, readonly) int64_t frame, frames;
@property(nonatomic, readonly) double seconds;
@property(readonly) BOOL over;
/// Why there is no video; nil: there is.
@property(copy, readonly) NSString *why;
@end
/// The window that asks how the video is to be, and shows how far it is.
@interface VideoBox : UIView
- (instancetype)initWith:(std::shared_ptr<Song>)s;
- (void)limit:(double)secs;
@end
void videoAway(BOOL away);
/// How fast the processor and the graphics chip make the song's densest part, in words, and whether they sound the same. Takes seconds: not for the main thread.
std::string compareSynth(std::shared_ptr<Song> song, SynthSettings s, std::shared_ptr<FontList> f, bool collapse);
/// Gives the painter the user's picture for behind the 3D view, if there is one.
void loadPhoto(Painter &p);
NSString *photoFile(void);
