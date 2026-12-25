// The device's sound output, fed by a Player.
#pragma once
#import <AudioToolbox/AudioToolbox.h>
#include "../core/Player.h"

class Output {
public:
    Output(Player *p, int rate) : player(p), rate(rate) {}
    ~Output() { stop(); close(); }
    /// False: the sound output could not be opened.
    bool start(); void stop(); void close();
private:
    static OSStatus render(void *me, AudioUnitRenderActionFlags *f, const AudioTimeStamp *t, UInt32 bus, UInt32 frames, AudioBufferList *out);
    Player *player; int rate; AudioComponentInstance unit = nullptr; std::atomic<bool> on{false}; std::atomic<int> inside{0}; double latency = 0, tick = 0;
};
