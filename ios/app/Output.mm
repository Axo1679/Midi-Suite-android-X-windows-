#import <AVFoundation/AVFoundation.h>
#include <mach/mach_time.h>
#include <unistd.h>
#import "Output.h"

bool Output::start() {
    AVAudioSession *s = AVAudioSession.sharedInstance; NSError *e = nil;
    [s setCategory:AVAudioSessionCategoryPlayback error:&e]; [s setPreferredSampleRate:rate error:nil]; [s setPreferredIOBufferDuration:0.01 error:nil];
    if (![s setActive:YES error:&e]) return false;
    if (!unit) {
        AudioComponentDescription d = {}; d.componentType = kAudioUnitType_Output; d.componentSubType = kAudioUnitSubType_RemoteIO; d.componentManufacturer = kAudioUnitManufacturer_Apple;
        AudioComponent c = AudioComponentFindNext(nullptr, &d); if (!c || AudioComponentInstanceNew(c, &unit) != noErr) { unit = nullptr; return false; }
        AudioStreamBasicDescription f = {}; f.mSampleRate = rate; f.mFormatID = kAudioFormatLinearPCM; f.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked | kAudioFormatFlagIsNonInterleaved; f.mBytesPerPacket = f.mBytesPerFrame = 4; f.mFramesPerPacket = 1; f.mChannelsPerFrame = 2; f.mBitsPerChannel = 32;
        AURenderCallbackStruct r = { render, this }; UInt32 most = 4096;
        if (AudioUnitSetProperty(unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f, sizeof f) != noErr || AudioUnitSetProperty(unit, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &r, sizeof r) != noErr
            || AudioUnitSetProperty(unit, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &most, sizeof most) != noErr || AudioUnitInitialize(unit) != noErr) { close(); return false; }
    }
    mach_timebase_info_data_t b; mach_timebase_info(&b); tick = b.numer * 1e-9 / b.denom; latency = s.outputLatency; on = true;
    if (AudioOutputUnitStart(unit) == noErr) return true;
    on = false; return false;
}
void Output::stop() { if (!on) return; on = false; AudioOutputUnitStop(unit); while (inside > 0) usleep(200); }
void Output::close() { if (unit) { AudioUnitUninitialize(unit); AudioComponentInstanceDispose(unit); } unit = nullptr; }
OSStatus Output::render(void *me, AudioUnitRenderActionFlags *, const AudioTimeStamp *t, UInt32, UInt32 frames, AudioBufferList *out) {
    Output &o = *(Output *)me; float *l = (float *)out->mBuffers[0].mData, *r = (float *)out->mBuffers[out->mNumberBuffers > 1 ? 1 : 0].mData;
    o.inside++;
    if (o.on) o.player->pull(l, r, (int)frames, (t->mFlags & kAudioTimeStampHostTimeValid ? t->mHostTime * o.tick : seconds()) + o.latency); else { memset(l, 0, frames * 4); memset(r, 0, frames * 4); }
    o.inside--; return noErr;
}
