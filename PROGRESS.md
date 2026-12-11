# ReviMeter - Progress

## Status (2026-12-04)
- v1.0.0 source implementation COMPLETE per SPEC.md (all section 8
  decision points approved as recommended).
- Linux local build: SUCCESS (VST3 + Standalone, Release).
  Artefacts: build/ReviMeter_artefacts/Release/{VST3,Standalone}.
  This is a code check only; it does not prove the macOS build.
- Mac build: NOT started. No GitHub repository created, nothing
  pushed. The workflow file (.github/workflows/build-mac.yml,
  runner macos-15-intel, deployment target 10.13 in both the
  workflow and CMakeLists.txt) is prepared and waits for the
  user's separate instruction.
- DAW check by the user is still outstanding (plugin not yet
  built for Mac).

## What was implemented
- Source/LoudnessMeter.h - the whole measurement core, pure C++
  (no JUCE dependency), fixed-size storage sized in prepare():
  no allocation / locks / file IO in process().
  - K-weighting: two biquads per channel designed from the
    BS.1770 analog prototypes for the actual sample rate
    (44.1k-192k). Stage 2 numerator is [1, -2, 1] exactly as in
    the BS.1770 table (see "Finding" below).
  - Hop structure: 100 ms hops; Momentary = last ~400 ms,
    Short-term = last ~3 s (live, always updated); a 400 ms
    gating block (75% overlap) is recorded at each hop while
    measuring. Gated Integrated = absolute gate -70 LUFS then
    relative gate -10 LU, recomputed deterministically from the
    stored block energies.
  - Short-term histogram: -80..+10 LUFS in 0.1 LU bins, absolute
    gated at collection; P10/P50/P90/P95 from it; LRA per EBU
    Tech 3342 (percentiles 10/95 of the distribution above
    max(-70, ungated - 20 LU)).
  - True Peak: per-channel 4x polyphase detector, 32-tap
    windowed-sinc (Hann) prototype per phase, unity DC gain per
    phase, evaluated with a 16-sample delay; measurement branch
    only, audio path untouched.
  - Minimum-data guard: no Integrated until >= 3.0 s of audio
    above the absolute gate (active time).
- Source/PluginProcessor.{h,cpp} - pass-through processor
  (buffer never written; latency reported 0). APVTS parameters:
  Target (-30..-6 LUFS, default -14, display only) and Transport
  Follow (bool, default ON). Learn / Pause-Resume / Reset are
  processor methods driven by the editor buttons.
  State machine: Learn clears and arms; while armed, accumulation
  runs when (manual mode) or (follow ON and host playing);
  if the transport stops after having accumulated, the pass
  freezes as Done; Reset clears to Idle. With no play head
  (standalone / tests) the transport counts as playing.
  Persistence: get/setStateInformation stores the APVTS state
  plus a Measurement child (block energies as %.9g text, the
  full histogram, peaks as int64 bit patterns, elapsed/active
  sample counts, armed/paused flags), so a learned measurement
  round-trips exactly.
- Source/PluginEditor.{h,cpp} - 520x360 editor per SPEC section
  7: big Integrated and True Peak readouts, Short-term /
  Momentary, Sample Peak L/R, LRA, PLR, ST percentiles, state +
  elapsed time, delta-to-target, OVER indicator (True Peak
  > -1.0 dBTP, held until Learn/Reset), short-term bar, target
  slider, Follow Transport toggle, Learn/Pause/Reset buttons,
  per-track disclaimer line, version label from
  ProjectInfo::versionString. Timer updates at 10 Hz.
  No presets, no user presets, no A/B (approved exception).

## GUI layout budget (window 520 x 360, content width 16..504 = 488 px)
All bounds are (x, y, w, h); right edge = x + w, bottom = y + h.
- Title (16,10,200,28) -> 216 / 38; Follow toggle (316,12,188,24) -> 504 / 36
- Target row y44 h24 -> bottom 68: label (16,44,56,24) -> 72,
  slider (76,44,150,24) -> 226, unit (230,44,44,24) -> 274,
  delta (282,44,222,24) -> 504
- Integrated: label (16,80,120,32) -> 136 / 112,
  value (140,72,190,44) -> 330 / 116, unit (334,84,50,24) -> 384 / 108
- Short-term: label (16,122,120,24), value (140,118,190,28) -> 330 / 146
- Momentary: label (16,150,120,24), value (140,148,190,28) -> 330 / 176
- Buttons x396 w108 -> right 504: Learn (396,72,108,30) -> 102,
  Pause (396,106,108,30) -> 136, Reset (396,140,108,30) -> 170.
  No overlap with left rows (left block ends at x=384 < 396;
  Momentary ends y=176, buttons end y=170).
- True Peak: label (16,190,120,24), value (140,182,190,36) -> 330 / 218,
  unit (334,190,50,24) -> 384, OVER (396,186,108,28) -> 504 / 214
- Sample Peak: label (16,224,120,24), value (140,224,364,24) -> 504 / 248
- LRA (16,252,60,24) -> 76, value (76,252,96,24) -> 172;
  PLR label (186,252,44,24) -> 230, value (234,252,96,24) -> 330;
  state (344,252,160,24) -> 504; row bottom 276
- Percentiles: label (16,280,120,24), value (140,280,364,24) -> 504 / 304
- ST bar (16,308,488,10) -> 504 / 318
- Note (16,326,410,16) -> 426 / 342; version (434,326,70,16) -> 504 / 342
Maximum right edge 504 <= 520 (16 px margin), maximum bottom
342 <= 360 (18 px margin). No row overlaps; nothing overflows.

## DSP test results (Test/TestMain.cpp, 48 kHz, all SPEC section 10 items)
21 checks, ALL PASSED (build-test.log).
- K-weighting coefficients at 48 kHz vs the BS.1770 printed
  table: max error 8.9e-16 (exact to machine precision).
- Calibration (1 kHz sine, -23 dBFS, stereo in phase, 10 s):
  Integrated = -22.993 LUFS (tolerance -23.0 +/- 0.1). PASS
- 0 dBFS sine: Sample Peak = 0.000 dBFS, True Peak = 0.000 dBTP
  (>= SP, <= SP + 0.2 dB). PASS
- Inter-sample (fs/4 sine, 45 deg phase, amp 0.5):
  Sample Peak = -9.031 dBFS, True Peak = -6.019 dBTP
  (true peak -6.02, recovered within 0.3 dB). PASS
- Silence (5 s): no Integrated (guard), 0 blocks, no NaN. PASS
- Gating (10 s at -20 LUFS + 10 s at -50 LUFS):
  ungated = -22.999 LUFS (hand-computed -23.006, tol +/-0.3),
  gated Integrated = -20.059 LUFS (expected -20.0, tol +/-0.2;
  the 0.06 residue is the three 400 ms transition blocks that
  straddle the level change and pass the relative gate),
  gated is 2.94 LU above ungated. PASS
- Percentiles / LRA (9 s at -30 LUFS + 21 s at -20 LUFS):
  P10 = -30.00, P50 = -20.00, P90 = -20.00, P95 = -20.00
  (P50 within one 0.1 LU bin), LRA = 10.00 LU (tol +/-0.5). PASS
- Pass-through: output bit-identical to input on a mixed
  signal; reported latency 0 samples. PASS
- Persistence: save/load round-trip - Integrated -20.589660,
  True Peak 0.125892535, P50 -20.60, elapsed 12.000 s all
  bit-identical after restore. PASS
- Mono (1 kHz, -23 dBFS, 10 s): Integrated = -26.004 LUFS
  (expected -26.01 for BS.1770 mono weighting, tol +/-0.3),
  no right-channel data. PASS

## Finding during verification (fixed, worth recording)
The first coefficient check failed (max error 9.9e-03): the
RLB stage numerator had been normalised by the bilinear
denominator, but the BS.1770 table prints [1, -2, 1]
unnormalised - the tabulated filter carries that factor in its
gain and the -0.691 constant is calibrated against it. With the
normalised numerator the calibration read -23.037 LUFS (still
inside the +/-0.1 tolerance, but systematically low). After
matching the table exactly, the coefficients agree to 8.9e-16
and the calibration reads -22.993 LUFS.

## Deviations / interpretations vs the SPEC text
- SPEC section 4 says pressing Learn again "clears and returns
  to Idle". Implemented instead: Learn always starts a fresh
  pass (clearing previous data); a pass ends as Done with its
  data kept when the host transport stops, and only Reset
  clears to Idle. Rationale: the same section requires the
  completed measurement to persist, and a second Learn press
  destroying the just-finished pass would contradict that.
- Learn / Pause / Reset are editor-driven processor methods,
  not APVTS parameters (SPEC section 6 lists them as buttons).
  Target and Transport Follow are real parameters.
- Live Momentary / Short-term keep updating even in Idle (they
  are live readouts); peaks, blocks, histogram and elapsed time
  accumulate only during a Learn pass.
- Block storage is capped at 200,000 blocks (~5.5 hours at a
  100 ms hop); beyond that, new blocks stop being recorded
  (live values keep updating). Not reached in any realistic
  single-song pass.
- Build environment note: the local Linux build needs
  CPLUS_INCLUDE_PATH=~/workspace/x11-headers/usr/include for
  the X11 extension headers, and JUCE was reused from
  ~/workspace/vst-simple-exciter/build/_deps/juce-src via
  FETCHCONTENT_SOURCE_DIR_JUCE (same 8.0.10).

## Next steps (waiting on the user)
- Mac build via GitHub Actions (separate instruction required),
  then vtool minos verification (Intel / Apple Silicon reported
  separately) and the user's DAW check, ideally against Studio
  One's own loudness display on the same track and pass.

## Pending for next update (recorded 2026-12-11, user request)
- README install section: Automator folder-action explanation added
  locally (auto-remove quarantine on copy into VST3/Components).
  Include README.md in the next GitHub upload/build; no standalone
  rebuild or upload for this alone.
