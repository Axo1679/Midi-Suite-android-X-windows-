#include "Syn.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
using namespace syn;
static int times(const Row &r) { return r.page == 1 ? SYSTEMS : 1; }
static std::string name(const Row &r, int n) { return std::to_string(r.page) + "." + r.key + (r.page == 1 ? std::to_string(n + 1) : ""); }
void Syn::defaults(int p) { for (const Row &r : ROWS) if (r.at >= 0 && (p < 0 || r.page == p)) for (int k = 0; k < times(r); k++) v[(size_t)(r.at + k * EACH)] = r.usual; }
double Syn::fit(const Row &r, double x) { if (std::isnan(x)) x = r.usual; if (r.kind != SLIDER) x = std::nearbyint(x); return std::max(r.lo, std::min(r.hi, x)); }
void Syn::set(const Row &r, int n, double x) {
    v[(size_t)(r.at + (r.page == 1 ? n * EACH : 0))] = fit(r, x); if (r.at != N_QUALITY) return;
    const int q = i(N_QUALITY); v[N_FX] = q > 0; v[N_STACK] = q >= 4; if (q == 0) return;
    static const double BLOOM[] = { 1.4, 2, 2.5, 3.2, 6 }, WIDE[] = { 16, 20, 24, 32, 64 }, MANY[] = { 8, 12, 16, 24, 32 }; v[N_BLOOM] = BLOOM[q - 1]; v[N_SPREAD] = WIDE[q - 1]; v[N_COUNT] = MANY[q - 1]; if (q < 5) return;
    for (int k : { N_LIT, N_GLOW, N_PARTS, N_BOLTS, N_HALO, N_RINGS, N_RAYS }) v[(size_t)k] = 1;
    for (const Row &o : ROWS) for (int k : { N_GLOW_BY, N_CORE, N_HALO_BY, N_RING_BY, N_RAY_BY, N_HIT, N_HIT_LONG, N_HIT_IN, N_HIT_PEAK, N_HIT_OUT, N_LAST }) if (o.at == k) v[(size_t)k] = o.hi;
    v[N_ADAPTIVE] = 0;
}
std::string Syn::save() const {
    std::string o; char b[40]; for (const Row &r : ROWS) if (r.at >= 0) for (int k = 0; k < times(r); k++) { const double x = v[(size_t)(r.at + k * EACH)]; if (x != r.usual) { snprintf(b, sizeof b, "=%.17g;", x); o += name(r, k) + b; } }
    return o;
}
void Syn::load(const std::string &s) {
    defaults(-1); std::map<std::string, std::pair<const Row *, int>> of; for (const Row &r : ROWS) if (r.at >= 0) for (int k = 0; k < times(r); k++) of[name(r, k)] = { &r, k };
    for (size_t a = 0, e; a < s.size(); a = e + 1) { e = s.find(';', a); if (e == std::string::npos) e = s.size(); const size_t q = s.find('=', a); if (q >= e) continue; const auto f = of.find(s.substr(a, q - a)); if (f == of.end()) continue; const std::string t = s.substr(q + 1, e - q - 1); char *z; const double x = strtod(t.c_str(), &z); if (z != t.c_str() && !*z && std::isfinite(x)) v[(size_t)(f->second.first->at + f->second.second * EACH)] = fit(*f->second.first, x); }
}
