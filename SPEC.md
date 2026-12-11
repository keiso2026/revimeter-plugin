# ReviMeter - Specification v0.1 (draft)

Status: APPROVED by the user on 2026-12-04 ("proceed with the
recommended contents; wait for a separate instruction before
building"). All decision points in section 8 are approved as
recommended, including decision point 1 (no presets / user
presets / A/B for this trial meter). v1.0.0 source
implementation is COMPLETE (2026-12-04): Linux local build
(VST3 + Standalone) succeeds and every DSP test in section 10
passes (see PROGRESS.md for measured values). The Mac build
(including any GitHub upload) has NOT started and must NOT
start until the user gives a separate instruction.
Date: 2026-12-04

## 1. Purpose and position

- A loudness / peak measurement plugin for use on a TRACK INSERT
  in the DAW (decided by the user, 2026-12-04). Audio passes
  through unchanged; the plugin only measures.
- This is a PROTOTYPE / experiment. Its real purpose is to build
  and validate the measurement core for a future feature the user
  wants: a compressor (or similar dynamics plugin) that, after
  one full DAW playback ("learning pass"), derives its basic
  settings automatically (threshold, make-up / trim) instead of
  the user setting them from scratch.
- Development is therefore split into stages:
  - Stage 1 (this spec, v1.0): measurement only. No processing,
    no automatic adjustment of anything.
  - Stage 2 (future, separate spec): the same measurement core
    embedded in a dynamics plugin, with a Learn button; after one
    playback it proposes / applies initial threshold and level
    settings, which the user then fine-tunes by hand.
  Keeping stage 1 separate lets the measurement accuracy be
  verified on its own before it is trusted to move parameters.

## 2. Basic information
- Name (proposed): ReviMeter
- Series: new utility series, standalone. Sits alongside ReviVerb
  (reverbs), ReviComp (compressors) and ReviTape (tape). It is an
  analyser / meter effect, not a member of those series.
- Type: Pass-through loudness and peak meter for mono / stereo
  track inserts, with a gated integrated measurement and a
  "learning pass" accumulation mode.
- Vendor: keiso (internal metadata only. GUI shows the plugin
  name only)
- Manufacturer code: Keis (unchanged) / Plugin code: RVMT
  (proposed; does not clash with RC76 / RC2A / RCDS / RV24 /
  RVRM / RVQR / RV48 / SPlt / Smex / Haas / SFMS / SADS /
  Trgn / Trsy / RTAP)
- Formats: VST3 / AU / Standalone, JUCE 8.0.10, GitHub Actions
  (macos-15-intel; if that runner fails to start, do not re-queue
  the same runner indefinitely)
- Minimum macOS: Intel 10.13 or later / Apple Silicon 11 or
  later, fixed in both CMakeLists.txt (before project()) and the
  workflow; verified with vtool after the build. An
  empty/unparseable vtool result counts as unverified, not passed.
- Universal binary (do not switch to Intel-only)
- Bundle ID (proposed): com.keiso.revimeter
- Repository (proposed): keiso2026/revimeter-plugin (Public,
  needed for free GitHub Actions builds)
- Version display: small version label in the bottom-right corner
  of the GUI, taken from the project version definition
  (no hard-coded copy)
- Licence: AGPLv3 from the start (LICENSE file and README licence
  section, same as all other keiso plugins)

## 3. What is measured (v1.0)

All loudness figures use ITU-R BS.1770 K-weighting. Channel
weighting follows BS.1770 for the configurations this plugin
supports (mono, stereo). Sample rates 44.1 kHz to 192 kHz;
K-weighting coefficients are computed per sample rate, not
hard-coded for 48 kHz only.

| Value | Definition | Use |
|---|---|---|
| Sample Peak (dBFS) | Per-channel maximum sample value since reset, L and R shown separately plus an overall maximum | Basic overload / headroom check |
| True Peak (dBTP) | Inter-sample peak estimated with 4x oversampling (polyphase), maximum since reset | The peak figure the future auto-level stage will trust, because sample peak alone can miss inter-sample overs |
| Momentary LUFS | K-weighted, 400 ms window, updated continuously | Live level movement |
| Short-term LUFS | K-weighted, 3 s window, updated continuously | The "current loudness" the ear follows; also the source of the distribution below |
| Integrated LUFS | BS.1770 gated: absolute gate -70 LUFS, then relative gate -10 LU below the ungated mean. Accumulated over the measurement period (see section 4) | The single headline number of a learning pass |
| LRA (LU) | Loudness Range: 10th to 95th percentile of the short-term distribution, with the BS.1770-style -20 LU relative lower gate (EBU Tech 3342 method) | How dynamic the track is; a wide LRA argues for gentler automatic settings in stage 2 |
| PLR / Crest (dB) | True Peak (dBTP) minus Integrated (LUFS) | Headroom usage: how much peak room the average level leaves. A first input to any future make-up / trim calculation |
| Short-term percentiles | P10 / P50 / P90 / P95 of Short-term LUFS over the measurement period, kept as a histogram (0.1 LU bins) | The basis for a future automatic threshold: a threshold belongs near a high percentile of what the track actually does, not at the integrated average |

Notes:
- RMS is NOT shown as a separate headline value in v1.0. The
  K-weighted figures supersede it for this plugin's purpose.
  (Decision point 3 covers adding it if wanted.)
- On a single track, Integrated LUFS is NOT a broadcast /
  delivery loudness figure. It describes that track alone. The
  GUI and README must say so, so the number is not mistaken for
  a master-bus compliance measurement. For gain staging and for
  stage 2 learning, the per-track value is exactly what is
  needed.

## 4. Measurement period and the Learn workflow

The integrated / percentile figures are only meaningful over a
defined period, so the plugin has an explicit measurement state
machine instead of silently accumulating forever:

- States: Idle (no data), Measuring, Paused (data kept, not
  accumulating), Done (data frozen after a stopped pass).
- **Learn button**: arms a fresh measurement (clears previous
  data) and starts accumulating. Pressing it again, or Reset,
  clears and returns to Idle.
- **Host transport follow (default ON)**: when the host reports
  playback (AudioPlayHead), accumulation runs; when the host
  stops, accumulation pauses and the figures freeze. A pass is
  therefore simply: press Learn, play the song once from the
  DAW, stop. Loop playback keeps accumulating (each loop adds
  its data; this is documented behaviour, not an error).
- **Manual mode**: transport follow can be switched OFF, in
  which case Start / Pause buttons control accumulation. This
  covers hosts that do not report transport state reliably.
- Elapsed measurement time (accumulated audio time, excluding
  pauses) is displayed, so a too-short pass is visible as such.
- A minimum-data guard: Integrated shows "-inf / --" until at
  least 3 seconds of audio above the absolute gate have been
  accumulated, instead of showing a misleading number from a
  fragment.
- **Persistence**: the completed measurement (all section 3
  values, elapsed time, state) is stored in the plugin state,
  so it survives DAW project save / load. This is the property
  stage 2 depends on: learn once, reopen the project, and the
  learned figures are still there. It is NOT stored as a preset
  and NOT shared between plugin instances; each insert learns
  its own track.

## 5. Signal flow / DSP

```
Audio in (mono or stereo)
  -> [pass-through, bit-transparent to audio out]
  -> measurement branch:
       Sample Peak detector (per channel)
       True Peak detector (4x polyphase oversampling, per channel)
       K-weighting filters (pre-filter + RLB shelf per channel)
         -> 400 ms block energies -> Momentary
         -> 3 s block energies   -> Short-term (+ histogram)
         -> gated accumulation    -> Integrated / LRA / percentiles
```

- The audio path itself applies no gain, no filtering and no
  latency. The plugin reports 0 latency to the host; the true
  peak oversampler lives only in the measurement branch and
  must not delay the audio.
- No file IO, no allocation and no locks on the audio thread.
  The histogram and gated sums are fixed-size structures updated
  in place; the GUI reads snapshots via atomics / a lock-free
  handoff at display rate (about 10-15 Hz is enough for numbers;
  the live Momentary / Short-term readouts update at the same
  rate).
- Denormal protection included. Silence accumulates nothing
  above the absolute gate and must not produce NaN or a creeping
  Integrated value.
- Channel handling: stereo is the normal case. Mono input is
  measured as a single channel with BS.1770 mono weighting and
  shown without a fake second channel. Configurations beyond
  stereo (surround) are out of scope for v1.0; if the host
  offers more channels, only the first two are measured and the
  rest pass through.
- ON/OFF (host bypass) is the host's business for an analyser;
  the plugin itself has no bypass switch and no wet/dry path.
  While the host bypasses it, it simply receives no audio and
  the figures freeze.

## 6. Parameters (automatable / state)

A meter has almost no "settings", which is why the standing
preset rules are treated specially (section 8, decision point 1).

| Parameter | Range | Default | Notes |
|---|---|---|---|
| Transport Follow | ON / OFF | ON | See section 4 |
| Learn | button (momentary action) | - | Clears and starts a measurement pass |
| Pause / Resume | button | - | Manual control; also used in manual mode |
| Reset | button (momentary action) | - | Clears all accumulated data to Idle |
| Target LUFS (display only) | -30 to -6 LUFS | -14 LUFS | NOT applied to audio in v1.0. Shown only as a reference marker: the GUI shows the difference (Integrated - Target) so the user can see how far the track sits from a chosen reference. This is the seed of the stage 2 trim calculation and is deliberately display-only in the prototype |

No factory presets, no user presets, no A/B in v1.0 (proposed
exception, decision point 1): there are no sonic settings to
store, and a saved measurement belongs to one specific track in
one specific project, not to a reusable preset. The measurement
persistence in section 4 replaces them for this plugin.

## 7. GUI (draft)

```
        ReviMeter                       [ Transport: Follow v ]
        Target [ -14.0 ] LUFS

        Integrated   -18.3 LUFS      Time  1:23   [ Learn ]
        Short-term   -16.9 LUFS               [ Pause ] [ Reset ]
        Momentary    -15.2 LUFS      State: Measuring

        True Peak    -1.2 dBTP   (hold)
        Sample Peak  L -1.8  R -1.5 dBFS

        LRA   7.4 LU        PLR  17.1 dB
        ST percentiles  P10 -24.1  P50 -18.0  P90 -13.2  P95 -12.1

        Delta to target:  -4.3 LU
                                            v1.0.0
```

- Title: "ReviMeter" only (no developer name).
- Numbers are the interface: large, fixed-width digits for
  Integrated and True Peak; the rest one size smaller. No
  graphical meter bars in v1.0 except a simple horizontal
  Short-term bar if the layout budget allows it (layout decision
  at implementation, not a promise).
- An over indicator lights when True Peak exceeds -1.0 dBTP and
  stays lit until Reset / Learn (a session hold, like the peak
  hold itself).
- Window size to be fixed at implementation and verified
  arithmetically so nothing overflows (FM Synth lesson).
  Draft target: about 520 x 360.

## 8. Decision points for the user (with recommendations)

1. Standing-rule exception: no presets / user presets / A/B?
   ★ Recommended: YES, exempt this plugin. It is a trial
   measurement tool (like TrialGain / TrialSynth, which are
   already exempt from the preset-count rule). Its "settings"
   are two display options; the learned measurement is saved in
   the project state instead. If stage 2 turns it into a real
   product plugin, the standard features return there.
2. Name and code: "ReviMeter" / RVMT?
   ★ Recommended: YES. "Revi" matches the other series, "Meter"
   is plain and generic, RVMT is free.
3. Add a plain RMS readout as well?
   ★ Recommended: NO for v1.0. K-weighted Momentary already
   covers the "live average" role, and an extra near-duplicate
   number invites comparing two figures that answer the same
   question differently. RMS can be added in v1.1 if the DAW
   check shows a real need.
4. True Peak at 4x oversampling (not 8x)?
   ★ Recommended: YES, 4x fixed. 4x is the BS.1770 / EBU R128
   practice for true peak estimation and keeps CPU negligible
   on a per-track insert, where many instances may run at once.
   8x is a v1.1 candidate only if validation (section 10)
   shows a systematic underestimate.
5. Target LUFS shown as a display-only delta?
   ★ Recommended: YES. It costs nothing, it makes the prototype
   immediately useful for gain staging by eye, and it rehearses
   exactly the number stage 2 will act on - without v1.0 ever
   touching the audio.

Approving this spec as-is means approving the ★ recommendations
above. Any point can be changed individually.

## 9. Out of scope / future candidates

- Stage 2 automatic settings (the user's end goal): a dynamics
  plugin embedding this measurement core, where after a Learn
  pass it sets, as a starting point, the input trim so that
  Integrated approaches the target, and the threshold near a
  chosen short-term percentile (e.g. P90), with attack / release
  left manual in its first version. Separate spec, written after
  this prototype has been checked in the DAW.
- Master-bus / delivery compliance features (momentary max,
  short-term max, dialogue gate, export reports). This plugin
  is a per-track tool.
- Surround / multichannel measurement.
- Loudness history graph over time (a scrolling short-term
  curve). Candidate for v1.1 if the numbers-only view feels
  insufficient in use.
- Sending the learned values to another plugin instance (e.g.
  meter on the track feeding a separate compressor). VST3 has
  no standard channel for this; stage 2 avoids the problem by
  embedding the measurement in the dynamics plugin itself.

## 10. Verification before delivery

- Linux local build first (VST3 / Standalone) as a code check
  only.
- DSP accuracy tests against known signals (the core of this
  plugin; tolerances are part of the spec, not loosened later):
  - A 1 kHz sine at -23 dBFS (stereo, in phase) reads
    Integrated -23.0 LUFS within +/-0.1 LU after a full pass
    (the standard BS.1770 calibration check).
  - A 1 kHz sine at 0 dBFS reads Sample Peak 0.0 dBFS and
    True Peak >= Sample Peak, within +0.2 dB.
  - A signal with a known inter-sample over (e.g. a sine phased
    so its true peak falls between samples) reads True Peak
    above Sample Peak, demonstrating the oversampler works.
  - Silence: Integrated stays at -inf / no value, no NaN, and
    the minimum-data guard holds.
  - Gating: a signal that is loud for the first half and
    -50 LUFS quiet for the second half reads an Integrated
    clearly above the simple ungated mean of the whole file
    (i.e. the relative gate is actually excluding the quiet
    half), and matches a hand-computed gated value within
    +/-0.2 LU.
  - Percentiles / LRA: a two-level test signal (known proportions
    at two known short-term levels) returns the expected P50
    within one histogram bin (0.1 LU) and an LRA consistent with
    the constructed levels.
  - Pass-through: output samples are bit-identical to input
    samples over a mixed test signal (the plugin must not touch
    the audio), and reported latency is 0.
  - Persistence: a completed measurement saved and reloaded
    through the plugin state returns identical values.
  - Mono input produces a finite Integrated value and no
    second-channel artefacts.
- GUI layout budget verified arithmetically before the Mac
  build.
- Mac build on GitHub Actions; vtool minos reported separately
  for Intel and Apple Silicon. An empty result is reported as
  unverified, not passed.
- Artifact confirmed to contain VST3 and AU before delivery.
- DAW check by the user is still required after delivery; do not
  call the plugin finished before that confirmation. The most
  useful DAW check is a comparison against Studio One's own
  loudness display on the same track / pass.

## 11. Confirmed / standing rules applied in this draft

1. Track-insert, pass-through use (user, 2026-12-04). Measurement
   first, automatic adjustment later as a separate stage
   (user's stated plan, 2026-12-04).
2. GUI shows the plugin name only; small version display from
   the project definition; minimum macOS fixed in both places
   and vtool-verified per architecture.
3. Build does NOT start on this draft alone; it starts only
   after the user approves the specification contents. The Mac
   build may still wait for a separate instruction, following
   the pattern of ReviComp 2A / DS.
4. The one deliberate deviation from the standing rules
   (no presets / A/B) is not assumed; it is decision point 1
   and takes effect only if the user approves it.
