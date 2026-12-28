// A video's pictures worked out before they are drawn: the port of the Android app's app/Early.java.
#pragma once
#include "Sparks.h"
#include "Settings.h"

/// Several pictures at once, each on a thread of its own, while the graphics chip is at the ones before them. What comes out is the same as if they were made one after another.
class Early {
public:
    /// All that the processor has to do for one picture.
    struct Shot {
        Scene scene; Trail trail; Quads q; Sparks sparks, flat; explicit Shot(std::shared_ptr<Song> s) : scene(s), trail(s, &scene), sparks(s), flat(s) {}        // (sparks: of the 3D view; flat: of the other)
        /// Whether it has this very picture; deep: that of the 3D view.
        bool is(int W, int H, int N, int64_t t, bool deep) const { return made && w == W && h == H && (deep ? space : plane && n == N) && time == t; }
        /// w, h: the whole picture; n: for the flat view.
        void make(const Settings &s, int w, int h, int n, int64_t time);
    private:
        int64_t time = 0; int w = 0, h = 0, n = 0; bool space = false, plane = false, made = false;
    };
    /// How many pixels across are drawn for one in the flat view; the painter may find out that it has to be fewer.
    std::atomic<int> n;
    /// s has to stay as it is. at: a picture's time.
    Early(std::shared_ptr<Song> song, const Settings &s, int w, int h, int n, int64_t frames, std::function<int64_t(int64_t)> at);
    ~Early();
    /// Picture f; it stays as it is until done.
    Shot &take(int64_t f);
    /// All up to picture f are drawn.
    void done(int64_t f);
private:
    void work(size_t me); const Settings &set; const int w, h; const int64_t frames; const std::function<int64_t(int64_t)> at; std::vector<std::unique_ptr<Shot>> shots; std::vector<int64_t> ready; int64_t gone = 0; bool over = false; std::exception_ptr bad;
    std::mutex m; std::condition_variable go; std::vector<std::thread> threads;
};
