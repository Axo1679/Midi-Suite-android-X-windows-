// Soundfont Combiner's engine: the port of the Android app's engine/ (itself ported from the original's C#), giving the same files.
// Errors are thrown as Fail, with words for the user.
#pragma once
#include "Base.h"

namespace combine {
typedef std::function<void(const std::string &)> Log;

// ---- names and numbers, as the original writes them
/// v with least to most decimals; plus: + before positive ones.
std::string number(double v, int least, int most, bool plus = false);
std::string size(int64_t bytes);
std::string stem(const std::string &path); std::string ext(const std::string &path); std::string folder(const std::string &path);
bool isFile(const std::string &path); int64_t fileSize(const std::string &path);

// ---- Combine
/// maxBytes 0: never split. levels in percent.
std::string mergeSf2(const std::vector<std::string> &in, const std::string &out, const std::string &name, bool renumber, int64_t maxBytes, const std::vector<int> &levels, const Log &log);
std::string mergeSfz(const std::vector<std::string> &in, const std::string &out, const std::vector<int> &levels, const Log &log);

// ---- Change bit depth
std::string inspectSf2(const std::string &path, bool *has24); std::string inspectSfz(const std::string &path);
std::string depthSf2(const std::string &in, const std::string &out, int bits, bool dither, const Log &log);
std::string depthSfz(const std::string &in, const std::string &out, int bits, bool dither, const Log &log);

// ---- SF2v2
enum { INT = 1, FLOAT = 3 };
extern const char *const DEPTHS[6]; extern const int DEPTH_FORMAT[6], DEPTH_BITS[6];
class Out;
struct Preset { std::string name; int64_t program = 0, bank = 0, zoneStart = 0, zoneCount = 0, flags = 0; };
struct Zone { int64_t genStart = 0, genCount = 0, modStart = 0, modCount = 0; };
struct Gen { int oper, amount; };
struct Mod { int src, dest, amount, amtSrc, trans; };
struct Inst { std::string name; int64_t zoneStart = 0, zoneCount = 0; };
typedef std::function<std::vector<double>()> Reader;
struct Sample { std::string name; int64_t dataOffset = 0, frames = 0, loopStart = 0, loopEnd = 0, rate = 44100, link = 0; int pitch = 60, correction = 0, type = 1, format = INT, bits = 16; std::function<void(Out &)> writer; };
struct Bank {
    std::string name, comment, author; std::vector<Preset> presets; std::vector<Zone> pzones, izones; std::vector<Gen> pgens, igens; std::vector<Mod> pmods, imods; std::vector<Inst> insts; std::vector<Sample> samples;
    int64_t dataStart = 0, dataLength = 0, playStart = 0, playLength = 0; int flags = 0;
};
Bank readV2(const std::string &path);
/// What an SF2v2 is; deep: whether any sample has more than 16 bits.
std::string describeV2(const std::string &path, bool *deep);

struct Eq {
    static const double HZ[10]; static const char *const NAMES[10]; static const int GAINS[10][10], LOW[10], HIGH[10];
    double gainDb[10] = {}, lowCut = 0, highCut = 0, outputDb = 0; bool autoPreamp = false;
    bool flat() const; double total() const; std::string describe() const; void apply(std::vector<double> &x, int64_t rate, int64_t ls, int64_t le) const;
private:
    mutable double pre = NAN;
};
struct Upscale {
    int factor = 1; bool removeDc = false, normalize = false; int exciter = 0; double gain = 1; bool useEq = false; Eq eq;
    bool hasEq() const { return useEq && !eq.flat(); } bool active() const { return factor > 1 || removeDc || normalize || exciter > 0 || hasEq(); }
    std::string describe() const;
};
/// depth: a number of DEPTHS, or -1 as the source is.
std::string sf2ToV2(const std::string &in, const std::string &out, int depth, Upscale up, const Log &log);
std::string v2ToSf2(const std::string &in, const std::string &out, bool bits24, const Log &log);
std::string upscale(const std::string &in, const std::string &out, int depth, Upscale up, const Log &log);
struct Wav { std::string path; int channels = 0, tag = 0, bits = 0, root = 60; int64_t rate = 0, frames = 0, dataOffset = 0, loopStart = 0, loopEnd = 0; bool hasLoop = false; std::string info() const; };
Wav probe(const std::string &path);
std::string build(std::vector<Wav> wavs, const std::string &out, std::string name, bool oneInstrument, int depth, Upscale up, const Log &log);
}
