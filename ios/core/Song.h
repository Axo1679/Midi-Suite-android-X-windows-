// A MIDI file ready to play and draw, of any size. Its events are never all in memory: Events reads them from the file as they are
// needed. The notes (Notes.h) are packed in memory while there is room, and in a temporary file for songs with more of them than that.
#pragma once
#include "Notes.h"
#include "Unpack.h"
#include <climits>
#include <shared_mutex>

class Song {
public:
    /// Most bytes of notes kept in memory, and what the system has to have left over all the time; set by the app.
    static int64_t memory, lack;
    /// Where the notes of songs go that are opened from now on: into a file on storage when they are many beside the memory, always, or never.
    enum { AUTO, ALWAYS, NEVER }; static std::atomic<int> paging;
    /// Bytes in the page file; 0: the notes are in memory.
    int64_t paged() const { return notes::get(all.paged); }
    /// Bytes of notes in memory.
    int64_t held() const { return notes::get(all.held); }
    static std::shared_ptr<Song> load(const std::string &path, const std::string &tmp, const Told &t);
    Song() {} ~Song(); Song(const Song &) = delete;
    std::string name;
    /// Microseconds to a unit of time: 10, and more for songs of over five hours.
    int unit = 10;
    int bin = 1000, tracks = 0, division = 0, format = 0, minNote = 127, maxNote = 0, colors = 0; int64_t notes = 0, events = 0, totalUs = 0, firstNoteUs = 0;
    /// All there is of the notes.
    notes::Score all;
    std::vector<int64_t> tempoTick, tempoUs, signTick, signUs; std::vector<int32_t> tempo, sign;

    int64_t passed(int64_t us) const { return us < 0 ? 0 : all.begun.at(all.binOf(us)); }
    int nps(int64_t us) const { return (int)(passed(us) - passed(us - 1000000)); }
    int polyphony(int64_t us) const { return us < 0 ? 0 : (int)(all.begun.at(all.binOf(us)) - all.ended.at(all.binOf(us))); }
    int maxNps(int64_t us) const { return us < 0 ? 0 : all.nps.at(all.binOf(us)); }
    int maxPoly(int64_t us) const { return us < 0 ? 0 : all.poly.at(all.binOf(us)); }
    int64_t ccPassed(int64_t us) const { return us < 0 ? 0 : all.ccs.at(all.binOf(us)); }
    static int last(const std::vector<int64_t> &a, int64_t us) { return (int)(std::upper_bound(a.begin(), a.end(), us) - a.begin()) - 1; }
    int tempoAt(int64_t us) const { return tempo[std::max(0, last(tempoUs, std::max<int64_t>(0, us)))]; }
    /// The pictures show the song from us on, and that much of it: what comes next is fetched from the page file before it is needed.
    void seen(int64_t us, int64_t span) const { eye = us; reach = span; }
    /// Less memory: of the page file less is kept in memory, and half of the notes that are in memory go there too.
    void less();
    /// Held (shared) by whoever looks at the notes.
    mutable std::shared_mutex looking; std::atomic<bool> moving{ false };
private:
    friend class Events; friend class Arts;
    void read(const Told &t); void fetch(); void rest();
    std::shared_ptr<File> file; std::vector<u8> whole; std::string tmp; mutable std::atomic<int64_t> eye{0}, reach{0}; std::thread fetcher; bool over = false;
};

/// A song's channel events in order, read from its file. One user each.
class Events {
public:
    explicit Events(std::shared_ptr<const Song> s) : song(s) { if (!f.make(&s->all, s->file ? s->file->fd : -1, s->whole.empty() ? nullptr : s->whole.data())) throw std::bad_alloc(); seek(0); }
    /// To the first event at us or later.
    void seek(int64_t us) { f.seek(us); }
    bool more() const { return f.more; }
    int32_t &time = f.time; uint32_t &msg = f.msg;     // the next one: in the song's units; status | data1 << 8 | data2 << 16
    void next() { f.next(); }
    /// The track the next one is from.
    int &track = f.track;
    /// What each channel (c * 131 + x) was last sent before the next event, or -1. x: controllers, then 128 program, 129 pressure, 130 bend.
    int32_t *const set = f.set;
private:
    std::shared_ptr<const Song> song; notes::Feed f;
};
