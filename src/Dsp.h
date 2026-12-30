#pragma once
#include <algorithm>
#include <cmath>
#include <complex>

namespace hh {

struct Params {
    float inputDb = -6, impact = 0.5f, midAirDb = 0, highAirDb = 0, punch = 0.3f,
          width = 1.4f, bassDb = 3, mudDb = -3, vocalDb = 3, trebleDb = 2;
};

// RBJ cookbook biquad, stereo state. Changing coefficients keeps the state.
struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] = {}, z2[2] = {};
    void set(double B0, double B1, double B2, double A0, double A1, double A2) {
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }
    float run(float x, int ch) {
        const double y = b0 * x + z1[ch];
        z1[ch] = b1 * x - a1 * y + z2[ch];
        z2[ch] = b2 * x - a2 * y;
        return (float) y;
    }
    double gainDb(double w) const { // magnitude at w radians per sample
        const auto z = std::polar(1.0, -w);
        return 20 * std::log10(std::abs((b0 + (b1 + b2 * z) * z) / (1.0 + (a1 + a2 * z) * z)) + 1e-9);
    }
    void pass(double sr, double f, bool high) {
        const double w = 6.283185307179586 * f / sr, c = std::cos(w), al = std::sin(w) / 1.41421356;
        const double k = high ? 1 + c : 1 - c;
        set(k / 2, high ? -k : k, k / 2, 1 + al, -2 * c, 1 - al);
    }
    void bell(double sr, double f, double q, double db) {
        const double A = std::pow(10.0, db / 40), w = 6.283185307179586 * f / sr,
                     c = std::cos(w), al = std::sin(w) / (2 * q);
        set(1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    // s = 1 low shelf, s = -1 high shelf
    void shelf(double sr, double f, double db, double s) {
        const double A = std::pow(10.0, db / 40), w = 6.283185307179586 * f / sr,
                     c = std::cos(w), k = std::sqrt(A) * std::sin(w) * 1.41421356;
        set(A * ((A + 1) - s * (A - 1) * c + k), s * 2 * A * ((A - 1) - s * (A + 1) * c),
            A * ((A + 1) - s * (A - 1) * c - k), (A + 1) + s * (A - 1) * c + k,
            -s * 2 * ((A - 1) + s * (A + 1) * c), (A + 1) + s * (A - 1) * c - k);
    }
};

// Peaks since the last take(), for the window's graphs.
struct Meters { float level = 0, compDb = 0, limitDb = 0; };

class Engine {
public:
    Meters take() { const Meters m = meters; meters = {}; return m; }

    // EQ curve including the air boosts.
    double responseDb(double f) const {
        double db = 0;
        for (auto* b : { &hpf, &bass, &mud, &vocal, &treble, &airMid, &airHigh })
            db += b->gainDb(6.283185307179586 * f / sr);
        return db;
    }

    void prepare(double sampleRate) {
        const Params keep = target;
        *this = Engine();
        sr = sampleRate;
        target = cur = keep;
        hpf.pass(sr, 30, true);
        low.pass(sr, 200, false);
        sparkle.pass(sr, 3000, true);
        update();
    }

    // The first call after prepare() jumps to the values; later calls ramp.
    void set(const Params& p) {
        target = p;
        if (!started) { cur = p; started = true; update(); }
    }

    void process(float* left, float* right, int n) {
        for (int i = 0; i < n; ++i) {
            if (count++ % 32 == 0) smooth();

            float s[2] = { clean(left[i]), clean(right[i]) };
            float lo[2];
            for (int ch = 0; ch < 2; ++ch) {
                float x = hpf.run(s[ch] * inGain, ch);
                x = vocal.run(mud.run(bass.run(x, ch), ch), ch);
                x = airHigh.run(airMid.run(treble.run(x, ch), ch), ch);
                // shortcut: saturation without oversampling, add it if High Air sounds harsh
                const float b = sparkle.run(x, ch);
                s[ch] = x + harmonics * (b - std::tanh(3 * b) / 3);
                lo[ch] = low.run(s[ch], ch);
            }

            // Transient punch: fast minus slow envelope, on the low band only.
            const float lp = std::max(std::abs(lo[0]), std::abs(lo[1]));
            follow(fast, lp, fastAtk, fastRel);
            follow(slow, lp, slowAtk, slowRel);
            const float hit = std::max(fast - slow, 0.0f) / (fast + 1e-6f);
            for (int ch = 0; ch < 2; ++ch) s[ch] += lo[ch] * hit * cur.punch * 1.5f;

            // Compressor, up to 3:1 above -12 dB.
            follow(env, std::max(std::abs(s[0]), std::abs(s[1])), compAtk, compRel);
            const float over = std::max(20 * std::log10(env + 1e-7f) + 12, 0.0f);
            meters.level = std::max(meters.level, env);
            meters.compDb = std::max(meters.compDb, cur.impact * over * 2 / 3);
            const float g = std::pow(10.0f, cur.impact * (4 - over * 2 / 3) / 20);

            const float mid = (s[0] + s[1]) * 0.5f * g;
            const float side = (s[0] - s[1]) * 0.5f * g * cur.width;
            s[0] = mid + side; s[1] = mid - side;

            // Limiter: instant attack, smooth release.
            const float peak = std::max(std::abs(s[0]), std::abs(s[1]));
            const float need = peak > ceiling ? ceiling / peak : 1;
            lim = need < lim ? need : need + limRel * (lim - need);
            meters.limitDb = std::max(meters.limitDb, -20 * std::log10(lim + 1e-7f));
            left[i] = std::clamp(s[0] * lim, -ceiling, ceiling);
            right[i] = std::clamp(s[1] * lim, -ceiling, ceiling);
        }
    }

private:
    static constexpr float ceiling = 0.89125f; // -1 dB

    static float clean(float x) { return std::isfinite(x) ? std::clamp(x, -8.0f, 8.0f) : 0; }
    static void follow(float& e, float x, float atk, float rel) { e = x + (x > e ? atk : rel) * (e - x); }
    float coef(double seconds) const { return (float) std::exp(-1 / (seconds * sr)); }

    void smooth() {
        const float a = 1 - (float) std::exp(-32 / (0.02 * sr));
        for (auto m : { &Params::inputDb, &Params::impact, &Params::midAirDb, &Params::highAirDb,
                        &Params::punch, &Params::width, &Params::bassDb, &Params::mudDb,
                        &Params::vocalDb, &Params::trebleDb })
            cur.*m += a * (target.*m - cur.*m);
        update();
    }

    void update() {
        const float mid = std::clamp(cur.impact * 8 + cur.midAirDb, 0.0f, 12.0f);
        const float high = std::clamp(cur.impact * 8 + cur.highAirDb, 0.0f, 12.0f);
        inGain = std::pow(10.0f, cur.inputDb / 20);
        harmonics = high / 12;
        bass.shelf(sr, 80, cur.bassDb, 1);
        mud.bell(sr, 280, 1, cur.mudDb);
        vocal.bell(sr, 3500, 0.8, cur.vocalDb);
        treble.shelf(sr, 7000, cur.trebleDb, -1);
        airMid.bell(sr, 4000, 0.7, mid);
        airHigh.shelf(sr, 10000, high, -1);
        fastAtk = coef(0.001); fastRel = coef(0.06);
        slowAtk = coef(0.03); slowRel = coef(0.2);
        compAtk = coef(0.015); compRel = coef(0.15);
        limRel = coef(0.1);
    }

    double sr = 48000;
    Meters meters;
    Params target, cur;
    bool started = false;
    unsigned count = 0;
    Biquad hpf, bass, mud, vocal, treble, airMid, airHigh, sparkle, low;
    float inGain = 1, harmonics = 0, fast = 0, slow = 0, env = 0, lim = 1;
    float fastAtk = 0, fastRel = 0, slowAtk = 0, slowRel = 0, compAtk = 0, compRel = 0, limRel = 0;
};

} // namespace hh
