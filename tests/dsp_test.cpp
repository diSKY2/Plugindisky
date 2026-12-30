#undef NDEBUG
#include "../src/Dsp.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <vector>

using Buf = std::vector<float>;
static double sr;

static Buf sine(double f, float amp, double sec = 1) {
    Buf b((size_t) (sr * sec));
    for (size_t i = 0; i < b.size(); ++i) b[i] = amp * (float) std::sin(6.283185307179586 * f * i / sr);
    return b;
}
static Buf run(hh::Params p, Buf in) {
    hh::Engine e; e.prepare(sr); e.set(p);
    Buf r = in;
    e.process(in.data(), r.data(), (int) in.size());
    return in;
}
static double rmsDb(const Buf& b) { // second half, after filters settle
    double s = 0;
    for (size_t i = b.size() / 2; i < b.size(); ++i) s += (double) b[i] * b[i];
    return 10 * std::log10(s / (b.size() - b.size() / 2) + 1e-20);
}
static float peak(const Buf& b, size_t n) {
    float m = 0;
    for (size_t i = 0; i < n && i < b.size(); ++i) m = std::max(m, std::abs(b[i]));
    return m;
}
static hh::Params flat() {
    hh::Params p;
    p.inputDb = p.impact = p.punch = p.bassDb = p.mudDb = p.vocalDb = p.trebleDb = 0;
    p.width = 1;
    return p;
}

int main() {
    for (double rate : { 44100.0, 48000.0, 96000.0 }) {
        sr = rate;

        hh::Params max;
        max.inputDb = 12; max.impact = 1; max.midAirDb = max.highAirDb = 6; max.punch = 1;
        max.width = 2; max.bassDb = max.mudDb = max.vocalDb = max.trebleDb = 12;
        Buf sq = sine(100, 1);
        for (auto& v : sq) v = v >= 0 ? 1.0f : -1.0f;
        assert(peak(run(max, sq), sq.size()) <= 0.8913f);

        hh::Engine e; e.prepare(sr); e.set(hh::Params());
        Buf bad(512, std::numeric_limits<float>::quiet_NaN()), badR = bad;
        e.process(bad.data(), badR.data(), 512);
        Buf l = sine(440, 0.3f), r = l;
        e.process(l.data(), r.data(), (int) l.size());
        for (float v : l) assert(std::isfinite(v));
        assert(rmsDb(l) > -40);

        assert(std::abs(rmsDb(run(flat(), sine(1000, 0.2f))) - rmsDb(sine(1000, 0.2f))) < 0.2);

        hh::Params air = flat(), full = flat();
        full.impact = 1;
        for (double f : { 4000.0, 12000.0 })
            assert(rmsDb(run(full, sine(f, 0.02f))) - rmsDb(run(air, sine(f, 0.02f))) > 2);

        hh::Params hit = flat();
        hit.punch = 1;
        const size_t onset = (size_t) (sr * 0.03);
        assert(peak(run(hit, sine(60, 0.3f)), onset) > peak(run(flat(), sine(60, 0.3f)), onset) * 1.1f);

        hh::Engine k; k.prepare(sr); k.set(flat());
        Buf a = sine(200, 0.3f), b = a;
        const int half = (int) a.size() / 2;
        k.process(a.data(), b.data(), half);
        k.set(full);
        k.process(a.data() + half, b.data() + half, (int) a.size() - half);
        for (size_t i = 1; i < a.size(); ++i) assert(std::abs(a[i] - a[i - 1]) < 0.2f);

        hh::Params boost = flat();
        boost.bassDb = 12;
        hh::Engine v; v.prepare(sr); v.set(boost);
        assert(std::abs(v.responseDb(1000)) < 0.5 && v.responseDb(40) > 6);

        hh::Engine m; m.prepare(sr); m.set(max);
        Buf x = sq, y = sq;
        m.process(x.data(), y.data(), (int) x.size());
        const auto got = m.take();
        assert(got.level > 0.5f && got.compDb > 1 && got.limitDb > 1);
        assert(m.take().limitDb == 0);
    }
    std::puts("ok");
}
