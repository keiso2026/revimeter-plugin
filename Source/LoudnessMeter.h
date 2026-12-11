#pragma once
// ReviMeter measurement core: BS.1770 loudness + sample/true peak.
// Pure C++ (no JUCE dependency) so it can be unit-tested directly.
// No allocation, locks or file IO happen inside process(): all storage
// is sized in prepare(). Derived statistics (gated integrated, LRA,
// percentiles) are recomputed from fixed-size storage by
// computeDerived(), which is called at hop boundaries while measuring
// and on demand from non-audio threads.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace revimeter
{
constexpr double kLoudnessOffset = -0.691;          // BS.1770 constant
constexpr double kAbsoluteGateLUFS = -70.0;
constexpr double kRelativeGateLU = 10.0;            // integrated gate
constexpr double kLraRelativeGateLU = 20.0;         // EBU Tech 3342
constexpr double kMinActiveSeconds = 3.0;           // minimum-data guard
constexpr int    kHistogramBins = 900;              // -80.0 .. +9.9 LUFS, 0.1 LU bins
constexpr double kHistogramMin = -80.0;
constexpr int    kMaxBlocks = 200000;               // 400 ms blocks at 100 ms hop ~= 5.5 hours

inline double linearToLoudness (double meanSquareSum)
{
    if (meanSquareSum <= 0.0) return -std::numeric_limits<double>::infinity();
    return kLoudnessOffset + 10.0 * std::log10 (meanSquareSum);
}
inline double loudnessToMeanSquare (double loudness)
{
    return std::pow (10.0, (loudness - kLoudnessOffset) / 10.0);
}

// K-weighting coefficients for an arbitrary sample rate, designed from
// the BS.1770 analog prototypes (bilinear, K = tan(pi*f0/fs)).
// At 48 kHz these reproduce the coefficient table printed in
// ITU-R BS.1770 (verified by the test harness).
struct KWeightingCoeffs
{
    double s1b0, s1b1, s1b2, s1a1, s1a2;   // stage 1: pre-filter (shelf)
    double s2b0, s2b1, s2b2, s2a1, s2a2;   // stage 2: RLB high-pass
};
inline KWeightingCoeffs makeKWeightingCoeffs (double sampleRate)
{
    const double pi = 3.14159265358979323846;
    KWeightingCoeffs c {};
    {   // Stage 1: shelf, f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196
        const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        const double K = std::tan (pi * f0 / sampleRate);
        const double Vh = std::pow (10.0, G / 20.0);
        const double Vb = std::pow (Vh, 0.4996667741545416);
        const double den = 1.0 + K / Q + K * K;
        c.s1b0 = (Vh + Vb * K / Q + K * K) / den;
        c.s1b1 = 2.0 * (K * K - Vh) / den;
        c.s1b2 = (Vh - Vb * K / Q + K * K) / den;
        c.s1a1 = 2.0 * (K * K - 1.0) / den;
        c.s1a2 = (1.0 - K / Q + K * K) / den;
    }
    {   // Stage 2: high-pass, f0 = 38.13547087602444, Q = 0.5003270373238773.
        // The denominator is normalised as usual, but the numerator is
        // [1, -2, 1] exactly as printed in the BS.1770 table (NOT divided
        // by den): the tabulated RLB filter carries that factor in its
        // gain, and the -0.691 constant is calibrated against it.
        const double f0 = 38.13547087602444, Q = 0.5003270373238773;
        const double K = std::tan (pi * f0 / sampleRate);
        const double den = 1.0 + K / Q + K * K;
        c.s2b0 = 1.0;
        c.s2b1 = -2.0;
        c.s2b2 = 1.0;
        c.s2a1 = 2.0 * (K * K - 1.0) / den;
        c.s2a2 = (1.0 - K / Q + K * K) / den;
    }
    return c;
}

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    void set (double nb0, double nb1, double nb2, double na1, double na2)
    { b0 = nb0; b1 = nb1; b2 = nb2; a1 = na1; a2 = na2; }
    void reset() { x1 = x2 = y1 = y2 = 0.0; }
    inline double process (double x)
    {
        const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1; x1 = x; y2 = y1; y1 = y;
        return y;
    }
};

// 4x polyphase true-peak detector (measurement branch only).
// 32-tap windowed-sinc prototype per phase, Hann window, each phase
// normalised to unity DC gain. Interpolated points are evaluated with
// a 16-sample delay so the kernel never needs future samples.
class TruePeakDetector
{
public:
    TruePeakDetector() { buildTaps(); }
    void reset()
    {
        ring.fill (0.0f);
        count = 0;
        peak = 0.0;
    }
    inline void process (float x)
    {
        ring[(size_t) (count & 63)] = x;
        ++count;
        const double ax = std::abs ((double) x);
        if (ax > peak) peak = ax;
        if (count >= 32)
        {
            const long long base = count - 1 - 16;   // sample index of the evaluated position
            for (int p = 0; p < 3; ++p)
            {
                double acc = 0.0;
                for (int j = 0; j < 32; ++j)
                {
                    const long long m = base - 15 + j;
                    if (m < 0) continue;
                    acc += taps[p][j] * (double) ring[(size_t) (m & 63)];
                }
                const double a = std::abs (acc);
                if (a > peak) peak = a;
            }
        }
    }
    double getPeak() const { return peak; }
    void setPeak (double p) { peak = p; }
private:
    void buildTaps()
    {
        const double pi = 3.14159265358979323846;
        for (int p = 0; p < 3; ++p)
        {
            const double frac = (p + 1) * 0.25;
            double sum = 0.0;
            for (int j = 0; j < 32; ++j)
            {
                const double u = 15.0 + frac - j;    // t - m, in (-16, 16)
                const double sinc = (std::abs (u) < 1e-12) ? 1.0 : std::sin (pi * u) / (pi * u);
                const double w = 0.5 * (1.0 + std::cos (pi * u / 16.0));
                taps[p][j] = sinc * w;
                sum += taps[p][j];
            }
            for (int j = 0; j < 32; ++j) taps[p][j] /= sum;
        }
    }
    std::array<float, 64> ring {};
    long long count = 0;
    double peak = 0.0;
    double taps[3][32] {};
};

struct Snapshot
{
    double momentaryLUFS = -std::numeric_limits<double>::infinity();
    double shortTermLUFS = -std::numeric_limits<double>::infinity();
    bool   hasIntegrated = false;
    double integratedLUFS = -std::numeric_limits<double>::infinity();
    double ungatedLUFS = -std::numeric_limits<double>::infinity();
    bool   hasLRA = false;
    double lraLU = 0.0;
    bool   hasPercentiles = false;
    double p10 = 0.0, p50 = 0.0, p90 = 0.0, p95 = 0.0;
    double samplePeakL = 0.0, samplePeakR = 0.0;    // linear
    bool   hasRightChannel = false;
    double truePeak = 0.0;                          // linear
    bool   over = false;                            // true peak > -1.0 dBTP
    double elapsedSeconds = 0.0;
    double activeSeconds = 0.0;
    int    numBlocks = 0;
};

class LoudnessMeter
{
public:
    void prepare (double newSampleRate, int newNumChannels)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        numChannels = std::clamp (newNumChannels, 1, 2);
        hopSamples = std::max (1, (int) std::llround (sampleRate * 0.1));
        const auto coeffs = makeKWeightingCoeffs (sampleRate);
        for (int ch = 0; ch < 2; ++ch)
        {
            stage1[ch].set (coeffs.s1b0, coeffs.s1b1, coeffs.s1b2, coeffs.s1a1, coeffs.s1a2);
            stage2[ch].set (coeffs.s2b0, coeffs.s2b1, coeffs.s2b2, coeffs.s2a1, coeffs.s2a2);
        }
        blockMS.assign ((size_t) kMaxBlocks, 0.0f);   // fixed storage; never resized while processing
        reset();
    }

    // Clears every measurement (live windows, peaks, blocks, histogram).
    void reset()
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            stage1[ch].reset(); stage2[ch].reset(); truePeak[ch].reset();
        }
        hopRing.fill (0.0);
        hopHead = 0; hopsCompleted = 0;
        curHopZ = 0.0; curHopSamples = 0;
        samplePeak[0] = samplePeak[1] = 0.0;
        numBlocks.store (0, std::memory_order_relaxed);
        for (auto& bin : histogram) bin.store (0, std::memory_order_relaxed);
        elapsedSamples = 0; activeSamples = 0;
        liveMomentary = liveShortTerm = -std::numeric_limits<double>::infinity();
        derived = Snapshot {};
    }

    // channels: pointers to numChannels (1 or 2) channel data.
    // accumulating: record peaks, gating blocks, histogram and time.
    void process (const float* const* channels, int numSamples, bool accumulating)
    {
        const int nch = std::min (numChannels, 2);
        for (int n = 0; n < numSamples; ++n)
        {
            double z = 0.0;
            for (int ch = 0; ch < nch; ++ch)
            {
                const float x = channels[ch][n];
                if (accumulating)
                {
                    const double ax = std::abs ((double) x);
                    if (ax > samplePeak[ch]) samplePeak[ch] = ax;
                    truePeak[ch].process (x);
                }
                const double y = stage2[ch].process (stage1[ch].process ((double) x));
                z += y * y;   // channel weights are 1.0 for mono and for L/R (BS.1770)
            }
            curHopZ += z;
            ++curHopSamples;
            if (accumulating) ++elapsedSamples;
            if (curHopSamples >= hopSamples) finishHop (accumulating);
        }
        updateLive();
    }

    // Recomputes gated integrated / LRA / percentiles from storage.
    // Deterministic: same stored data always yields identical results,
    // which is what makes the state save/load round-trip exact.
    void computeDerived()
    {
        Snapshot s;
        s.momentaryLUFS = liveMomentary;
        s.shortTermLUFS = liveShortTerm;
        s.samplePeakL = samplePeak[0];
        s.samplePeakR = samplePeak[1];
        s.hasRightChannel = numChannels > 1;
        s.truePeak = std::max (truePeak[0].getPeak(), numChannels > 1 ? truePeak[1].getPeak() : 0.0);
        s.over = s.truePeak > 0.0 && 20.0 * std::log10 (s.truePeak) > -1.0;
        s.elapsedSeconds = sampleRate > 0.0 ? (double) elapsedSamples / sampleRate : 0.0;
        s.activeSeconds = sampleRate > 0.0 ? (double) activeSamples / sampleRate : 0.0;
        const int nb = numBlocks.load (std::memory_order_relaxed);
        s.numBlocks = nb;
        if (nb > 0)
        {
            const double absMS = loudnessToMeanSquare (kAbsoluteGateLUFS);
            double sum = 0.0; int cnt = 0;
            for (int i = 0; i < nb; ++i)
                if ((double) blockMS[(size_t) i] > absMS) { sum += (double) blockMS[(size_t) i]; ++cnt; }
            if (cnt > 0)
            {
                const double ungated = linearToLoudness (sum / cnt);
                s.ungatedLUFS = ungated;
                const double relMS = loudnessToMeanSquare (ungated - kRelativeGateLU);
                double sum2 = 0.0; int cnt2 = 0;
                for (int i = 0; i < nb; ++i)
                    if ((double) blockMS[(size_t) i] > relMS) { sum2 += (double) blockMS[(size_t) i]; ++cnt2; }
                if (cnt2 > 0 && s.activeSeconds >= kMinActiveSeconds)
                {
                    s.hasIntegrated = true;
                    s.integratedLUFS = linearToLoudness (sum2 / cnt2);
                }
            }
        }
        // Percentiles from the short-term histogram (absolute-gated at collection time).
        std::array<uint32_t, kHistogramBins> hist {};
        uint64_t total = 0;
        for (int i = 0; i < kHistogramBins; ++i) { hist[(size_t) i] = histogram[(size_t) i].load (std::memory_order_relaxed); total += hist[(size_t) i]; }
        if (total >= 10)
        {
            s.hasPercentiles = true;
            s.p10 = percentileFrom (hist, total, 0, 10.0);
            s.p50 = percentileFrom (hist, total, 0, 50.0);
            s.p90 = percentileFrom (hist, total, 0, 90.0);
            s.p95 = percentileFrom (hist, total, 0, 95.0);
            if (std::isfinite (s.ungatedLUFS))
            {
                const double thresh = std::max (kAbsoluteGateLUFS, s.ungatedLUFS - kLraRelativeGateLU);
                int startBin = (int) std::ceil ((thresh - kHistogramMin) / 0.1);
                startBin = std::clamp (startBin, 0, kHistogramBins - 1);
                uint64_t sub = 0;
                for (int i = startBin; i < kHistogramBins; ++i) sub += hist[(size_t) i];
                if (sub >= 10)
                {
                    s.hasLRA = true;
                    s.lraLU = percentileFrom (hist, sub, startBin, 95.0) - percentileFrom (hist, sub, startBin, 10.0);
                }
            }
        }
        derived = s;
    }

    Snapshot getSnapshot() const { return derived; }
    double getLiveMomentary() const { return liveMomentary; }
    double getLiveShortTerm() const { return liveShortTerm; }

    // ---- persistence helpers (used by the processor's state save/load) ----
    const std::vector<float>& getBlocks() const { return blockMS; }
    int getNumBlocks() const { return numBlocks.load (std::memory_order_relaxed); }
    uint32_t getHistogramBin (int i) const { return histogram[(size_t) i].load (std::memory_order_relaxed); }
    double getSamplePeak (int ch) const { return samplePeak[ch]; }
    double getTruePeak (int ch) const { return truePeak[ch].getPeak(); }
    long long getElapsedSamples() const { return elapsedSamples; }
    long long getActiveSamples() const { return activeSamples; }
    int getNumChannels() const { return numChannels; }

    void restore (const float* blocks, int nBlocks,
                  const uint32_t* hist,
                  double spL, double spR, double tpL, double tpR,
                  long long elapsed, long long active)
    {
        reset();
        const int n = std::clamp (nBlocks, 0, kMaxBlocks);
        for (int i = 0; i < n; ++i) blockMS[(size_t) i] = blocks[i];
        numBlocks.store (n, std::memory_order_relaxed);
        for (int i = 0; i < kHistogramBins; ++i) histogram[(size_t) i].store (hist[i], std::memory_order_relaxed);
        samplePeak[0] = spL; samplePeak[1] = spR;
        truePeak[0].setPeak (tpL); truePeak[1].setPeak (tpR);
        elapsedSamples = elapsed; activeSamples = active;
        computeDerived();
    }

private:
    static double percentileFrom (const std::array<uint32_t, kHistogramBins>& hist, uint64_t total, int startBin, double pct)
    {
        const double target = total * pct / 100.0;
        uint64_t cum = 0;
        for (int i = startBin; i < kHistogramBins; ++i)
        {
            cum += hist[(size_t) i];
            if ((double) cum >= target) return kHistogramMin + i * 0.1;
        }
        return kHistogramMin + (kHistogramBins - 1) * 0.1;
    }

    void finishHop (bool accumulating)
    {
        hopRing[(size_t) hopHead] = curHopZ;
        hopHead = (hopHead + 1) % 30;
        ++hopsCompleted;
        curHopZ = 0.0; curHopSamples = 0;
        if (! accumulating) return;
        if (hopsCompleted >= 4)
        {
            double blockZ = 0.0;
            for (int i = 0; i < 4; ++i) blockZ += hopRing[(size_t) ((hopHead + 30 - 1 - i) % 30)];
            const double blockMSValue = blockZ / (4.0 * hopSamples);
            if (linearToLoudness (blockMSValue) > kAbsoluteGateLUFS)
            {
                const int nb = numBlocks.load (std::memory_order_relaxed);
                if (nb < kMaxBlocks)
                {
                    blockMS[(size_t) nb] = (float) blockMSValue;
                    numBlocks.store (nb + 1, std::memory_order_relaxed);
                }
                activeSamples += hopSamples;
            }
        }
        if (hopsCompleted >= 30)
        {
            double stZ = 0.0;
            for (int i = 0; i < 30; ++i) stZ += hopRing[(size_t) i];
            const double stLU = linearToLoudness (stZ / (30.0 * hopSamples));
            if (stLU > kAbsoluteGateLUFS && std::isfinite (stLU))
            {
                int bin = (int) std::floor ((stLU - kHistogramMin) / 0.1);
                bin = std::clamp (bin, 0, kHistogramBins - 1);
                histogram[(size_t) bin].fetch_add (1, std::memory_order_relaxed);
            }
        }
        computeDerived();
    }

    void updateLive()
    {
        // Momentary: last 3 completed hops + current partial hop (~400 ms).
        // Short-term: last 29 completed hops + current partial hop (~3 s).
        double mZ = curHopZ, sZ = curHopZ;
        long long mN = curHopSamples, sN = curHopSamples;
        const int avail = std::min<long long> (hopsCompleted, 30);
        for (int i = 0; i < avail; ++i)
        {
            const double hz = hopRing[(size_t) ((hopHead + 30 - 1 - i) % 30)];
            if (i < 3)  { mZ += hz; mN += hopSamples; }
            if (i < 29) { sZ += hz; sN += hopSamples; }
        }
        liveMomentary = mN > 0 ? linearToLoudness (mZ / (double) mN) : -std::numeric_limits<double>::infinity();
        liveShortTerm = sN > 0 ? linearToLoudness (sZ / (double) sN) : -std::numeric_limits<double>::infinity();
        derived.momentaryLUFS = liveMomentary;
        derived.shortTermLUFS = liveShortTerm;
    }

    double sampleRate = 48000.0;
    int numChannels = 2;
    int hopSamples = 4800;
    Biquad stage1[2], stage2[2];
    TruePeakDetector truePeak[2];
    double samplePeak[2] = { 0.0, 0.0 };
    std::array<double, 30> hopRing {};
    int hopHead = 0;
    long long hopsCompleted = 0;
    double curHopZ = 0.0;
    int curHopSamples = 0;
    std::vector<float> blockMS;
    std::atomic<int> numBlocks { 0 };
    std::array<std::atomic<uint32_t>, kHistogramBins> histogram {};
    long long elapsedSamples = 0, activeSamples = 0;
    double liveMomentary = -std::numeric_limits<double>::infinity();
    double liveShortTerm = -std::numeric_limits<double>::infinity();
    Snapshot derived;
};
} // namespace revimeter
