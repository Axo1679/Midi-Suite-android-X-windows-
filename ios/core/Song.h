// A MIDI file ready to play and draw, of any size. Its events are never all in memory: Events reads them from the file as they are
// needed. The notes are in memory while there is room, and in a temporary file for songs with more of them than that.
#pragma once
#include "Unpack.h"
#include <climits>

/// A note, its times in Song::unit. An end before the start: never let go, not drawn.
struct Note { int32_t start, end; uint16_t color; u8 velocity, spare; };

/// The notes of a song, each key's one after another.
class Notes {
public:
    Notes(int64_t count, const std::string &tmp, int64_t memory);
    ~Notes();
    const int64_t count; bool onDisk() const { return fd >= 0; }
private:
    friend class NoteView;
    static const int64_t PIECE = 1 << 18;       // (in the file: notes mapped at a time, 3 MB of them)
    struct Piece { Note *p; bool mapped; ~Piece(); };
    std::shared_ptr<Piece> get(int64_t n);
    int fd = -1; std::vector<std::shared_ptr<Piece>> pieces; std::vector<uint64_t> used; uint64_t tick = 0; int open = 0; std::mutex m;
};
/// One user's sight of the notes: keeps hold of the piece it last looked at.
class NoteView {
public:
    explicit NoteView(Notes *n = nullptr) : n(n) {}
    Note &operator[](int64_t i) { if (i < lo || i >= hi) move(i); return base[i - lo]; }
    /// How many notes from i on are together in memory.
    int64_t left(int64_t i) { if (i < lo || i >= hi) move(i); return hi - i; }
    void over(Notes *o) { if (n != o) { n = o; lo = hi = 0; keep.reset(); } }
private:
    void move(int64_t i);
    Notes *n; Note *base = nullptr; int64_t lo = 0, hi = 0; std::shared_ptr<Notes::Piece> keep;
};

class Song {
public:
    /// Most bytes of notes kept in memory; set by the app.
    static int64_t memory;
    /// Where the notes of songs go that are opened from now on: into a file on storage when they are many beside the memory, always, or never.
    enum { AUTO, ALWAYS, NEVER }; static std::atomic<int> paging;
    /// Bytes in the page file; 0: the notes are in memory.
    int64_t paged() const { return note->onDisk() ? note->count * (int64_t)sizeof(Note) : 0; }
    static std::shared_ptr<Song> load(const std::string &path, const std::string &tmp, const Told &t);
    std::string name;
    /// Microseconds to a unit of time: 10, and more for songs of over five hours.
    int unit = 10;
    int tracks = 0, division = 0, format = 0, minNote = 127, maxNote = 0, colors = 0; int64_t notes = 0, events = 0, totalUs = 0, firstNoteUs = 0;
    /// Each key's notes from keyAt[k] to keyAt[k + 1], by start.
    int64_t keyAt[129] = {}; std::unique_ptr<Notes> note;
    /// In each block of 1 << shift of a key's notes: the first start, the latest end, and the latest end in all its blocks so far.
    int shift = 6; int64_t blockAt[129] = {}; std::vector<int32_t> blockFirst, blockMax, blockPeak;
    std::vector<int64_t> tempoTick, tempoUs, signTick, signUs; std::vector<int32_t> tempo, sign;
    int bin = 1000; std::vector<int64_t> begun, ended, ccs; std::vector<int32_t> maxNps_, maxPoly_;

    int64_t passed(int64_t us) const { return us < 0 ? 0 : begun[binOf(us)]; }
    int nps(int64_t us) const { return (int)(passed(us) - passed(us - 1000000)); }
    int polyphony(int64_t us) const { return us < 0 ? 0 : (int)(begun[binOf(us)] - ended[binOf(us)]); }
    int maxNps(int64_t us) const { return us < 0 ? 0 : maxNps_[binOf(us)]; }
    int maxPoly(int64_t us) const { return us < 0 ? 0 : maxPoly_[binOf(us)]; }
    int64_t ccPassed(int64_t us) const { return us < 0 ? 0 : ccs[binOf(us)]; }
    static int last(const std::vector<int64_t> &a, int64_t us) { return (int)(std::upper_bound(a.begin(), a.end(), us) - a.begin()) - 1; }
    int tempoAt(int64_t us) const { return tempo[std::max(0, last(tempoUs, std::max<int64_t>(0, us)))]; }
    /// The first note of key k that starts after unit time t.
    int64_t noteAfter(NoteView &v, int k, int t) const;
private:
    friend class Events;
    struct Span { int64_t from, to; int color[16]; };
    /// Where the reading of the file can be taken up again.
    struct Mark { struct At { int64_t pos, tick; int running; }; int64_t tick; int32_t time; std::vector<At> at; std::vector<int32_t> set; };
    void read(const Told &t, const std::string &tmp);
    int64_t usOf(int64_t tick, size_t &tempoAt) const;
    std::shared_ptr<File> file; std::vector<u8> whole; std::vector<Span> spans; std::vector<int64_t> tempoSum; int64_t per100 = 0; std::vector<Mark> marks;
    int binOf(int64_t us) const { return (int)std::min<int64_t>((int64_t)begun.size() - 1, us / bin); }
};

/// A song's channel events in order, read from its file. One user each.
class Events {
public:
    explicit Events(std::shared_ptr<const Song> s);
    ~Events();
    /// To the first event at us or later.
    void seek(int64_t us);
    bool more() const { return has; }
    int32_t time = 0; uint32_t msg = 0;     // the next one: in the song's units; status | data1 << 8 | data2 << 16
    void next();
    /// What each channel (c * 131 + x) was last sent before the next event, or -1. x: controllers, then 128 program, 129 pressure, 130 bend.
    std::vector<int32_t> set;
    struct Track;
private:
    friend class Song; struct Merge;
    std::shared_ptr<const Song> song; std::unique_ptr<Merge> m; bool has = false; size_t tempo = 0; int64_t tick = -1;
};
