# EasyAudio (formerly Clarity-XL)

**Open-source restoration / mastering plugin (VST3 + CLAP) for AI-generated and codec-damaged audio** (Suno, Udio, MP3, low-bitrate streams).
Removes the "watery" shimmer and resonances, restores what got lost (sub, harmonics, air), adds analog-style motion,
a tri-band waveshaper/clipper and Utility-style stereo tools with a linear-phase Mid/Side EQ.

**User manual (PDF): [docs/EasyAudio-Manual.pdf](docs/EasyAudio-Manual.pdf)** - also in every release zip (`Manual/`, with all screenshots). Source: [docs/MANUAL.md](docs/MANUAL.md), all parameters: [docs/PARAMETERS.md](docs/PARAMETERS.md).

Built with JUCE 8 (C++17), CMake. VST3 + CLAP + Standalone for Windows, macOS and Linux. Latency 156.8 ms (LIVE mode 15.9 ms) at 48 kHz.

> Made by a musician together with an AI coding agent. Published so that other humans **and agents** don't have to
> reinvent the wheel: every DSP block is self-contained, documented and covered by offline tests.
> See [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) and [`AGENTS.md`](AGENTS.md).

---

## Features

| Tab / block | What it does |
|---|---|
| **CLEAN** | **De-Click** (1.5 moved here from the TRANSIENT tab; 1.5.2: section in the right panel): removes the metallic snaps AI codecs put on syllable onsets. STFT spectral cleaner. HPSS split (median over time = harmonic, median over frequency = percussive); energy that is neither (AI shimmer, codec "birdies", watery hash) is attenuated, weighted by flux and a draggable 4-node band-weight curve. Resonance suppressor (peaks above a smoothed envelope, persistence-weighted). Delta monitoring. **Standard** (one 2048 STFT) or **Multi** resolution (4096 below / 1024 above a linear-phase 2 kHz split). Optional **Masking** (Johnston model: Bark bands, Schroeder spreading, tonality offset, as in noise-repellent / libspecbleach): only artifacts that are audible next to the music are reduced, masked ones are left alone. Switched off = FFT not computed at all. **Hole Fill** (1.0.3): matched noise into the reduced bins, capped at -12 dB of the removed energy, so strong cleaning leaves no holes (0 % = off). |
| **RESYNTH** | *LOW*: sub-octave synthesis (upper limit set as a **musical note** E1-C3) + bass harmonics. *MID/HIGH*: harmonic exciters. *AIR*: **air band** in the style of classic passive air-band EQs (boost-only broad shelf, 2.5/5/10/15/20/40 kHz, up to +15 dB, linear phase, modelled in the analog domain so 40 kHz works without cramping) + **Air Regen** (bandwidth extension: rebuilds the top octave that codecs cut off). |
| **MOTION** | 4 bands, each switchable: slow random allpass/gain drift independently per channel (analog "breathing"), spread, lean, level. Inspired by the idea behind Lacuna-style stereo animators. |
| **SHAPER** | Hub with two pages (1.5). **MATRIX** - one column per band (Low/Mid/High), modelled on the Panomatrix idea: **STEREO** (mid / side) and **HITS/TAILS** (onsets / what rings on) decide *where* the band's processing acts (only the delta processed - dry is weighted, the dry band is never touched); **DYNAMICS** = the compressor core of [mmCompressor](https://github.com/lichess12345/mmCompressor) (6 detector models, **Down / Up / Dual**, soft knee, ratio, threshold, attack, release, gain-change meter) plus a per-band **transient shaper** (PUNCH / TAIL); **HARMONICS odd / even / both** + **SATURATION** drive; band **OUTPUT**. **SAT / CLIP** - the detailed per-band shaper: Soft/Hard clip, Tanh, Sine/Tri fold, Linear; drive, ceiling, **odd / even / both**, **2nd and 3rd harmonic generators** (level independent Chebyshev), mix, output. Anti-aliasing = oversampling (FIR half-band, max quality) **plus 2nd-order ADAA on the nonlinear residual** (the clean part passes without any high-frequency loss). DC created by asymmetry is removed from the *difference signal only*. **Output clipper** on the band sum (soft/hard, ceiling, optional look-ahead 0-5 ms with an automatic suggestion from measured peak rise time). |
| **ANALYZER** | SPAN-style analyzer (Blackman-Harris, 4k-32k FFT, fractional-octave smoothing, slope, averaging, max hold, hover readout with note names), **Mid + Side in two colours**. Utility-style **stereo section**: Mono, Bass Mono (20-300 Hz, 12/24/48 dB/oct) with Audition, Width 0-400 %, Balance, Mid/Side volume and a **linear-phase Mid/Side EQ** (per channel: high pass - bell - low pass, each band click-to-toggle, drag on the spectrum). Whole section switchable. |
| **Global** | Band filters for Motion + Shaper: **Min Phase** (LR24), **Analog** (LR12), **Mixed** (min phase below an adjustable split, linear phase above), **Linear Phase** (LR-shaped FIR, selectable slope), **Low Pre-Ring** (1.0.1: Linear Phase magnitudes with a blended min-phase phase in the bass - no pre-ringing in the low bands). Oversampling live/render **Off / Mid / HQ** (1.5): the factor follows the project sample rate - Mid = 2x at 44.1/48 kHz and off from 88.2 kHz, HQ = 4x at 44.1/48 kHz, 2x at 88.2/96 kHz, off at 176.4/192 kHz; render is used automatically when the host bounces offline. Auto gain (output follows input level), volume in/out with gang link, bit-exact latency-compensated bypass with optional **level-matched A/B** (MATCH, 1.0.2), automatic DC removal, resizable UI, 9 factory presets plus **your own presets** (SAVE button / preset menu, stored as `.clxpreset` XML in `Documents/EasyAudio Presets`, shared by every DAW). |

Constant latency in every setting (≈ 200 ms at 48 kHz, mostly linear-phase filters + the 4096 STFT); the host compensates it.

**LIVE mode** (header button, new in 1.3.0): ≈ 15 ms at 48 kHz (1.5.0, incl. de-click look-ahead and 2x IIR oversampling) for tracking and live playing. CLEAN uses one 512-pt STFT, oversampling is off, band filters run as IIR (minimum phase) and the Stereo / M/S EQ / air band become one minimum-phase FIR per channel with the same magnitude response (64-sample partitions). Resolution and oversampling are fixed while LIVE is on; switching re-prepares the DSP and reports the new latency to the host.

**Latency and anti-aliasing (1.5.0):** total latency at 48 kHz 204 -> 156 ms, LIVE 18 -> 15 ms.
- CLEAN uses an asymmetric analysis/synthesis window pair (Mauler & Martin 2007): the analysis window keeps the full FFT length (same frequency resolution), the synthesis window covers only its last half, so the STFT latency is halved (89 -> 47 ms in Multi). Perfect reconstruction (null test -138 dB).
- LIVE now oversamples Resynthesis and Shaper 2x with a polyphase IIR half-band (5 samples): hard-clip alias rejection 49 -> 81 dB.
- Linear-phase FIR partitions 256 -> 128 samples (-8 ms at the same CPU).
- SIMD dot product (SSE2 / NEON) for the de-click FIR and the true-peak interpolator.

**De-Click** (right panel since 1.5.2; new in 1.4.0, off by default, constant latency ≈ 8 ms):
a linear-phase 2.5 kHz split, per-channel detection of short (<= 3 ms) high-band bursts that rise far above the level just before them and fall back. Only that burst's high band is lowered (0.5 ms ramps); bass, mids, hi-hats and sibilants stay bit-exact. A candidate waits 2.5 ms: if the band below 2.5 kHz rises too, it is a real (broadband) transient such as a kick or rimshot and is left alone. Amount, Sensitivity, click counter. Factory preset **AI Snap Fix (De-Click)**.

**What's new in 1.0.3:** **Hole Fill** for CLEAN - new slider in the ADVANCED section (parameter `cleanHoleFill`, 0-100 %, default 0 %). Strong spectral cleaning leaves holes (bins pulled far down next to untouched ones), heard as a hollow, watery "musical noise". Hole Fill adds random-phase noise with the input's own spectral envelope (1/6 octave, ~80 ms smoothed) into the reduced bins only, capped at -12 dB of the removed energy, and stops when the removal stops. A random rotation per bin is shared by the channels, so the fill keeps the input's inter-channel phase (mono stays mono) while being uncorrelated with the signal. Delta still equals input minus output; no extra latency; 0 % is not computed at all, so old projects and presets stay bit-exact with 1.0.2. Manual: new section 6.1. Tests: `ClarityEngineTest` [6]-[6e] (cleaned band 5.5-10.5 kHz: hole -14.4 dB -> -11.1 dB at 100 %, added energy -12.1 dB re removed, fill fluctuation 0.3 vs 1.0 dB/frame, mono -> L == R, switching clean, delta exact to -188 dB) and `--proctest` (default 0 %, latency unchanged, bit-exact 2 s after switching off, Standard and Multi).

**What's new in 1.0.2:** **level-matched A/B** - new **MATCH** switch next to Bypass / Delta (parameter `abMatch`, off by default). With MATCH on, Bypass plays the original at the loudness of the processed sound, so a bypass comparison is no longer won by "louder = better". Both signals are measured with the BS.1770 short-term loudness (3 s) of `Source/Loudness.*`: the dry (latency-aligned) all the time, the processed output while you actually hear it; the offset is taken once the 3 s window holds processed audio only, ignores near-silence (below -60 LUFS), is clamped to +-12 dB and held while Bypass is on. Gain changes glide (~60 ms), so switching MATCH never clicks; the MONITOR header shows the applied offset (e.g. "A/B +1.8 dB"). Delta is unchanged, latency is unchanged, and with MATCH off bypass stays bit-exact. `--proctest`: processed vs Bypass+MATCH within 0.01 LU for Volume Out +6 dB / -8 dB and a driven shaper (plain bypass: -3.0 / +11.0 / -10.7 LU off), MATCH toggling max sample step 1.00x the sine slope, bypass toggle on a +6 dB setting 0.55x (plain bypass 3.7x).

**What's new in 1.0.1:** new band filter **Low Pre-Ring** (BAND FILTER menu, for MOTION and SHAPER). Same band shapes as Linear Phase, but the low bands get the causal phase of a minimum-phase crossover: the LR crossover allpass phases are blended per split (weight 1 at 150 Hz, ~0.45 at 1.2 kHz, 0 at 6 kHz) and shared by every band, so the band sum stays a flat allpass. Energy arriving more than 1 ms early: bass band -8.7 dB -> -145.7 dB, low-mid band -16.8 dB -> -66.7 dB (Linear -> Low Pre-Ring, impulse test in `ClarityEnhanceTest`). Latency unchanged; a few ms of group delay below ~150 Hz (inaudible there, Liski 2018). Based on a research pass (JOS/CCRMA, AES/JAES, IEEE TASLP) and a simulation. Hosts that automate the filter menu: the menu has one more entry, so its normalized automation values shift; saved projects keep their mode.

**What's new in 1.0.0 - new name EasyAudio:** Clarity-XL is now **EasyAudio** (the old name was too close to an existing audio trademark). Same plugin: plugin/manufacturer codes, CLAP ID, parameters and the `.clxpreset` format are unchanged, so projects made with Clarity-XL open with EasyAudio - remove the old `Clarity-XL.vst3` / `.clap` after installing. User presets are copied once from `Documents/Clarity-XL Presets` to `Documents/EasyAudio Presets` (the old folder is kept). Versions restart at 1.0.0, release tags are `easyaudio-vX.Y.Z` (the old `v1.x` tags belong to Clarity-XL). Fix: the default **Mixed Split** is now 250 Hz (was 140 Hz) - with the default 150 Hz crossover the "Mixed" filter mode used no minimum-phase crossover at all, so the bass band pre-rang by about 7 ms; now it does not. Projects keep their saved split.

**What's new in 1.5.9:** the OUT CLIP ceiling is now a **true-peak** ceiling at the very end: ITU-R BS.1770 style 4x detection and a smooth 1 ms look-ahead gain instead of the 1.5.8 hard clamp (Source/TruePeakGuard.*). 5 kHz pushed 6 dB over the ceiling: distortion + aliasing -56.4 dB (clamp: -23.7 dB), true peak -6.04 dBTP for a -6 dB ceiling (clamp: -5.48 dBTP). Latency +1.2 ms (constant; 156.8 ms, LIVE 15.9 ms at 48 kHz). Tests in `--proctest`.

**What's new in 1.5.8:** the **OUT CLIP ceiling is now final**. Measured before: with Auto Gain on (default) the output went up to 5.8 dB above the ceiling, Volume Out +3 dB added 3 dB (Stereo / Auto Gain / Volume Out come after the shaper). Now a guard at the very end of the chain enforces the same ceiling (no extra latency; Soft = knee only in the top 1 dB, Hard = clamp); the oversampled clipper in the shaper still does the shaping. Test: `--proctest` ("out clip is final"), study: `CLARITY_CLIPSTUDY=1 ClaritySnapshot --proctest`.

**What's new in 1.5.7:** **user manual** as PDF (14 pages, screenshots of every tab, quick-start recipes, signal flow, every control explained, appendix with all parameters generated from the plugin) - in `docs/` and in every release zip. Rebuild: `python3 docs/build_manual.py <ClaritySnapshot>`.

**What's new in 1.5.6:** the per-band transient box is called **TRANSIENT SHAPER** (generic term; "Transient Designer" is a trademark of SPL). Brand names removed from tooltips (air band).

**What's new in 1.5.5:** clearer names in the MATRIX: MID/SIDE -> **STEREO** (values *Mid+Side*, *Mid 60 %*, *Side only* instead of *L/R*, *100 % M*), TR/SUS -> **HITS/TAILS** (*Hits+Tails*, *Hits only*, *Tails 40 %* instead of *Full*, *% T*), TR ATTACK / TR SUSTAIN -> **PUNCH / TAIL**, now in their own **TRANSIENT SHAPER** box per band (it works with DYNAMICS on or off). The SATURATION box has a **curve** menu (Soft Clip / Hard Clip / Tanh / folds) - with Soft or Hard Clip it is the 3-band clipper, right in the MATRIX. The unlabelled slider on the SAT / CLIP page is now **EVEN AMT**. Same parameter IDs: projects and presets load unchanged.

**What's new in 1.5.4:** **CLAP** version for Windows, macOS and Linux (in every release zip under `CLAP/`), built with [clap-juce-extensions](https://github.com/free-audio/clap-juce-extensions) (MIT). Same sound, parameters, presets and latency as the VST3. Install: Windows `C:\Program Files\Common Files\CLAP`, macOS `~/Library/Audio/Plug-Ins/CLAP` (then `xattr -cr`), Linux `~/.clap`. Building without CLAP: `-DCLARITY_CLAP=OFF`.

**What's new in 1.5.3:** **Bypass** and **Delta** exclude each other: pressing one switches the other off (before, both could be lit, bypass won and Delta did nothing).

**What's new in 1.5.2:**
- **UP FLOOR** per band in the MATRIX dynamics (UP and DUAL): below this level quiet parts are no longer lifted; the lift fades out over 12 dB under the floor. Silence, noise and reverb tails stay down (before, the meter showed +18 dB on silence). Default -60 dB. Measured: a -80 dBFS tone gets 0.00 dB lift with the default floor; a -40 dBFS tone gets +8.9 dB with the floor at -60 and 0.0 dB with the floor at -30.
- **DE-CLICK** moved into the right panel (between ADVANCED and VOLUME), so it is always visible and the CLEAN graph is full height again. The button now reads **ON / OFF** (it showed "ON" while switched off). The header shows the latency and how many clicks were fixed.
- **RESYNTHESIS** strip reworked into three cards (LOW | MID / HIGH | AIR), each with a small 20 Hz-20 kHz bar that shows where it works (inspired by the band views of iZotope Ozone Exciter and HarmonEQ, and the sub / overtone split of ToneBoosters Enhancer). The LOW bar marks the SUB NOTE, the AIR bar follows AIR FREQ. The group headings no longer overlap.

**What's new in 1.5.1:** **AUTO attack / AUTO release** per band in the MATRIX dynamics (switches next to the sliders), and a separate **UP RATIO** for DUAL (downward and upward compression at once, each with its own ratio; DOWN or UP alone as before).
- Auto attack follows the crest factor (peak / RMS, 200 ms) as in Giannoulis, Massberg & Reiss, *Parameter Automation in a Dynamic Range Compressor* (JAES 2013): attack = 160 ms / CF^2 (0.1-80 ms) - short on spiky material, long on dense material.
- Auto release has two stages like classic hardware compressors: a fast stage from the same law (2 s / CF^2 - attack) and a slow stage (2.5 x Release) that only sustained level can charge; the higher one wins. Short peaks recover fast, long loud parts slowly (no pumping). Opto keeps its own two-stage release.
- Measured: after a 5 ms burst the quiet part is held down -15.2 dB with a fixed 200 ms release, -2.9 dB with auto release; a sharp onset passes at 0.0 dB with a fixed 30 ms attack, -6.1 dB with auto attack.

**What's new in 1.5** (Shaper hub, fewer duplicates):
- **MATRIX** page in the SHAPER tab (see the table above). All controls neutral = bit-exact 1.4 sound.
- **Dynamics per band** from mmCompressor (same author, AGPL-3.0, code in `Source/mmc/`).
- **Transient shaper per band** instead of one full-band shaper; it also follows STEREO (called MID/SIDE before 1.5.5). Old projects with the 1.4 shaper get the same attack / sustain on all three bands.
- **One harmonics control** (odd / even / both) instead of the ASYM switch. Even-only harmonics come from a twin shaper fed with the inverted signal: even part = (y(x) + y(-x)) / 2, so ADAA anti-aliasing stays valid. Old projects: ASYM off -> odd, on -> both.
- **Oversampling Off / Mid / HQ** that follows the sample rate (no fixed 8x at 96 kHz any more).
- Latency and anti-aliasing work (asymmetric CLEAN windows, LIVE 2x IIR oversampling, shorter FIR partitions, SIMD): see above.

**AI CHECK + loudness** (Analyzer tab, new in 1.4.0, measurement only): for IN and OUT, integrated / short-term loudness (ITU-R BS.1770-4, gated) and true peak (4x oversampled), plus long-term AI-artefact indicators with traffic lights - Shimmer (share of 6-14 kHz energy), Fog (spectral flatness 400 Hz-2 kHz), Bass S/M (side/mid below 200 Hz) and overall Side/Mid. Everything since RESET.

## Build

### Windows (one click)
1. Download / clone this repo.
2. Double-click **`Build-Windows.bat`** (asks for admin rights once).
   It installs VS 2022 Build Tools + CMake via winget if missing, clones JUCE 8.0.4, builds gently (2 compiler processes),
   closes Bitwig (to release the old DLL — save your project first!) and installs to `C:\Program Files\Common Files\VST3\EasyAudio.vst3`.
   Log: `Documents\easyaudio-build-log.txt`.

### Manual (any OS)
```bash
git clone --branch 8.0.4 --depth 1 https://github.com/juce-framework/JUCE.git JUCE
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target ClarityXL_VST3
```

### Tests (Linux, headless)
```bash
cmake -B build-test -DCMAKE_BUILD_TYPE=Release -DCLARITY_BUILD_TESTS=ON
cmake --build build-test -j4
./build-test/ClarityEngineTest_artefacts/Release/ClarityEngineTest        # spectral engine
./build-test/ClarityEnhanceTest_artefacts/Release/ClarityEnhanceTest      # crossovers, motion, shaper, chain
./build-test/ClaritySnapshot_artefacts/Release/ClaritySnapshot --proctest # full processor: bypass, latency, auto gain, M/S EQ ...
./build-test/ClaritySnapshot_artefacts/Release/ClaritySnapshot --bench    # CPU
./build-test/ClaritySnapshot_artefacts/Release/ClaritySnapshot out.png 0 tabAnalyzer   # UI screenshot
./build-test/ClarityTransientTest   # loudness (BS.1770), true peak, de-click, transient shaper
```
Headless Linux builds may need stub X11 extension headers (`-DCMAKE_CXX_FLAGS=-I/path/to/stubs`); ALSA/JACK/curl are disabled in CMake.

## Quick start
- AI vocal / Suno master: preset **AI Vocal Shimmer** or **Restore Lost (Suno Master)**, then press **Delta** to hear only what is removed.
- Dull, cut-off top end: **Air Regen 20-40 %**, then **Air Band** at 10-20 kHz. (40 kHz is very subtle.)
- Bass to mono: Analyzer tab -> Bass Mono 100 % at 100-150 Hz, check with Audition.
- Side bass out, keep it in the mid: Analyzer -> **EQ SIDE**, click the high-pass point, drag it to ~150 Hz.

## Credits & inspiration
- Shimmer detection ideas: [Deshimmer](https://github.com/TheApeMachine) (MIT) - implementation here is original.
- Air band behaviour modelled after published descriptions of the Mäag Audio EQ4 and the free Luftikus (lkjb).
- Waveshaper/clipper workflow inspired by Piranha (Darkpalace Studio), StandardCLIP (SIR Audio Tools), MWaveShaper (MeldaProduction).
- Analyzer modelled on the workflow of Voxengo SPAN, stereo tools on Ableton Utility.

All names are trademarks of their owners; this project is not affiliated with or endorsed by any of them and contains none of their code.

## License
**AGPL-3.0** (required because the plugin links JUCE 8 under its AGPLv3 option). See `LICENSE`.
