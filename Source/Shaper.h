#pragma once
// Clarity-XL tri-band Shaper: waveshaper / saturator / clipper per band + output clipper.
//  Per band (individually switchable): curve, drive, ceiling, sym/asym, 2nd & 3rd harmonic
//  generators, mix, output.
//  Anti-aliasing: oversampled (linear-phase FIR half-band chain) PLUS second-order
//  antiderivative anti-aliasing (ADAA, Bilbao et al. 2017) on the *nonlinear residual* of every
//  curve: f(x) = x + r(x). The linear part is passed with the exact one-sample delay of ADAA2, so an
//  active band below its ceiling stays perfectly flat; only the generated harmonics (where aliasing
//  comes from) go through the ADAA low-pass. Every band path - shaped, linear or off - is delayed by
//  exactly one sample at the lane rate, and each lane pads this to one base-rate sample.
//  DC: whatever DC a band creates (asym, bias, even harmonics) is removed from the
//  *difference* signal only, so the original band is never phase-shifted by a DC filter.

#include "Crossover.h"
#include "DelayLine.h"
#include "MotionStage.h"   // FilterCfg
#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace clarity
{

enum class Curve { Linear = 0, SoftClip, HardClip, Tanh, SineFold, TriFold };

// Antiderivatives of the normalised curves for ADAA (double precision, F1(0) = F2(0) = 0)
namespace adaa
{
double F1 (Curve c, double x) noexcept;
double F2 (Curve c, double x) noexcept;
double li2Negative (double z) noexcept;   // dilogarithm for z in [-1, 0]
}

struct ShapeBand
{
    bool  on = false;
    Curve curve = Curve::SoftClip;
    float driveDb = 0.0f;    // 0..24
    float ceilDb = 0.0f;     // -24..0  (curve threshold)
    bool  asym = false;
    float asymAmt = 0.3f;    // 0..1
    float h2 = 0.0f;         // 0..1   2nd harmonic generator
    float h3 = 0.0f;         // 0..1   3rd harmonic generator
    float mix = 1.0f;
    float outDb = 0.0f;
};

struct ShaperParams
{
    std::array<ShapeBand, 3> band {};
    std::array<float, 2> xoverHz { 150.0f, 2500.0f };
    FilterCfg filter;
    bool  clipOn = false;
    int   clipMode = 0;      // 0 soft, 1 hard
    float clipDb = -0.3f;
    float lookMs = 0.0f;     // default off; 0 = pure clipper, >0 = look-ahead clip-limiter in front of the clipper
    bool  enabled = true;

    bool active() const noexcept
    {
        if (! enabled) return false;
        if (clipOn) return true;
        for (auto& b : band) if (b.on) return true;
        return false;
    }
};

class ShaperStage
{
public:
    static constexpr int numLanes = 4;   // 1x 2x 4x 8x
    // live: IIR band split, one 2x lane with a polyphase IIR half-band, no output look-ahead
    void prepare (double sampleRate, int maxBlock, int numChannels, int firLength, int firBlock, bool live = false);
    int  getLatency() const noexcept { return split.getLatency() + osMax; }
    void process (float* const* ch, int numChannels, int numSamples, const ShaperParams& p, int lane);

    // static transfer of one band (normalised input, used by the GUI)
    static float transfer (float x, const ShapeBand& b) noexcept;
    // look-ahead suggestion (ms) from the measured rise time of peaks hitting the ceiling
    float getSuggestedLookMs() const noexcept { return suggestMs.load(); }
    static float curve (Curve c, float x) noexcept;

private:
    struct BandState
    {
        double x1 = 0, x2 = 0;      // ADAA2 history (drive + bias applied)
        double r2x1 = 0, d12 = 0;   // R2(x1) and the first divided difference D(x1, x2)
        bool primed = false;        // history valid (false after the band was off)
        float sPrev = 0;            // input one sample back (the delayed dry/linear path)
        float env = 0, dcX = 0, dcY = 0;
    };
    struct Limiter   // linked look-ahead gain (min-hold + box average), constant latency = maxW
    {
        int maxW = 1, W = 1, pos = 0;
        std::vector<std::vector<float>> sig, post;   // [ch][maxW+1]
        std::vector<float> gHist, mHist;              // gain history / min-hold history (box)
        std::vector<int> dqIdx; std::vector<float> dqVal; int dqHead = 0, dqTail = 0;
        double boxSum = 0.0; float g = 1.0f, rel = 0.999f;
        long long t = 0;
        int rise = -1; float prevA = 0.0f, peakA = 0.0f, envRel = 0.99f;   // transient rise-time analysis
        void prepare (int maxWin, int nch, double rate);
        void reset();
    };
    struct Lane
    {
        std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, 3> os;
        DelayLine pad;
        DelayLine align;   // (2^lane - 1) lane samples: ADAA2's one lane sample + this = one base sample
        Limiter lim;
        int latency = 0;
        double rate = 48000.0;
    };
    void outputStage (float* const* ch, int nc, int n, Limiter& lim, const ShaperParams& p, double rate) noexcept;
    void processChunk (float* const* ch, int nc, int off, int n, const ShaperParams& p, int lane);
    void shapeBand (float* x, int n, BandState& st, const ShapeBand& b, bool on, double rate) noexcept;

    BandSplitter split;
    std::array<Lane, numLanes> lanes;
    int osMax = 0, maxBlk = 512, numCh = 2;
    int activeLanes = numLanes;   // 1 in LIVE
    double sr = 48000.0;
    std::array<std::vector<std::vector<float>>, 3> bandBuf;
    std::array<std::array<BandState, 2>, 3> bst {};
    std::vector<std::vector<float>> bypassDly;
    std::vector<float> scratch;
    int dpos = 0;
    float wet = 0.0f;
    std::atomic<float> suggestMs { 1.0f };
};

} // namespace clarity
