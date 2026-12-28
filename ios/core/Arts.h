// Tells the notes a song is drawn with (its pictures, or arts) from the ones that are meant to be heard. How is in Judge.h, which is the same file as the Android app's.
#pragma once
#include "Song.h"
#include "Judge.h"

class Arts {
public:
    enum { OFF, NORMAL, STRONG };
    std::atomic<int> how{NORMAL}; std::atomic<int64_t> left{0};     // (left: how many notes were left out so far)
    explicit Arts(std::shared_ptr<Song> s) : song(s) { if (!j.make(&s->all, s->file ? s->file->fd : -1, s->whole.empty() ? nullptr : s->whole.data())) throw std::bad_alloc(); }
    /// Another place in the song.
    void reset() { j.reset(); seen = 0; }
    /// Whether an event goes to the synth. track: Events::track; ms: the song's time.
    bool takes(int track, uint32_t m, int64_t ms) { if ((seen++ & 1023) == 0) j.look(ms); if (j.takes(track, m, ms, how)) return true; left.store(j.left, std::memory_order_relaxed); return false; }
private:
    std::shared_ptr<Song> song; notes::Judge j; uint32_t seen = 0;
};
