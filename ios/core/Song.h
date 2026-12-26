// A MIDI file ready to play and draw, of any size. Its events are never all in memory: Events reads them from the file as they are
// needed. The notes are in memory while there is room, and in a temporary file for songs with more of them than that.
#pragma once
#include "Unpack.h"
#include <climits>
#include <unordered_map>

/// A note, its times in Song::unit. An end before the start: never let go, not drawn.
struct Note { int32_t start, end; uint16_t color; u8 velocity, spare; };

class Song;
/// The notes of a song, in blocks of 1 << shift of a key's, each packed into as few bits as its notes need: three to four bytes a note in a dense song, where they were
/// twelve. The blocks are in memory, and from where that has no more room on in a temporary file.
class Notes {
public:
    Notes(const Song &s, const std::string &tmp, int64_t memory);
    ~Notes();
    /// Bytes in the file, and in memory.
    int64_t paged = 0, held = 0;
    // --- while the song is loaded, by one thread at a time:
    /// n more notes of a key (after those before). An end below 0: not known yet, ends() tells it.
    void add(int key, const Note *x, int n);
    /// Note rel of a key that has no end yet.
    Note &open(int key, int64_t rel);
    void ends(int key, int64_t rel, int32_t end);
    /// All is there.
    void done();
    // --- after that, by any:
    void unpack(int64_t block, int n, Note *to, std::shared_ptr<void> &keep, int64_t &kept);
private:
    static const int CHUNK = 1 << 18;       // (words: 1 MB)
    struct Raw { std::vector<Note> n; int missing = 0; };
    void pack(int64_t block, const Note *x, int n); uint32_t *room(int words, uint32_t &at); void close();
    const Song &s; const std::string tmp; const int64_t memory; std::vector<std::shared_ptr<void>> chunk; std::vector<uint32_t> at; std::vector<Raw *> now; std::vector<int64_t> have; std::unordered_map<int64_t, std::unique_ptr<Raw>> wait; std::vector<std::unique_ptr<Raw>> spare;
    int fd = -1, used = CHUNK; bool file = false; std::vector<uint64_t> seen; uint64_t tick = 0; int maps = 0; std::mutex m;
};
/// One user's sight of the notes: keeps the block it last looked at, unpacked.
class NoteView {
public:
    explicit NoteView(const Song *s = nullptr) : s(s) {}
    const Note &operator[](int64_t i) { if (i < lo || i >= hi) move(i); return base[i - lo]; }
    void over(const Song *o) { if (s != o) { s = o; lo = hi = 0; keep.reset(); kept = -1; key = -1; } }
private:
    void move(int64_t i);
    const Song *s; const Note *base = nullptr; int64_t lo = 0, hi = 0, kept = -1; int key = -1; std::vector<Note> own; std::shared_ptr<void> keep;
};

class Song {
public:
    /// Most bytes of notes kept in memory; set by the app.
    static int64_t memory;
    /// Where the notes of songs go that are opened from now on: into a file on storage when they are many beside the memory, always, or never.
    enum { AUTO, ALWAYS, NEVER }; static std::atomic<int> paging;
    /// Bytes in the page file; 0: the notes are in memory.
    int64_t paged() const { return note->paged; }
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
    int bin = 1000; std::vector<uint32_t> begun, ended, ccs; std::vector<int32_t> maxNps_, maxPoly_;

    int64_t passed(int64_t us) const { return us < 0 ? 0 : begun[binOf(us)]; }
    int nps(int64_t us) const { return (int)(passed(us) - passed(us - 1000000)); }
    int polyphony(int64_t us) const { return us < 0 ? 0 : (int)((int64_t)begun[binOf(us)] - ended[binOf(us)]); }
    int maxNps(int64_t us) const { return us < 0 ? 0 : maxNps_[binOf(us)]; }
    int maxPoly(int64_t us) const { return us < 0 ? 0 : maxPoly_[binOf(us)]; }
    int64_t ccPassed(int64_t us) const { return us < 0 ? 0 : ccs[binOf(us)]; }
    static int last(const std::vector<int64_t> &a, int64_t us) { return (int)(std::upper_bound(a.begin(), a.end(), us) - a.begin()) - 1; }
    int tempoAt(int64_t us) const { return tempo[std::max(0, last(tempoUs, std::max<int64_t>(0, us)))]; }
    /// The first note of key k that starts after unit time t.
    int64_t noteAfter(NoteView &v, int k, int t) const;
private:
    friend class Events; friend class Notes; friend class NoteView;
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
    /// The track the next one is from.
    int track = 0;
    /// What each channel (c * 131 + x) was last sent before the next event, or -1. x: controllers, then 128 program, 129 pressure, 130 bend.
    std::vector<int32_t> set;
    struct Track;
private:
    friend class Song; struct Merge;
    std::shared_ptr<const Song> song; std::unique_ptr<Merge> m; bool has = false; size_t tempo = 0; int64_t tick = -1;
};
