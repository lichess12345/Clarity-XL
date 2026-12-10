# EasyAudio architecture

(EasyAudio was called Clarity-XL until 1.5.9; source files, classes and test targets keep the `Clarity` prefix.)

Signal flow (all stages latency-aligned, total latency constant for every setting):

```
input ─► Volume In ─► CLEAN (STFT engine[s]) ─► DE-CLICK ─► CharacterChain ─► DC removal ─► StereoTools ─► Auto Gain ─► Volume Out ─► OUT CLIP true-peak guard (1.5.9, `TruePeakGuard`: BS.1770 4x detection, sliding-min + box-average look-ahead gain, 1 ms, constant latency; bypass passes through it as pure delay)
  │                                              │                                (FIR, M/S)
  └─► dryTotal delay (bit-exact bypass) ─────────┴── Resynthesis (oversampled lane)
                                                     Motion (base rate, BandSplitter)
                                                     Shaper (BandSplitter ► per band, oversampled:
                                                       transient shaper ► dynamics (mmc) ► saturation / harmonics ► out
                                                       ► delta matrix M/S × transient/sustain ► output clipper)
```

## Source map

| File | Responsibility |
|---|---|
| `SpectralEngine.*` | STFT with an asymmetric window pair (1.5.0, Mauler & Martin): analysis = rising sqrt-Hann over K-M + falling sqrt-Hann(2M), synthesis = Hann(2M)/analysis on the last 2M samples, hop M = K/4, latency = K/2. Linked-stereo magnitude, HPSS medians, shimmer score (residual × flux/deviation × spikiness, HF-aware), resonance excess over a smoothed envelope with persistence, soft knee, attack/release per bin, band-weight nodes. Relative level gates (quiet HF of real masters is far below -80 dBFS/bin). Optional masking: artifact reduction scaled by audibility against the Johnston masking threshold of the wanted (harmonic + percussive) signal (1-Bark bands, Schroeder spreading, tonality offset 14.5+z / 5.5 dB). |
| `SpectralEngine.*` (hole fill, 1.0.3) | `addHoleFill`: per channel, removed amplitude fraction d = 1 - g per bin (g without the brightness shelf); 1/6-octave prefix-sum averages of abs(X)^2 and d^2 abs(X)^2, one-pole smoothed (80 ms); A = amount * min(d * sqrt(Pt), 10^(-12/20) * sqrt(min(Rt, 4R))); fill = A * X/abs(X) * e^(i psi_k) with one xorshift rotation per bin and frame shared by the channels; own IFFT, overlap-added with a power-complementary sine window over the last 2M samples scaled by sqrt(K / sum(a^2)) (same latency as the main path). holeFill = 0 skips all of it (bit-exact). |
| `Crossover.*` | `PartitionedFir`: uniform-partitioned overlap-save convolution, several IRs share one input spectrum, IR changes crossfade over one partition, two-slot generation scheme (safe while the audio thread reads). `BandSplitter`: N-band split, modes MinPhase (LR24 + allpass compensation), Analog (LR12, inverted HP), Mixed (IIR below `mixHz`, default 250 Hz, FIR above), Linear (complementary FIR: bands = differences of low-passes, so the band sum is exact by construction), LowPreRing (1.0.1: the same complementary FIR structure, but all low-passes and a 4th IR - the allpass that replaces the delayed identity for the top band - share one phase curve `blendPhase`: weighted sum of LR4 allpass phases, tapered to a multiple of 2 pi at Nyquist; `designFromResponse` builds FIRs from magnitude + phase with a Tukey window). `designFromMagnitude`: linear-phase FIR from any zero-phase magnitude (dense grid IFFT, Hann window). |
| `SimdMath.h` | Complex MAC kernels: SSE2 baseline (every x86-64) and AVX2+FMA selected at runtime via CPUID. |
| `Enhancer.*` | Sub-octave divider (envelope following), 3-band harmonic exciter, Air Regen (bandwidth extension). |
| `MotionStage.*` | 4-band drift/spread/lean/level, per-band on/off, crossfades neutral <-> active, pure-delay neutral path. |
| `Shaper.*` | Curves + closed-form first and second antiderivatives (incl. dilogarithm for tanh); 2nd-order ADAA (Bilbao et al. 2017) applied to the nonlinear residual r(x) = f(x) - x only, linear part passed with the exact one-sample ADAA2 delay (flat response); every band path delayed one lane sample, padded to one base sample per lane; asym via bias + softer negative side, env-normalised Chebyshev 2nd/3rd generators, DC removal on the difference only, look-ahead clip-limiter (sliding min + box average, constant latency), rise-time based look-ahead suggestion. **Hub (1.5)** per band when not neutral (`hubBand`): transient gain (`TransientCore`) -> linked dynamics (`mmc`) -> saturation; *even only* runs a twin shaper on -u and keeps ud + (y(u) + y(-u)) / 2; band output; then the delta (processed - dry, both one lane sample late) is weighted: M/S split with w_mid = min(1, 1+x), w_side = min(1, 1-x) and w = w_T·mask + w_S·(1-mask). Neutral bands take the 1.4 path (bit-exact). |
| `TransientCore.h` | (1.5) Shared transient / sustain analysis on a linked level: differential envelopes (onset = fast vs. slow attack, tail = long vs. short release), `mask()` 0..1 for the matrix and `gain(attack, sustain)` for the per-band transient shaper (exactly 1 when both are 0). Replaces three separate envelope implementations. |
| `mmc/*` | (1.5) Compressor core taken from mmCompressor (same author, AGPL-3.0): `GainComputer` (down / up / dual, C1-continuous soft knee, upward floor and +18 dB clamp; 1.5.2: the hub additionally fades the upward part out over 12 dB below the per-band UP FLOOR, so silence and noise are not lifted - done in `Shaper.cpp`, the mmc core is unchanged), `LevelDetector` (peak/RMS blend, ballistics per model: exponential, linear release, program dependent, opto two-stage), `CompressorModels` (model profiles, knee mapping). |
| `CharacterChain.*` | Lanes 1x/2x/4x/8x padded to equal latency (live/render switch never changes PDC); Resynthesis -> Motion -> Shaper. |
| `StereoTools.*` | One FIR pass per M and S channel with two outputs (below/above bass-mono frequency) that already contain the M/S EQ and the air band: bass mono, width, audition, mid/side volume, balance - all linear phase, time aligned. Redesign rate-limited, crossfaded. |
| `Analyzer.*` | Lock-free capture ring (audio thread) + FFT on the GUI thread, Blackman-Harris, prefix-sum fractional-octave smoothing. `AiCheck` (1.4.0): reads only new audio from the ring (monotonic sample counter), 4096 Hann frames of M/S, accumulates shimmer / fog / bass S/M / S/M since reset. |
| `Loudness.*` | (1.4.0) BS.1770-4 meter: K-weighting for any sample rate, 100 ms hops, momentary / short-term, integrated via a 0.05 dB histogram of gating blocks (absolute -70, relative -10 LU); true peak by 4x polyphase Kaiser sinc. Audio thread, results in atomics. |
| `TransientStage.*` | (1.4.0) De-click (linear-phase complementary 2.5 kHz FIR split, run detection with look-ahead, gain only on the high band, gain 1 = delayed input bit-exact; 1.5.0: 2.5 ms confirmation window cancels broadband onsets). Placed after CLEAN; constant latency in every setting. Since 1.5 de-click only: the transient shaper moved into the Shaper hub (per band). |
| `PluginProcessor.*` | Parameters, presets, `migrateState` (1.4 -> 1.5: ASYM -> harmonics choice, full-band transient shaper -> per band), oversampling `laneForTarget` (Off / Mid / HQ by sample rate), stage order (`processClean`, `removeDc`, `processStereo`, `applyAutoGain`), latency bookkeeping, bit-exact bypass. |
| `PluginEditor.*` | Scaled fixed-aspect UI (1060×740 base), tabs, panels (SHAPER hub = `ShaperHub` with `MatrixPanel` + `ShaperPanel`; De-Click section `TransientPanel` in the right panel, RESYNTHESIS cards with mini frequency bars), one shared knob setup `setupParamKnob`, draggable nodes (reduction weights, M/S EQ), meters. Timers only run for visible tabs. |

## Design rules used throughout
1. **Constant latency.** Every optional path is replaced by a delay of identical length when inactive; FIR splitters keep running so switching never drops audio.
2. **Exact reconstruction.** Complementary FIR structures make band sums exact independent of IR state (even mid-crossfade).
3. **Neutral = transparent.** Default parameters are bit-exact or within 1e-5 of the delayed input (see `--proctest`).
4. **No DC filter on the dry signal** where avoidable: DC created by processing is removed from the difference signal.
5. **Real-time safety.** No locks; IR redesign happens on the audio thread but is rate limited; GUI reads atomics / double buffers.

## Known limitations / ideas
- Latency ≈ 156 ms @ 48 kHz (1.5.0): CLEAN 47, Motion/Shaper band splitters 56, Stereo FIR 45, De-Click 8.
- Oversampling is one factor for all three shaper bands; a separate factor per band (spec: low band 1x-2x) needs band-latency alignment and is planned. `ClarityLatencyProbe` prints the breakdown. LIVE mode ≈ 15 ms.
- Enhancer's internal IIR filters only shape generated content; they are not linear phase.
- No AAX/AU/CLAP targets configured (JUCE supports them).
