// Offline self-test for the Clarity-XL engine.
#include "SpectralEngine.h"
#include <cstdio>
#include <cmath>
#include <random>

using namespace clarity;

static double rms (const std::vector<float>& v, size_t from)
{
    double s = 0; size_t n = 0;
    for (size_t i = from; i < v.size(); ++i) { s += (double) v[i] * v[i]; ++n; }
    return std::sqrt (s / std::max<size_t> (1, n));
}

static void run (SpectralEngine& e, std::vector<float>& L, std::vector<float>& R, const EngineParams& p)
{
    const int block = 480;
    for (size_t pos = 0; pos < L.size(); pos += block)
    {
        const int n = (int) std::min<size_t> (block, L.size() - pos);
        float* ch[2] = { L.data() + pos, R.data() + pos };
        e.process (ch, 2, n, p);
    }
}

int main()
{
    const double sr = 48000.0;
    const size_t N = (size_t) (sr * 4);
    std::mt19937 rng (1);
    std::normal_distribution<float> nd (0.0f, 1.0f);

    // Test signal: chord + drum-like clicks + modulated HF "shimmer" + a resonance whistle
    // birdies: short random tones 4-11 kHz, re-drawn every 25 ms
    std::vector<float> birdies (N, 0.0f);
    {
        std::uniform_real_distribution<double> uf (4000.0, 11000.0), ua (0.0, 0.03);
        double f[4] = {}, a[4] = {}, ph[4] = {};
        for (size_t i = 0; i < N; ++i)
        {
            if (i % 1200 == 0) for (int j = 0; j < 4; ++j) { f[j] = uf (rng); a[j] = ua (rng); }
            double b = 0; for (int j = 0; j < 4; ++j) { ph[j] += 2 * M_PI * f[j] / sr; b += a[j] * std::sin (ph[j]); }
            birdies[i] = (float) b;
        }
    }
    std::vector<float> src (N);
    for (size_t i = 0; i < N; ++i)
    {
        const double t = (double) i / sr;
        double s = 0.15 * std::sin (2 * M_PI * 220 * t) + 0.1 * std::sin (2 * M_PI * 277.2 * t) + 0.08 * std::sin (2 * M_PI * 329.6 * t);
        if (i % 24000 < 200) s += 0.4 * nd (rng) * std::exp (-(double) (i % 24000) / 40.0);
        const double am = 0.5 + 0.5 * std::sin (2 * M_PI * 13 * t) * std::sin (2 * M_PI * 3.1 * t);
        s += 0.02 * am * nd (rng) * std::sin (2 * M_PI * 7000 * t);        // shimmer-ish band
        s += birdies[i];                                                      // AI "birdies"
        s += 0.004 * nd (rng);                                                // dense noise floor
        s += 0.05 * std::sin (2 * M_PI * 3150 * t);                          // stationary whistle
        src[i] = (float) s;
    }

    int fails = 0;

    // 1) Null test: strength 0, resonance 0 -> output == input delayed by latency
    {
        SpectralEngine e; e.prepare (sr, 512, 2);
        EngineParams p; p.strength = 0; p.resDepth = 0; p.kneeDb = 0;
        auto L = src, R = src;
        run (e, L, R, p);
        const int lat = e.getLatencySamples();
        double err = 0, ref = 0;
        for (size_t i = (size_t) lat * 2; i < N; ++i) { const double d = L[i] - src[i - (size_t) lat]; err += d * d; ref += (double) src[i - (size_t) lat] * src[i - (size_t) lat]; }
        const double nullDb = 10 * std::log10 (err / ref + 1e-30);
        std::printf ("[1] null test (latency %d): residual %.1f dB  %s\n", lat, nullDb, nullDb < -80 ? "OK" : "FAIL");
        fails += nullDb < -80 ? 0 : 1;
    }

    // 2) Default settings reduce something, delta + output == input
    {
        SpectralEngine e1, e2; e1.prepare (sr, 512, 2); e2.prepare (sr, 512, 2);
        EngineParams p; p.strength = 1.5f; p.resDepth = 0.8f;
        auto L1 = src, R1 = src, L2 = src, R2 = src;
        run (e1, L1, R1, p);
        EngineParams pd = p; pd.delta = true;
        run (e2, L2, R2, pd);
        const int lat = e1.getLatencySamples();
        double err = 0, ref = 0;
        for (size_t i = (size_t) lat * 2; i < N; ++i) { const double d = (L1[i] + L2[i]) - src[i - (size_t) lat]; err += d * d; ref += (double) src[i - (size_t) lat] * src[i - (size_t) lat]; }
        const double sumDb = 10 * std::log10 (err / ref + 1e-30);
        const double deltaRel = 20 * std::log10 (rms (L2, (size_t) lat * 2) / rms (src, 0));
        std::printf ("[2] out+delta reconstruct: %.1f dB %s | removed energy %.1f dB rel. input | max red %.1f dB\n",
                     sumDb, sumDb < -80 ? "OK" : "FAIL", deltaRel, e1.getMaxReductionDb());
        fails += sumDb < -80 ? 0 : 1;
        fails += (deltaRel < -45 || deltaRel > -3) ? 1 : 0;

        // how much was taken from the whistle vs the chord? (Goertzel-ish via correlation)
        auto toneLevel = [&] (const std::vector<float>& v, double f) {
            double c = 0, s = 0; for (size_t i = N / 2; i < N; ++i) { const double t = (double) i / sr; c += v[i] * std::cos (2 * M_PI * f * t); s += v[i] * std::sin (2 * M_PI * f * t); }
            return 20 * std::log10 (std::sqrt (c * c + s * s) / (double) (N / 2) * 2 + 1e-12); };
        std::vector<float> srcDel (N, 0.0f); for (size_t i = (size_t) lat; i < N; ++i) srcDel[i] = src[i - (size_t) lat];
        std::printf ("    220 Hz chord tone: %.1f -> %.1f dB | 3150 Hz whistle: %.1f -> %.1f dB\n",
                     toneLevel (srcDel, 220), toneLevel (L1, 220), toneLevel (srcDel, 3150), toneLevel (L1, 3150));
    }

    // 2b) Breakdown: which part touches what
    {
        auto toneLevel = [&] (const std::vector<float>& v, double f) {
            double c = 0, s = 0; for (size_t i = N / 2; i < N; ++i) { const double t = (double) i / sr; c += v[i] * std::cos (2 * M_PI * f * t); s += v[i] * std::sin (2 * M_PI * f * t); }
            return 20 * std::log10 (std::sqrt (c * c + s * s) / (double) (N / 2) * 2 + 1e-12); };
        auto bandRms = [&] (const std::vector<float>& v, int lat) {
            // energy of shimmer component estimate: highpass-ish difference at 7 kHz region via simple 2nd-diff
            double e = 0; for (size_t i = N / 2; i + 2 < N; ++i) { const double d = v[i] - 2 * v[i + 1] + v[i + 2]; e += d * d; } (void) lat; return 10 * std::log10 (e + 1e-20); };
        struct Cfg { const char* n; float st, rd; } cfgs[] = { {"art only", 1.5f, 0.0f}, {"res only", 0.0f, 0.8f}, {"both", 1.5f, 0.8f} };
        std::vector<float> ref = src; { SpectralEngine e; e.prepare (sr, 512, 2); EngineParams p; p.strength=0; p.resDepth=0; p.kneeDb=0; auto R = ref; run (e, ref, R, p); }
        for (auto& c : cfgs) {
            SpectralEngine e; e.prepare (sr, 512, 2); EngineParams p; p.strength = c.st; p.resDepth = c.rd;
            auto L = src, R = src; run (e, L, R, p);
            std::printf ("    %-8s chord220 %+.1f  chord330 %+.1f  whistle %+.1f  HF(shimmer) %+.1f dB\n", c.n,
                toneLevel (L,220)-toneLevel (ref,220), toneLevel (L,329.6)-toneLevel (ref,329.6), toneLevel (L,3150)-toneLevel (ref,3150), bandRms (L,0)-bandRms (ref,0));
        }
    }

    // 3) Mono + 96 kHz + bypass
    {
        SpectralEngine e; e.prepare (96000.0, 256, 1);
        EngineParams p; p.bypass = true;
        std::vector<float> m (96000, 0.0f); for (size_t i = 0; i < m.size(); ++i) m[i] = std::sin ((float) i * 0.01f);
        auto o = m; float* ch[1] = { o.data() };
        e.process (ch, 1, (int) o.size(), p);
        const int lat = e.getLatencySamples();
        double err = 0; for (size_t i = (size_t) lat; i < m.size(); ++i) err = std::max (err, (double) std::abs (o[i] - m[i - (size_t) lat]));
        std::printf ("[3] 96k mono bypass latency %d, max err %.2e %s\n", lat, err, err < 1e-6 ? "OK" : "FAIL");
        fails += err < 1e-6 ? 0 : 1;
    }

    std::printf (fails == 0 ? "ALL TESTS PASSED\n" : "%d TEST(S) FAILED\n", fails);
    return fails;
}
