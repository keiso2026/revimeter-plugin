// Headless DSP verification for ReviMeter, covering SPEC section 10.
// Tolerances are those stated in the spec; they are not loosened here.
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/LoudnessMeter.h"
#include <cmath>
#include <cstdio>
#include <cstring>

namespace
{
constexpr double SR = 48000.0;
constexpr double PI = 3.14159265358979323846;
int failures = 0;

void check (bool ok, const char* what)
{
    std::printf ("%s: %s\n", ok ? "PASS" : "FAIL", what);
    if (! ok) ++failures;
}
double toDb (double lin) { return 20.0 * std::log10 (lin); }

struct Segment { double seconds; double freq; double amp; double phase; };

struct Rig
{
    std::unique_ptr<ReviMeterAudioProcessor> proc;
    long long sampleIdx = 0;
    int channels = 2;

    explicit Rig (int ch = 2) : channels (ch)
    {
        proc = std::make_unique<ReviMeterAudioProcessor>();
        proc->setPlayConfigDetails (ch, ch, SR, 512);
        proc->prepareToPlay (SR, 512);
        // Manual mode: accumulation follows Learn/Pause only, not a transport.
        if (auto* pr = proc->getValueTreeState().getParameter (ReviMeterAudioProcessor::followParameterID))
            pr->setValueNotifyingHost (0.0f);
        proc->learn();
    }

    // Renders segments; returns the output buffer of the last block for inspection if wanted.
    void render (const std::vector<Segment>& segs, bool checkPassthrough = false, bool* passthroughOk = nullptr)
    {
        const int bs = 512;
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> buf (channels, bs);
        juce::AudioBuffer<float> ref (channels, bs);
        if (passthroughOk) *passthroughOk = true;
        for (auto seg : segs)
        {
            const long long total = (long long) std::llround (seg.seconds * SR);
            long long done = 0;
            while (done < total)
            {
                const int n = (int) std::min<long long> (bs, total - done);
                for (int ch = 0; ch < channels; ++ch)
                    for (int i = 0; i < n; ++i)
                        buf.setSample (ch, i, (float) (seg.amp * std::sin (2.0 * PI * seg.freq * (double) (sampleIdx + i) / SR + seg.phase)));
                if (checkPassthrough) ref.makeCopyOf (buf);
                juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), channels, n);
                proc->processBlock (view, midi);
                if (checkPassthrough && passthroughOk)
                    for (int ch = 0; ch < channels; ++ch)
                        if (std::memcmp (buf.getReadPointer (ch), ref.getReadPointer (ch), sizeof (float) * (size_t) n) != 0)
                            *passthroughOk = false;
                sampleIdx += n;
                done += n;
            }
        }
    }
};

double ampForLUFS (double lufs) { return std::pow (10.0, lufs / 20.0); }  // 1 kHz sine reads its dBFS as LUFS

} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    // --- Extra diagnostic: K-weighting coefficients vs the BS.1770 48 kHz table ---
    {
        const auto c = revimeter::makeKWeightingCoeffs (48000.0);
        const double ref[10] = { 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585,
                                 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 };
        const double got[10] = { c.s1b0, c.s1b1, c.s1b2, c.s1a1, c.s1a2, c.s2b0, c.s2b1, c.s2b2, c.s2a1, c.s2a2 };
        double maxErr = 0.0;
        for (int i = 0; i < 10; ++i) maxErr = std::max (maxErr, std::abs (got[i] - ref[i]));
        std::printf ("K-weighting 48k coefficient max error vs BS.1770 table: %.2e\n", maxErr);
        check (maxErr < 1e-4, "K-weighting coefficients match BS.1770 table at 48 kHz (<1e-4)");
    }

    // --- Calibration: 1 kHz sine at -23 dBFS, stereo in phase -> Integrated -23.0 +/- 0.1 LU ---
    {
        Rig rig;
        rig.render ({ { 10.0, 1000.0, ampForLUFS (-23.0), 0.0 } });
        const auto s = rig.proc->getMeasurementSnapshot();
        std::printf ("Calibration: Integrated = %.3f LUFS (target -23.0), ungated = %.3f, elapsed = %.2f s, active = %.2f s, blocks = %d\n",
                     s.integratedLUFS, s.ungatedLUFS, s.elapsedSeconds, s.activeSeconds, s.numBlocks);
        check (s.hasIntegrated, "calibration: integrated available after 10 s pass");
        check (std::abs (s.integratedLUFS - (-23.0)) <= 0.1, "calibration: Integrated -23.0 LUFS within +/-0.1 LU");
    }

    // --- 0 dBFS sine: Sample Peak 0.0 dBFS, True Peak >= SP and <= SP + 0.2 dB ---
    {
        Rig rig;
        rig.render ({ { 2.0, 1000.0, 1.0, 0.0 } });
        const auto s = rig.proc->getMeasurementSnapshot();
        const double spDb = toDb (s.samplePeakL), tpDb = toDb (s.truePeak);
        std::printf ("0 dBFS sine: Sample Peak = %.3f dBFS, True Peak = %.3f dBTP\n", spDb, tpDb);
        check (std::abs (spDb) <= 0.01, "0 dBFS: sample peak reads 0.0 dBFS");
        check (tpDb >= spDb - 0.01 && tpDb <= spDb + 0.2, "0 dBFS: true peak >= sample peak and within +0.2 dB");
    }

    // --- Inter-sample over: fs/4 sine at 45 degrees phase, amp 0.5 ---
    {
        Rig rig;
        rig.render ({ { 2.0, SR / 4.0, 0.5, PI / 4.0 } });
        const auto s = rig.proc->getMeasurementSnapshot();
        const double spDb = toDb (s.samplePeakL), tpDb = toDb (s.truePeak);
        std::printf ("Inter-sample: Sample Peak = %.3f dBFS, True Peak = %.3f dBTP (expected TP ~ -6.02)\n", spDb, tpDb);
        check (tpDb > spDb + 1.5, "inter-sample: true peak clearly above sample peak (>1.5 dB)");
        check (std::abs (tpDb - (-6.02)) <= 0.3, "inter-sample: true peak recovers the real peak within 0.3 dB");
    }

    // --- Silence: no integrated value, no NaN, guard holds ---
    {
        Rig rig;
        rig.render ({ { 5.0, 1000.0, 0.0, 0.0 } });
        const auto s = rig.proc->getMeasurementSnapshot();
        const bool noNan = ! std::isnan (s.momentaryLUFS) && ! std::isnan (s.shortTermLUFS)
                        && ! std::isnan (s.integratedLUFS) && ! std::isnan (s.truePeak)
                        && ! std::isnan (s.samplePeakL);
        std::printf ("Silence: hasIntegrated = %d, blocks = %d, momentary = %f\n", (int) s.hasIntegrated, s.numBlocks, s.momentaryLUFS);
        check (! s.hasIntegrated, "silence: minimum-data guard holds (no Integrated)");
        check (noNan, "silence: no NaN in any reported value");
        check (s.numBlocks == 0, "silence: nothing accumulated above the absolute gate");
    }

    // --- Gating: 10 s at -20 LUFS then 10 s at -50 LUFS ---
    {
        Rig rig;
        rig.render ({ { 10.0, 1000.0, ampForLUFS (-20.0), 0.0 },
                      { 10.0, 1000.0, ampForLUFS (-50.0), 0.0 } });
        const auto s = rig.proc->getMeasurementSnapshot();
        // Hand computation: ungated mean of the two halves in energy terms.
        const double msLoud = std::pow (10.0, (-20.0 + 0.691) / 10.0);
        const double msQuiet = std::pow (10.0, (-50.0 + 0.691) / 10.0);
        const double expectedUngated = -0.691 + 10.0 * std::log10 ((msLoud + msQuiet) / 2.0);
        std::printf ("Gating: ungated = %.3f LUFS (hand-computed %.3f), gated Integrated = %.3f LUFS (expected ~ -20.0)\n",
                     s.ungatedLUFS, expectedUngated, s.integratedLUFS);
        check (std::abs (s.ungatedLUFS - expectedUngated) <= 0.3, "gating: ungated mean matches hand computation (+/-0.3 LU)");
        check (s.hasIntegrated && std::abs (s.integratedLUFS - (-20.0)) <= 0.2, "gating: gated Integrated matches hand-computed -20.0 within +/-0.2 LU");
        check (s.integratedLUFS > s.ungatedLUFS + 2.0, "gating: relative gate clearly excludes the quiet half (>2 LU above ungated)");
    }

    // --- Percentiles / LRA: 9 s at -30 LUFS then 21 s at -20 LUFS ---
    {
        Rig rig;
        rig.render ({ { 9.0, 1000.0, ampForLUFS (-30.0), 0.0 },
                      { 21.0, 1000.0, ampForLUFS (-20.0), 0.0 } });
        const auto s = rig.proc->getMeasurementSnapshot();
        std::printf ("Percentiles: P10 = %.2f, P50 = %.2f, P90 = %.2f, P95 = %.2f, LRA = %.2f LU\n",
                     s.p10, s.p50, s.p90, s.p95, s.lraLU);
        check (s.hasPercentiles, "percentiles: available after two-level pass");
        check (std::abs (s.p50 - (-20.0)) <= 0.15, "percentiles: P50 at the dominant level -20 within one bin (0.1 LU)");
        check (std::abs (s.p10 - (-30.0)) <= 0.3, "percentiles: P10 at the quiet level -30 (+/-0.3 LU)");
        check (s.hasLRA && std::abs (s.lraLU - 10.0) <= 0.5, "LRA: ~10 LU for a 10 LU two-level signal (+/-0.5 LU)");
    }

    // --- Pass-through: bit-identical output, zero latency ---
    {
        Rig rig;
        bool ok = true;
        rig.render ({ { 1.0, 440.0, 0.4, 0.0 }, { 1.0, 3000.0, 0.3, 0.7 }, { 1.0, 100.0, 0.5, 0.0 } }, true, &ok);
        std::printf ("Pass-through bit-identical: %d, latency = %d samples\n", (int) ok, rig.proc->getLatencySamples());
        check (ok, "pass-through: output samples bit-identical to input");
        check (rig.proc->getLatencySamples() == 0, "pass-through: reported latency is 0");
    }

    // --- Persistence: state save/load round-trip returns identical values ---
    {
        Rig rig;
        rig.render ({ { 6.0, 1000.0, ampForLUFS (-18.0), 0.0 },
                      { 6.0, 1000.0, ampForLUFS (-28.0), 0.0 } });
        const auto before = rig.proc->getMeasurementSnapshot();
        juce::MemoryBlock state;
        rig.proc->getStateInformation (state);

        ReviMeterAudioProcessor restored;
        restored.setPlayConfigDetails (2, 2, SR, 512);
        restored.prepareToPlay (SR, 512);
        restored.setStateInformation (state.getData(), (int) state.getSize());
        const auto after = restored.getMeasurementSnapshot();
        std::printf ("Persistence: Integrated %.6f -> %.6f, TP %.9f -> %.9f, P50 %.2f -> %.2f, elapsed %.3f -> %.3f\n",
                     before.integratedLUFS, after.integratedLUFS, before.truePeak, after.truePeak,
                     before.p50, after.p50, before.elapsedSeconds, after.elapsedSeconds);
        check (before.hasIntegrated && after.hasIntegrated, "persistence: integrated present on both sides");
        check (before.integratedLUFS == after.integratedLUFS
               && before.truePeak == after.truePeak
               && before.samplePeakL == after.samplePeakL
               && before.p10 == after.p10 && before.p50 == after.p50
               && before.p90 == after.p90 && before.p95 == after.p95
               && before.lraLU == after.lraLU
               && before.elapsedSeconds == after.elapsedSeconds,
               "persistence: all measured values identical after save/load round-trip");
    }

    // --- Mono: finite integrated, no second-channel artefacts ---
    {
        Rig rig (1);
        rig.render ({ { 10.0, 1000.0, ampForLUFS (-23.0), 0.0 } });
        const auto s = rig.proc->getMeasurementSnapshot();
        std::printf ("Mono: Integrated = %.3f LUFS (expected ~ -26.01 = stereo value - 3.01), hasRight = %d, samplePeakR = %.3f\n",
                     s.integratedLUFS, (int) s.hasRightChannel, s.samplePeakR);
        check (s.hasIntegrated && std::isfinite (s.integratedLUFS), "mono: finite Integrated value");
        check (std::abs (s.integratedLUFS - (-26.01)) <= 0.3, "mono: Integrated consistent with BS.1770 mono weighting (+/-0.3 LU)");
        check (! s.hasRightChannel && s.samplePeakR == 0.0, "mono: no fake second channel");
    }

    std::printf (failures == 0 ? "ALL TESTS PASSED\n" : "%d TEST(S) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
