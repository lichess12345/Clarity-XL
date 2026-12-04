#pragma once
// Clarity-XL analyzer: lock-free capture on the audio thread, FFT on the GUI thread.
// 4-term Blackman-Harris window (-92 dB sidelobes), selectable block size, fractional-octave
// smoothing with interpolation, slope, exponential averaging and max hold (SPAN-style).

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <vector>

namespace clarity
{

// Audio thread: push pre (input) and post (output) stereo samples.
class AnalyzerCapture
{
public:
    static constexpr int ringSize = 1 << 16;   // 65536 >= largest FFT (32768)
    void push (int source, const float* L, const float* R, int n) noexcept;   // source 0 = in, 1 = out
    // GUI thread: copy the newest n samples of one source / channel mode
    // mode: 0 = Mid, 1 = Side, 2 = Left, 3 = Right
    void read (int source, int mode, float* dest, int n) const noexcept;
    double sampleRate = 44100.0;

private:
    std::array<std::array<std::vector<float>, 2>, 2> ring { { { std::vector<float> (ringSize), std::vector<float> (ringSize) },
                                                             { std::vector<float> (ringSize), std::vector<float> (ringSize) } } };
    std::array<std::atomic<int>, 2> writePos {};
};

struct SpectrumSettings
{
    int   fftOrder = 13;        // 12..15 -> 4096..32768
    float smoothOct = 1.0f / 6.0f;   // 0 = off
    float slopeDb = 4.5f;       // dB per octave, pivot 1 kHz
    float avgMs = 300.0f;       // exponential averaging time
    int   channelMode = 0;      // Mid, Side, Left, Right
};

// GUI thread: turns captured audio into a display curve on a log-frequency grid.
class SpectrumComputer
{
public:
    explicit SpectrumComputer (int numPoints = 512, float minHz = 20.0f, float maxHz = 20000.0f);
    // returns false if nothing new could be computed
    bool update (const AnalyzerCapture& cap, int source, const SpectrumSettings& s, float dtSeconds);
    const std::vector<float>& curveDb() const noexcept { return avg; }
    const std::vector<float>& holdDb()  const noexcept { return hold; }
    void resetHold() { std::fill (hold.begin(), hold.end(), -200.0f); }
    float hzAt (int i) const noexcept { return pointHz[(size_t) i]; }
    int size() const noexcept { return (int) pointHz.size(); }

private:
    void configure (int order);
    int order = 0, n = 0;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> window, buf, power, prefix, pointHz, avg, hold;
    float windowSum = 1.0f;
    float minHz, maxHz;
};

} // namespace clarity
