---
title: "EasyAudio User Manual"
subtitle: "Restoration and mastering plugin for AI-generated and codec-damaged audio"
version: "1.0.3"
---

# 1. Overview

EasyAudio (formerly **Clarity-XL**, renamed in version 1.0.0) is a free, open-source (AGPL-3.0) audio plugin for **VST3 and CLAP** on Windows, macOS and Linux, plus a
standalone app. It is made for music that came out of AI generators (Suno, Udio, ...) or through lossy codecs (MP3,
low-bitrate streams), and it does four jobs:

1. **Clean** - remove the "watery" shimmer, codec birdies, harsh resonances and metallic clicks.
2. **Restore** - rebuild what got lost: sub bass, harmonics, the top octave ("air").
3. **Shape** - per-band dynamics, transient shaping, saturation and clipping in three bands.
4. **Finish** - stereo tools, a linear-phase Mid/Side EQ, loudness and AI-artefact metering.

Every block can be switched off; a block that is off costs no CPU and leaves the signal untouched.

![The CLEAN tab with the reduction curve, the RESYNTHESIS strip (bottom) and the right panel](img/clean.png)

# 2. Installation

Download the zip for your system from the GitHub **Releases** page
(`https://github.com/lichess12345/EasyAudio/releases`). Each zip contains `VST3/`, `CLAP/`, `Standalone/` and this
manual.

| System | VST3 folder | CLAP folder |
|---|---|---|
| Windows | `C:\Program Files\Common Files\VST3` | `C:\Program Files\Common Files\CLAP` |
| macOS | `~/Library/Audio/Plug-Ins/VST3` | `~/Library/Audio/Plug-Ins/CLAP` |
| Linux | `~/.vst3` | `~/.clap` |

- **macOS:** the builds are not notarised. After copying run `xattr -cr` on the `.vst3`, `.clap` and `.app`.
- **Updating:** replace the old `EasyAudio.vst3` / `EasyAudio.clap`. Projects and presets keep working: parameter
  IDs never change, older settings are converted automatically.
- **Coming from Clarity-XL (1.5.x)?** EasyAudio is the same plugin under a new name and keeps the plugin IDs, so your
  projects open with EasyAudio. Remove (or rename) the old `Clarity-XL.vst3` / `Clarity-XL.clap` so the host does not
  see two plugins with the same ID. Your own presets are copied once from `Documents/Clarity-XL Presets` to
  `Documents/EasyAudio Presets`; the old folder is left as it is.
- **VST3 or CLAP?** Both sound identical (verified with a null/curve test). Use CLAP in hosts with native CLAP
  support (e.g. Bitwig, REAPER); a project that already uses the VST3 will not switch by itself.
- Rescan plugins in your DAW after installing.

# 3. Quick start

1. Insert EasyAudio on the master bus or on a stem. The **Default** preset cleans gently (CLEAN on, Strength 100 %).
2. Press **Delta** (right panel) to hear *only what is removed*. You should hear hiss, shimmer and ringing - not the
   music. If you hear vocals or instruments, lower **Strength** or raise **Mask Knee**.
3. Release Delta, then pick a preset with the `<` `>` buttons or the preset menu.

| You hear ... | Try |
|---|---|
| Watery, phasey vocals ("AI shimmer") | Preset **AI Vocal Shimmer**, then Delta to check |
| Whole Suno/Udio track sounds thin and dull | **Restore Lost (Suno Master)** |
| MP3 / stream artefacts, swirly highs | **Codec Fix (MP3)** |
| Metallic snaps on syllables | **AI Snap Fix (De-Click)**, or turn DE-CLICK on |
| Whistling resonances | **Resonance Tamer** |
| Static, lifeless stereo | **Analog Motion (Mix Bus)** or **Wide & Alive (Stems)** |
| Dull top end, cut off above 16 kHz | **Air Regen** 20-40 %, then **Air Band** at 10-20 kHz |
| Strong cleaning sounds hollow or "gurgly" | **Hole Fill** 20-40 % (CLEAN, ADVANCED) |
| Bass wobbles in stereo | ANALYZER tab: **Bass Mono** 100 % at 100-150 Hz, check with **Audition** |

# 4. Signal flow

```
Input -> Volume In -> CLEAN (spectral + Hole Fill) -> DE-CLICK -> RESYNTH -> MOTION -> SHAPER (3 bands + OUT CLIP)
      -> DC removal -> STEREO / M-S EQ -> Auto Gain -> Volume Out -> OUT CLIP true-peak guard -> Output
```

- Latency is **constant** in every setting (about 157 ms at 48 kHz); your DAW compensates it automatically.
- **LIVE** mode (header) drops it to about 16 ms for recording and playing live (see section 12).
- **Bypass** is latency-compensated and bit-exact. With **MATCH** on (1.0.2) the bypassed signal gets one smooth gain
  so it is as loud as the processed output (level-matched A/B, see section 5.1); latency does not change.

# 5. The window

**Header:** version, preset name with `<` `>` and **SAVE**, **LIVE**, the four tabs, **RESOLUTION**
(Standard / Multi), **OS LIVE** and **OS RENDER** (oversampling Off / Mid / HQ).

**Meters (centre):** input and output level, left and right.

**Right panel - always visible:**

| Section | Controls |
|---|---|
| MONITOR | **Bypass** (whole plugin), **Delta** (hear only what CLEAN removes). The two exclude each other. **MATCH** (1.0.2): level-matched A/B - Bypass plays the original at the loudness of the processed sound; the header shows the applied offset (e.g. *A/B +1.8 dB*). Below: on/off for **CLEAN, RESYNTH, MOTION, SHAPER**. |
| TUNE | **Strength** (how much CLEAN removes), **Detail** (sensitivity to fast fluctuations), **Attack / Release** (how fast the reduction reacts and recovers), **Bright** (high-shelf compensation above 6 kHz, -6 to +6 dB). |
| ADVANCED | **HPSS Harmonic / Percussive** (how strictly tones and hits are protected), **Mask Knee** (soft knee of the reduction onset), **Transient** (protection of broadband onsets), **Res Depth / Selectivity / Res Threshold** (resonance suppressor), **Range** (maximum reduction), **Mix**, **Masking** (only remove what is audible). |
| DE-CLICK | **ON/OFF**, **Amount**, **Sensitivity**; the header shows its latency and how many clicks were fixed. |
| VOLUME | **AUTO GAIN** (output follows the input level), **LINK** (gang In/Out), **Volume In / Out**. |

Hover over any control to see a tooltip that explains it.

## 5.1 Level-matched A/B (MATCH)

Our ears judge "louder = better": if the processed sound is 2 dB louder than the original, a bypass comparison
says nothing about the sound itself. **MATCH** removes that difference.

- **How it works:** EasyAudio measures the loudness (ITU-R BS.1770 short-term, 3 s window) of the original
  (latency-aligned, before Volume In) all the time, and of the processed output while you listen to it. When you
  press **Bypass** with MATCH on, the original is played with the difference as a gain, so both sides of the
  comparison are equally loud. Everything that changes the level counts: CLEAN, RESYNTH, the SHAPER, Volume In / Out
  and Auto Gain.
- **The header** of the MONITOR section shows the gain that is applied right now, e.g. *A/B +1.8 dB* (the original
  is raised by 1.8 dB because the processed sound is 1.8 dB louder). It is only shown while Bypass and MATCH are on.
- **Measured while you listen:** the processed sound only exists while Bypass is off, so the offset is taken after
  about 3 s of listening to the processed sound and then **held** while Bypass is on. After a big change of the
  settings, listen to the processed sound for 3-4 s before pressing Bypass. Before the first measurement (for example
  right after loading a project in Bypass) the offset is 0 dB.
- **Limits:** the offset is kept within +-12 dB, near-silence (below -60 LUFS) is ignored, so pauses and fade-outs
  do not change it, and a change of the offset glides in over about 60 ms (no clicks when you switch MATCH).
- **Unchanged:** MATCH does nothing while Bypass is off, Delta works as before, the latency stays the same, and with
  MATCH off (default) Bypass is bit-exact as always. Presets do not change MATCH.

# 6. CLEAN tab

![CLEAN](img/clean.png)

CLEAN is a spectral cleaner. It splits the sound into **tonal** parts (steady over time), **percussive** parts
(short, broadband) and everything else. "Everything else" - shimmer, birdies, watery hash - is turned down.
A resonance suppressor additionally tames narrow peaks that ring for too long.

- **The curve** (WEIGHT) sets *where* in the spectrum CLEAN may work. Drag the four nodes; lower = less cleaning
  in that range. The green line shows the current reduction.
- **RESOLUTION:** *Standard* (one 2048-point analysis) or *Multi* (4096 below 2 kHz for precise bass, 1024 above
  for fast highs).
- **Masking** (right panel): with a psychoacoustic model only artefacts that are actually audible are removed.
- **Hole Fill** (right panel, 1.0.3): puts a little soft noise back where CLEAN cuts deep - see section 6.1.
- **DE-CLICK** (right panel) removes the short metallic snaps AI codecs put on syllable onsets. Only the part
  above 2.5 kHz of the click is lowered; kicks and rimshots are recognised (they also have low frequencies) and
  left alone.

## 6.1 Hole Fill

Strong cleaning can leave **holes**: bins that are pulled far down while their neighbours stay, so the rest of the
sound gets a hollow, "watery" or gurgling quality (the classic *musical noise* of spectral cleaners). **Hole Fill**
(ADVANCED, below Masking) adds a little noise back into exactly those holes:

- The noise has the **tone of the music**: its spectrum follows the input, smoothed over 1/6 octave and about 80 ms,
  so it is steady and has no gurgle of its own.
- It goes **only where CLEAN reduces** - bins that are not touched get no fill - and it is **capped at -12 dB of the
  energy that was removed** there. It fills holes, it never rebuilds the artefact you just removed.
- It **stops with the removal**: when CLEAN stops cutting (or the music stops), the fill stops too.
- **Stereo stays stereo:** a mono signal gets a mono fill, a side-only signal a side-only fill.
- **Delta** includes it: Delta still plays exactly *input minus output*.
- **0 % = off** (default): the sound is identical to version 1.0.2. Old projects and presets load at 0 %.
  No extra latency, in every setting.

**How to use it:** after setting Strength / Range high enough to remove the artefacts, raise Hole Fill to
**20-40 %** and listen to sustained notes and reverb tails - they should sound full again, without the shimmer
coming back. 100 % is the maximum the cap allows; with gentle cleaning Hole Fill has almost nothing to do.

# 7. RESYNTHESIS (strip below every tab)

Three cards. The small bar under each title shows where in the spectrum (20 Hz - 20 kHz) the card works.

| Card | Controls | Use |
|---|---|---|
| LOW | **Sub** (sub-octave), **Sub Note** (upper limit as a musical note, E1-C3), **Low Harm** (bass overtones - bass audible on small speakers) | Thin AI bass |
| MID / HIGH | **Mid Harm**, **High Harm** (harmonic exciters) | Dull, flat mids and highs |
| AIR | **Air Band** (broad boost-only shelf, 0 to +15 dB), **Air Freq** (2.5-40 kHz corner), **Air Regen** (rebuilds the top octave a codec cut off) | Missing "air" |

Start with Air Regen, then add Air Band. 40 kHz is very subtle; 10-20 kHz is clearly audible.

# 8. MOTION tab

![MOTION](img/motion.png)

Four bands (crossovers X1-X3), each with **ON**. Adds slow, random analog-style movement:

- **Motion** - amount of slow drift (phase and level), independent per channel - the mix "breathes".
- **Spread** - how differently left and right drift (width).
- **Lean** - shift the band to the left or right.
- **Level** - band volume.
- **Rate** - speed of the movement. **BAND FILTER / LIN. SLOPE / MIXED SPLIT** - crossover type (see section 12).

# 9. SHAPER tab

The SHAPER has two pages: **MATRIX** (everything per band at a glance) and **SAT / CLIP** (details).
Three bands: LOW, MID, HIGH (crossovers on the SAT / CLIP page).

## 9.1 MATRIX

![MATRIX](img/matrix.png)

Each band column has five boxes, top to bottom:

**1. Where it acts - STEREO and HITS/TAILS.** These two knobs decide *where* the band's processing
(dynamics, transient shaper, saturation) is applied. Only the *change* is steered; the unprocessed band itself
is never altered.

| Knob | Turn left | Centre | Turn right |
|---|---|---|---|
| STEREO | more on the sides ("Side only" = centre untouched) | Mid+Side (everywhere) | more on the centre ("Mid only" = sides untouched) |
| HITS/TAILS | only on the tails between hits (sustain, reverb, breaths) | Hits+Tails (always) | only on the hits (drum and syllable onsets) |

Example: saturate only the hits in the centre of the low band = LOW STEREO right, HITS/TAILS right.

**2. TRANSIENT SHAPER - PUNCH and TAIL.** A transient shaper per band, independent of DYNAMICS.
**PUNCH** makes hits louder (+) or softer (-); **TAIL** makes what rings on after a hit louder / roomier (+) or
shorter and drier (-). Brings back drum and piano hits that AI generation smeared.

**3. DYNAMICS.** A compressor per band (core from mmCompressor). Switch it on with **DYNAMICS**.

- **Model** menu: Digital, VCA, FET, Opto, Tube, PWM - different detector behaviour.
- **DOWN / UP / DUAL** (button cycles):
  - **DOWN** - classic compression: loud parts above THRESH are turned down by RATIO.
  - **UP** - upward compression: quiet parts below THRESH are lifted (max +18 dB).
  - **DUAL** - both at once; RATIO is the downward ratio, **UP RATIO** the upward one.
- Meter: red = gain reduction, teal = lift.
- **UP FLOOR** (UP / DUAL): below this level nothing is lifted (fades out over 12 dB). Keeps silence, noise and
  reverb tails down.
- **ATTACK / RELEASE** with **AUTO**: auto attack follows the crest factor (fast on spiky, slow on dense material);
  auto release has a fast and a slow stage like hardware compressors.

**4. SATURATION.** **SATURATION** switches the band shaper on; the menu next to it chooses the **curve** -
*Soft Clip* or *Hard Clip* make it a **3-band clipper**, *Tanh*, *Sine Fold*, *Tri Fold* are colours,
*Linear* is clean gain. **HARM** chooses the harmonics: **ODD** (bright, edgy), **EVEN** (warm, round), **BOTH**.
**DRIVE** sets how hard it is driven.

**5. OUTPUT** - band level after processing.

## 9.2 SAT / CLIP

![SAT / CLIP](img/satclip.png)

The detailed view of the same three band shapers plus the output clipper:

- **X1 / X2** - crossovers between LOW, MID, HIGH. **BAND FILTER** etc. as in section 12.
- Per band: **ON**, **curve**, a picture of the transfer curve, **Drive**, **Ceiling** (clip level of this band),
  **Mix** (parallel), **2nd Harm / 3rd Harm** (level-independent harmonic generators), **Output**,
  **ODD / EVEN / BOTH** and **EVEN AMT** (strength of the even harmonics).
- **OUT CLIP** - a clipper on the *sum* of the three bands (Soft / Hard, **Ceiling**, **Lookahead** 0-5 ms).
  **USE** applies the look-ahead suggested from the measured peak rise time. The band clippers limit each band;
  the sum of the bands can still exceed 0 dBFS - OUT CLIP catches that.
- **The ceiling is final and a true-peak ceiling (since 1.5.9):** Stereo, Auto Gain and Volume Out come after the
  shaper and could raise the level again (measured: up to 5.8 dB above the ceiling). A **true-peak guard** at the very
  end keeps the output at the ceiling: it measures the peaks *between* the samples (4x interpolation as in
  ITU-R BS.1770) and turns the level down smoothly 1 ms ahead of each peak instead of cutting it. Measured with a
  5 kHz tone pushed 6 dB over the ceiling: distortion and aliasing -56 dB (a hard cut: -24 dB), true peak -6.04 dBTP
  for a -6 dB ceiling. Below the ceiling nothing changes. It adds about 1.2 ms of (constant) latency.
- All shaping runs oversampled with anti-derivative anti-aliasing, so even hard clipping stays clean.

# 10. ANALYZER tab

![ANALYZER](img/analyzer.png)

- **Spectrum:** Mid (teal) and Side (orange), In / Out / Hold. **BLOCK** (FFT size), **SMOOTH**, **SLOPE**,
  **AVERAGE**, **CHANNEL**, **RANGE**. Hover shows frequency, note and level.
- **AI CHECK** (measurement only, since RESET): loudness (integrated I, short-term S, true peak TP) for input and
  output, plus traffic lights:

| Light | Measures | Meaning when red |
|---|---|---|
| Shimmer | share of energy at 6-14 kHz | typical AI shimmer / hiss |
| Fog | spectral flatness 400 Hz-2 kHz | muddy, "foggy" mids |
| Bass S/M | side vs. mid below 200 Hz | bass is too wide |
| S/M | overall side vs. mid | very wide or out-of-phase mix |

- **Stereo section** (switch **ON**): **MONO**, **BASS MONO** + **BASS MONO FREQ** + slope with **AUDITION**
  (hear only what is made mono), **MID / SIDE VOLUME**, **WIDTH** 0-400 %, **BALANCE**.
- **EQ MID / EQ SIDE:** a linear-phase EQ for mid or side - high pass, bell, low pass. Click a node on the
  spectrum to switch it on, drag to set it. Example: EQ SIDE, high pass at about 150 Hz keeps the bass centred.

# 11. Presets

- `<` `>` step through presets; the name opens the preset menu.
- Factory presets: Default, AI Vocal Shimmer, Full Mix Gentle, Stem Cleanup, Codec Fix (MP3), Resonance Tamer,
  Restore Lost (Suno Master), Analog Motion (Mix Bus), Wide & Alive (Stems), AI Snap Fix (De-Click).
- **SAVE** stores your own preset as a `.clxpreset` file in `Documents/EasyAudio Presets` - shared by every DAW
  and by VST3 and CLAP.
- A preset does not change Bypass, MATCH, LIVE or the section on/off switches.

# 12. Latency, LIVE and oversampling

- **Normal mode:** about 157 ms at 48 kHz, constant; best quality (linear-phase filters, long analysis).
- **LIVE:** about 16 ms; CLEAN uses a short analysis, filters become minimum phase. Use it while recording or
  playing, switch it off for mixing and rendering.
- **OS LIVE / OS RENDER:** oversampling for the saturation and resynthesis - **Off**, **Mid** (up to about 44 kHz
  bandwidth: 2x at 44.1/48 kHz, off from 88.2 kHz) and **HQ** (about 88 kHz: 4x at 48 kHz, 2x at 96 kHz).
  RENDER is used automatically when your DAW bounces offline.
- **BAND FILTER** (MOTION / SHAPER crossovers): **Min Phase** (LR24), **Analog** (LR12), **Mixed** (minimum phase
  below MIXED SPLIT, linear phase above; default split 250 Hz, so the default 150 Hz crossover is minimum phase and
  the bass band does not pre-ring - before 1.0.0 the default was 140 Hz, which left every crossover linear phase), **Linear Phase** (with LIN. SLOPE)
  and **Low Pre-Ring** (1.0.1, with LIN. SLOPE).
- **Low Pre-Ring** keeps the exact band shapes of Linear Phase but gives the low bands the causal phase of a
  minimum-phase crossover ("phase blend": the LR crossover phases are blended - full at the 150 Hz split, about half
  at 1.2 kHz, none at 6 kHz). Result for the default splits: the bass band no longer rings *before* a kick or bass
  note (energy arriving more than 1 ms early drops from -9 dB to below -140 dB, low-mid band from -17 dB to -67 dB),
  highs stay linear phase, the band sum is still flat and the latency does not change. The price is a few ms of
  group delay below about 150 Hz, which is inaudible there. Use it when Linear Phase makes kicks or basslines
  sound smeared or "pre-echoed".

# 13. Tips and troubleshooting

- **Too much removed?** Lower Strength, raise Mask Knee, turn Masking on, or lower the WEIGHT curve in that range.
- **Cleaned sound hollow, watery or gurgling?** Raise **Hole Fill** (20-40 %) instead of lowering Strength.
- **Always check with Delta** - if you hear music in Delta, it is too much.
- **Louder is not better:** AUTO GAIN keeps the output at the input loudness, and **MATCH** (next to Bypass) makes
  Bypass as loud as the processed sound, so you compare honestly.
- **Plugin window too big/small:** drag the corner at the bottom right.
- **CPU:** switch off blocks you don't use; set OS LIVE to Off; use Resolution Standard.
- **macOS "damaged" message:** run `xattr -cr` on the plugin (section 2).
- **A changed parameter jumps back in the host's generic editor:** use the plugin window, or type the value
  (in Bitwig: double-click the value, type, Enter).

# 14. Credits and license

- Compressor core from **mmCompressor** (same author, AGPL-3.0). CLAP via **clap-juce-extensions** (MIT).
- Ideas and algorithms are credited in the README and `docs/ARCHITECTURE.md` (HPSS, Johnston masking model,
  Giannoulis/Massberg/Reiss auto attack, asymmetric STFT windows, ADAA).
- All product names mentioned in the documentation are trademarks of their owners; EasyAudio is not affiliated
  with them and contains none of their code.
- License: **AGPL-3.0**. Source code: `https://github.com/lichess12345/EasyAudio`.

# Appendix A - All parameters

Generated from the plugin itself (`ClaritySnapshot --params`), so names, ranges and defaults are exact.
Parameters marked *(legacy)* are kept only so old projects load.

