#pragma once
// Clarity-XL band splitter with selectable filter character.
//  MinPhase : Linkwitz-Riley 24 dB/oct IIR (zero added phase delay, allpass-compensated)
//  Analog   : Linkwitz-Riley 12 dB/oct IIR (gentle analog-style overlap)
//  Mixed    : IIR (min phase) for crossovers below 'mixHz', linear phase above
//  Linear   : linear-phase FIR (LR magnitude, Hann window -> short, symmetric ringing)
// The FIR part is complementary (bands = differences of low-passes), so the band sum
// is always exact: a pure delay (linear) or delay + allpass (IIR crossovers).
// Latency is constant (FIR centre + partition) in every mode, so switching never moves PDC.
// IIR-only (LIVE): prepare with firLength 0 -> no FIR, zero latency; Linear and Mixed fall back
// to MinPhase (Analog stays Analog).

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <functional>
#include <vector>

namespace clarity
{

enum class XoverMode { MinPhase = 0, Analog, Mixed, Linear };

struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    inline float process (float x) noexcept
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void reset() noexcept { z1 = z2 = 0; }
};

// Uniform-partitioned overlap-save convolution of one input with up to maxIRs impulse
// responses (they share the input spectrum). Latency = block size. IR changes crossfade.
class PartitionedFir
{
public:
    static constexpr int maxIRs = 3;
    void prepare (int irLength, int blockSize, int numChannels);
    // each irLength long; returns false while a previous change is still crossfading
    bool setIRs (const std::vector<std::vector<float>>& irs);
    // processes one sample of one channel; outputs one sample per IR
    inline void push (int ch, float x, float* out) noexcept
    {
        auto& c = chans[(size_t) ch];
        c.in[(size_t) (B + c.fill)] = x;
        for (int j = 0; j < numIRs; ++j) out[j] = c.out[(size_t) j][(size_t) c.fill];
        if (++c.fill >= B) { compute (c); c.fill = 0; }
    }
    int  getLatency() const noexcept { return B; }
    int  getNumIRs() const noexcept { return numIRs; }
    void reset();

private:
    struct Spec                                       // split complex spectrum (SIMD friendly)
    {
        std::vector<float> re, im;
        void assign (size_t n) { re.assign (n, 0.0f); im.assign (n, 0.0f); }
        void clear() { std::fill (re.begin(), re.end(), 0.0f); std::fill (im.begin(), im.end(), 0.0f); }
    };
    struct Chan
    {
        std::vector<float> in, work;
        std::vector<Spec> fdl;                       // [P] input spectra
        std::array<std::vector<float>, maxIRs> out;  // [B]
        int fill = 0, pos = 0;
        int gen = 0;                                 // spectra generation this channel uses
    };
    void compute (Chan&) noexcept;
    void spectra (const std::vector<float>& ir, std::vector<Spec>& dst);
    void toSpec (const float* interleaved, Spec& dst) const noexcept;
    void inverse (const Spec& src, float* outB) noexcept;
    void convolve (const Chan& c, const std::vector<Spec>& Hj, Spec& dst) noexcept;

    int N = 0, B = 128, P = 1, numIRs = 0;
    std::unique_ptr<juce::dsp::FFT> fft;
    // two generations of IR spectra: [gen & 1][ir][partition][bin]
    std::array<std::array<std::vector<Spec>, maxIRs>, 2> H;
    std::array<int, 2> slotIRs { 0, 0 };
    int gen = 0;
    std::vector<Chan> chans;
    Spec acc, acc2;
    std::vector<float> tmp;
};

class BandSplitter
{
public:
    static constexpr int maxX = 3, maxBands = 4;
    struct Config
    {
        XoverMode mode = XoverMode::MinPhase;
        std::array<float, maxX> hz { 150.0f, 1200.0f, 6000.0f };
        float mixHz = 140.0f;   // Mixed: below = min phase, above = linear phase
        int slope = 4;          // FIR magnitude order: 2 / 4 / 8 (12 / 24 / 48 dB/oct)
    };

    // numX crossovers -> numX+1 bands. firLength / block decide the FIR latency (0 = IIR only).
    void prepare (double sampleRate, int numChannels, int numX, int firLength, int block);
    int  getLatency() const noexcept { return D; }
    int  getNumBands() const noexcept { return K + 1; }
    void setConfig (const Config&);   // cheap when nothing changed
    void reset();
    // in: [ch][n], bands: [band][ch] -> n samples each
    void process (const float* const* in, int numChannels, int n, float* const* const* bands) noexcept;

    // linear-phase low-pass with LR-shaped magnitude 1/(1+(f/fc)^order), length N, centre N/2
    static void designLowpass (std::vector<float>& h, double sr, float fc, int order, int N);
    // generic linear-phase FIR from a zero-phase magnitude response (Hann window, centre N/2)
    static void designFromMagnitude (std::vector<float>& h, double sr, int N, const std::function<double (double)>& mag, bool unityDc);
    // minimum-phase FIR with the same magnitude (homomorphic / real-cepstrum method): no pre-ringing,
    // almost no delay - used by LIVE mode instead of the linear-phase design
    static void designMinPhaseFromMagnitude (std::vector<float>& h, double sr, int N, const std::function<double (double)>& mag);
    static void designBiquads (Biquad& lp, Biquad& lp2, Biquad& hp, Biquad& hp2, Biquad& ap, double sr, float fc, bool lr2);

private:
    struct Chan
    {
        std::array<Biquad, maxX> lpA, lpB, hpA, hpB;
        std::array<std::array<Biquad, maxX>, maxX> comp;     // comp[band][split]
        std::array<std::vector<float>, maxBands> dly;        // align IIR bands / identity
        int dpos = 0;
    };
    double sr = 48000.0;
    int K = 3, D = 0, numCh = 2, firLen = 2048, numIIR = 0;
    bool lr2 = false;
    bool iirOnly = false;
    Config cfg; bool configured = false;
    std::array<float, maxX> sorted {};
    PartitionedFir fir;
    std::vector<Chan> chans;
    std::vector<std::vector<float>> irs;
};

} // namespace clarity
