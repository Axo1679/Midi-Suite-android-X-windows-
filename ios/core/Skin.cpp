#include "Skin.h"
#include <zlib.h>
static std::unique_ptr<Skin> ALL[Skin::FILES]; static std::mutex OWN;
const Skin *Skin::of(int i) { std::lock_guard<std::mutex> l(OWN); return ALL[i].get(); }
/// The bytes from skip on, as many as to has room for.
bool Skin::some(std::vector<u8> &to, size_t skip) const {
    z_stream z = {}; if (inflateInit(&z) != Z_OK) return false; z.next_in = (Bytef *)file.data(); z.avail_in = (uInt)file.size(); std::vector<u8> first(skip); bool ok = true;
    for (int i = 0; i < 2 && ok; i++) { std::vector<u8> &o = i ? to : first; if (o.empty()) continue; z.next_out = o.data(); z.avail_out = (uInt)o.size(); while (z.avail_out) { const int r = inflate(&z, Z_NO_FLUSH); if (r == Z_STREAM_END) break; if (r != Z_OK) { ok = false; break; } } ok = ok && !z.avail_out; }
    inflateEnd(&z); return ok;
}
void Skin::add(int i, const u8 *file, size_t n) {
    std::unique_ptr<Skin> s(new Skin); s->file.assign(file, file + n); std::vector<u8> b(16); if (!s->some(b, 0)) return; int32_t v[4]; memcpy(v, b.data(), 16); s->w = v[0]; s->h = v[1]; s->sizes = v[3];
    if (v[0] < 1 || v[1] < 1 || v[0] > 4096 || v[1] > 4096 || v[2] < 73 || v[2] > 999 || v[3] < 1 || v[3] > 9) return;
    b.assign((size_t)v[2] * v[3] * 8, 0); if (!s->some(b, 16)) return; s->at.resize(b.size() / 2); memcpy(s->at.data(), b.data(), b.size()); s->head = 16 + (int)b.size();
    std::lock_guard<std::mutex> l(OWN); if (!ALL[i]) ALL[i] = std::move(s);
}
std::shared_ptr<const std::vector<uint32_t>> Skin::pixels(bool keep) const {
    std::lock_guard<std::mutex> l(m); if (kept) return kept; std::vector<u8> b((size_t)w * h * 4); auto o = std::make_shared<std::vector<uint32_t>>(); if (some(b, (size_t)head)) { o->resize((size_t)w * h); memcpy(o->data(), b.data(), b.size()); } if (keep) kept = o; return o;
}
