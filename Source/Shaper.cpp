#include "Shaper.h"
#include <cmath>

namespace clarity
{

static constexpr float kMaxLookMs = 5.0f;

//============================================================================== curves (threshold 1)
float ShaperStage::curve (Curve c, float x) noexcept
{
    switch (c)
    {
        case Curve::Linear:   return x;
        case Curve::HardClip: return std::clamp (x, -1.0f, 1.0f);
        case Curve::Tanh:     return std::tanh (x);
        case Curve::SineFold: return std::sin (1.5707963f * x);
        case Curve::TriFold:
        {
            float u = std::fmod (x + 1.0f, 4.0f); if (u < 0) u += 4.0f;
            return 1.0f - std::abs (u - 2.0f);
        }
        case Curve::SoftClip:
        default:
        {
            const float a = std::abs (x);
            return a <= 1.5f ? x - (4.0f / 27.0f) * x * x * x : (x > 0 ? 1.0f : -1.0f);
        }
    }
}

float ShaperStage::antiderivative (Curve c, float x) noexcept
{
    const float a = std::abs (x);
    switch (c)
    {
        case Curve::Linear:   return 0.5f * x * x;
        case Curve::HardClip: return a <= 1.0f ? 0.5f * x * x : a - 0.5f;
        case Curve::Tanh:     return a + std::log1p (std::exp (-2.0f * a)) - 0.69314718f;
        case Curve::SineFold: return 0.63661977f * (1.0f - std::cos (1.5707963f * x));
        case Curve::TriFold:
        {
            float u = std::fmod (x + 1.0f, 4.0f); if (u < 0) u += 4.0f;
            const float G = u <= 2.0f ? 0.5f * u * u - u : 3.0f * (u - 2.0f) - 0.5f * (u * u - 4.0f);
            return G + 0.5f;
        }
        case Curve::SoftClip:
        default:
            return a <= 1.5f ? 0.5f * x * x - x * x * x * x / 27.0f : 0.9375f + (a - 1.5f);
    }
}

struct Thr { float pos, neg, bias, off; };
static inline Thr thresholds (const ShapeBand& b) noexcept
{
    const float c = std::pow (10.0f, b.ceilDb / 20.0f);
    Thr t { c, c, 0.0f, 0.0f };
    if (b.asym)
    {
        // bias shifts the operating point (strong even harmonics), plus a slightly softer negative side
        t.neg  = c * (1.0f - 0.3f * b.asymAmt);
        t.bias = 0.6f * b.asymAmt * c;
    }
    return t;
}
static inline float shapeC (Curve cv, float v, const Thr& t) noexcept
{
    const float c = v >= 0.0f ? t.pos : t.neg;
    return c * ShaperStage::curve (cv, v / c);
}
static inline float antiC (Curve cv, float v, const Thr& t) noexcept
{
    const float c = v >= 0.0f ? t.pos : t.neg;
    return c * c * ShaperStage::antiderivative (cv, v / c);
}

float ShaperStage::transfer (float x, const ShapeBand& b) noexcept
{
    const float g = std::pow (10.0f, b.driveDb / 20.0f);
    const Thr t = thresholds (b);
    const float v = x * g;
    float y = shapeC (b.curve, v + t.bias, t) - shapeC (b.curve, t.bias, t);
    // static view of the harmonic generators at full-scale envelope
    const float u = std::clamp (v, -1.0f, 1.0f);
    y += b.h2 * 0.5f * (u * u) - b.h3 * 0.5f * (4.0f * u * u * u - 3.0f * u);
    y = x + b.mix * (y - x);
    return y * std::pow (10.0f, b.outDb / 20.0f);
}

//==============================================================================
void ShaperStage::Limiter::prepare (int maxWin, int nch, double rate)
{
    maxW = std::max (1, maxWin);
    sig.assign ((size_t) std::max (1, nch), std::vector<float> ((size_t) maxW + 1, 0.0f));
    post.assign ((size_t) std::max (1, nch), std::vector<float> ((size_t) maxW + 1, 0.0f));
    gHist.assign ((size_t) maxW + 1, 1.0f); mHist.assign ((size_t) maxW + 1, 1.0f);
    dqIdx.assign ((size_t) maxW + 2, 0); dqVal.assign ((size_t) maxW + 2, 1.0f);
    rel = (float) std::exp (-1.0 / (0.060 * rate));
    envRel = (float) std::exp (-1.0 / (0.005 * rate));
    reset();
}
void ShaperStage::Limiter::reset()
{
    for (auto& v : sig) std::fill (v.begin(), v.end(), 0.0f);
    for (auto& v : post) std::fill (v.begin(), v.end(), 0.0f);
    std::fill (mHist.begin(), mHist.end(), 1.0f);
    dqHead = dqTail = 0; boxSum = (double) W; g = 1.0f; pos = 0; t = 0;
}

void ShaperStage::prepare (double sampleRate, int maxBlock, int numChannels, int firLength, int firBlock)
{
    sr = sampleRate; numCh = std::max (1, numChannels); maxBlk = std::max (16, maxBlock);
    split.prepare (sr, numCh, 2, firLength, firBlock);
    osMax = 0;
    for (int i = 0; i < numLanes; ++i)
    {
        auto& L = lanes[(size_t) i];
        L.rate = sr * (1 << i);
        L.latency = 0;
        for (auto& o : L.os)
        {
            o.reset();
            if (i > 0)
            {
                o = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) numCh, (size_t) i,
                        juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
                o->initProcessing ((size_t) maxBlk);
                L.latency = (int) std::lround (o->getLatencyInSamples());
            }
        }
        const int maxW = (1 << i) * (int) std::ceil (kMaxLookMs * 0.001 * sr);   // whole base-rate samples
        L.lim.prepare (maxW, numCh, L.rate);
        // look-ahead latency (maxW at the lane rate) expressed at the base rate
        L.latency += maxW >> i;
        osMax = std::max (osMax, L.latency);
    }
    for (auto& L : lanes)
    {
        // the look-ahead delay is maxW/factor base samples; round so every lane totals osMax
        L.pad.prepare (numCh, osMax - L.latency);
    }
    for (auto& b : bandBuf) b.assign ((size_t) numCh, std::vector<float> ((size_t) maxBlk, 0.0f));
    bypassDly.assign ((size_t) numCh, std::vector<float> ((size_t) std::max (1, getLatency()), 0.0f));
    scratch.assign ((size_t) maxBlk * 8, 0.0f);
    for (auto& b : bst) for (auto& s : b) s = BandState {};
    dpos = 0; wet = 0.0f;
}

void ShaperStage::process (float* const* ch, int numChannels, int numSamples, const ShaperParams& p, int lane)
{
    const int nc = std::min (numChannels, numCh);
    if (nc <= 0) return;
    BandSplitter::Config cfg;
    cfg.mode = p.filter.mode; cfg.mixHz = p.filter.mixHz; cfg.slope = p.filter.slope;
    cfg.hz[0] = p.xoverHz[0]; cfg.hz[1] = p.xoverHz[1];
    split.setConfig (cfg);
    lane = std::clamp (lane, 0, numLanes - 1);
    for (int off = 0; off < numSamples; off += maxBlk)
        processChunk (ch, nc, off, std::min (maxBlk, numSamples - off), p, lane);
}

void ShaperStage::shapeBand (float* x, int n, BandState& st, const ShapeBand& b, double rate) noexcept
{
    const float g = std::pow (10.0f, b.driveDb / 20.0f);
    const float og = std::pow (10.0f, b.outDb / 20.0f);
    const Thr t = thresholds (b);
    const float off = shapeC (b.curve, t.bias, t);
    const float atk = std::exp (-1.0f / (0.0005f * (float) rate)), rls = std::exp (-1.0f / (0.030f * (float) rate));
    const float dcA = std::exp (-2.0f * 3.14159265f * 5.0f / (float) rate);   // 5 Hz, on the difference only
    const bool harm = b.h2 > 0.001f || b.h3 > 0.001f;

    for (int i = 0; i < n; ++i)
    {
        const float s = x[i];
        const float v0 = s * g;
        const float v = v0 + t.bias;
        float y;
        if (b.curve == Curve::Linear) y = v;
        else
        {
            const float A = antiC (b.curve, v, t);
            const float dv = v - st.v1;
            y = std::abs (dv) > 1e-5f ? (A - st.A1) / dv : shapeC (b.curve, 0.5f * (v + st.v1), t);   // ADAA (1st order)
            st.A1 = A;
        }
        st.v1 = v;
        y -= off;
        if (harm)
        {
            const float a = std::abs (v0);
            st.env = a + (a > st.env ? atk : rls) * (st.env - a);
            const float e = st.env + 1e-9f;
            const float u = std::clamp (v0 / e, -1.0f, 1.0f);
            y += b.h2 * 0.5f * e * (2.0f * u * u - 1.0f) - b.h3 * 0.5f * e * (4.0f * u * u * u - 3.0f * u);
        }
        // DC removal on the generated difference only (original band untouched)
        const float diff = y - s;
        const float hp = diff - st.dcX + dcA * st.dcY;
        st.dcX = diff; st.dcY = hp;
        x[i] = (s + b.mix * hp) * og;
    }
}

void ShaperStage::outputStage (float* const* ch, int nc, int n, Limiter& lim, const ShaperParams& p, double rate) noexcept
{
    const float c = std::pow (10.0f, p.clipDb / 20.0f);
    const int W = std::clamp ((int) std::lround (p.lookMs * 0.001 * rate), 0, lim.maxW);
    const bool look = W > 0;
    if (look && W != lim.W) { lim.W = W; lim.reset(); }
    const int M = lim.maxW + 1;
    const float k = 0.7f * c;

    for (int i = 0; i < n; ++i)
    {
        float gain = 1.0f;
        {   // rise-time analysis on a peak envelope: from half the ceiling up to the top of an over
            float a = 0.0f;
            for (int cc = 0; cc < nc; ++cc) a = std::max (a, std::abs (ch[cc][i]));
            const float env = std::max (a, lim.prevA * lim.envRel);
            if (lim.rise < 0) { if (env > 0.5f * c && lim.prevA <= 0.5f * c) { lim.rise = 0; lim.peakA = env; } }
            else if (env > lim.peakA) { lim.peakA = env; ++lim.rise; }
            else
            {
                if (lim.peakA > c && lim.rise > 0)
                {
                    // look-ahead a bit longer than the rise -> transient caught without distortion
                    const float ms = std::clamp (1.5f * (float) lim.rise / (float) rate * 1000.0f, 0.3f, kMaxLookMs);
                    suggestMs.store (suggestMs.load() * 0.9f + 0.1f * ms);
                }
                lim.rise = -1;
            }
            lim.prevA = env;
        }
        if (look)
        {
            float a = 0.0f;
            for (int cc = 0; cc < nc; ++cc) a = std::max (a, std::abs (ch[cc][i]));
            const float gt = a > c ? c / a : 1.0f;
            // sliding minimum over the last W samples (monotonic deque)
            const long long tt = lim.t;
            const int Q = (int) lim.dqIdx.size();
            while (lim.dqTail != lim.dqHead && lim.dqVal[(size_t) ((lim.dqTail - 1 + Q) % Q)] >= gt) lim.dqTail = (lim.dqTail - 1 + Q) % Q;
            lim.dqVal[(size_t) lim.dqTail] = gt; lim.dqIdx[(size_t) lim.dqTail] = (int) (tt % 1000000007LL);
            lim.dqTail = (lim.dqTail + 1) % Q;
            while (((int) (tt % 1000000007LL) - lim.dqIdx[(size_t) lim.dqHead] + 1000000007) % 1000000007 >= W) lim.dqHead = (lim.dqHead + 1) % Q;
            const float m = lim.dqVal[(size_t) lim.dqHead];
            // box average of the min-hold over W -> smooth gain that reaches gt exactly at the delayed peak
            const int hp = lim.pos;
            lim.boxSum += (double) m - (double) lim.mHist[(size_t) ((hp - W + M) % M)];
            lim.mHist[(size_t) hp] = m;
            const float s = (float) (lim.boxSum / (double) W);
            lim.g = s < lim.g ? s : s + lim.rel * (lim.g - s);
            gain = std::min (lim.g, s);
            ++lim.t;
        }
        for (int cc = 0; cc < nc; ++cc)
        {
            float x = ch[cc][i];
            if (look)
            {
                auto& sg = lim.sig[(size_t) cc];
                sg[(size_t) lim.pos] = x;
                x = sg[(size_t) ((lim.pos - (W - 1) + M) % M)] * gain;     // signal delayed by W-1
            }
            // clipper (catches what is left; true-peak safe at the oversampled rate)
            if (p.clipMode == 1) x = std::clamp (x, -c, c);
            else
            {
                const float a = std::abs (x);
                if (a > k) x = std::copysign (k + (c - k) * std::tanh ((a - k) / (c - k)), x);
            }
            // pad so the total look-ahead delay is always maxW (constant latency)
            auto& po = lim.post[(size_t) cc];
            const int padD = lim.maxW - (look ? W - 1 : 0);
            po[(size_t) lim.pos] = x;
            ch[cc][i] = po[(size_t) ((lim.pos - padD + M) % M)];
        }
        if (++lim.pos >= M) lim.pos = 0;
    }
}

void ShaperStage::processChunk (float* const* chPtr, int nc, int off, int n, const ShaperParams& p, int laneIdx)
{
    const float* in[2] = { chPtr[0] + off, nc > 1 ? chPtr[1] + off : nullptr };
    float* bp[3][2];
    for (int b = 0; b < 3; ++b) for (int c = 0; c < nc; ++c) bp[b][c] = bandBuf[(size_t) b][(size_t) c].data();
    float* const* bpp[3] = { bp[0], bp[1], bp[2] };
    split.process (in, nc, n, bpp);   // always running: warm state, no dropouts when switching

    // neutral path: pure delay of the full latency
    const int D = (int) bypassDly[0].size();
    for (int c = 0; c < nc; ++c)
    {
        auto& dl = bypassDly[(size_t) c];
        float* d = chPtr[c] + off;
        int dp = dpos;
        for (int i = 0; i < n; ++i) { float& s = dl[(size_t) dp]; const float o = s; s = d[i]; d[i] = o; if (++dp >= D) dp = 0; }
        if (c == nc - 1) dpos = dp;
    }

    const bool active = p.active();
    if (! active && wet <= 0.0f) return;   // output = delayed input

    auto& L = lanes[(size_t) laneIdx];
    // shaped path
    std::array<juce::dsp::AudioBlock<float>, 3> up;
    for (int b = 0; b < 3; ++b)
    {
        juce::dsp::AudioBlock<float> blk (bp[b], (size_t) nc, (size_t) n);
        up[(size_t) b] = L.os[0] ? L.os[(size_t) b]->processSamplesUp (blk) : blk;
    }
    const int un = (int) up[0].getNumSamples();
    for (int b = 0; b < 3; ++b)
    {
        const auto& sb = p.band[(size_t) b];
        if (! sb.on || ! p.enabled) continue;
        for (int c = 0; c < nc; ++c)
            shapeBand (up[(size_t) b].getChannelPointer ((size_t) c), un, bst[(size_t) b][(size_t) c], sb, L.rate);
    }
    for (int c = 0; c < nc; ++c)
    {
        float* d0 = up[0].getChannelPointer ((size_t) c);
        const float* d1 = up[1].getChannelPointer ((size_t) c);
        const float* d2 = up[2].getChannelPointer ((size_t) c);
        for (int i = 0; i < un; ++i) d0[i] += d1[i] + d2[i];
    }
    float* upPtr[2] = { up[0].getChannelPointer (0), nc > 1 ? up[0].getChannelPointer (1) : nullptr };
    if (p.clipOn && p.enabled) outputStage (upPtr, nc, un, L.lim, p, L.rate);
    else
    {
        ShaperParams none = p; none.lookMs = 0.0f; none.clipDb = 200.0f;   // keep the constant look-ahead delay
        outputStage (upPtr, nc, un, L.lim, none, L.rate);
    }
    if (L.os[0])
    {
        juce::dsp::AudioBlock<float> outBlk (bp[0], (size_t) nc, (size_t) n);
        L.os[0]->processSamplesDown (outBlk);
    }
    L.pad.process (bp[0], nc, n);

    // crossfade neutral <-> active (20 ms)
    const float target = active ? 1.0f : 0.0f, step = 1.0f / (0.02f * (float) sr);
    float w = wet;
    for (int c = 0; c < nc; ++c)
    {
        w = wet;
        float* d = chPtr[c] + off;
        const float* s = bp[0][c];
        for (int i = 0; i < n; ++i)
        {
            w = target > w ? std::min (target, w + step) : std::max (target, w - step);
            d[i] += w * (s[i] - d[i]);
        }
    }
    wet = w;
}

} // namespace clarity
