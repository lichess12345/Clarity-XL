# Notes for AI coding agents

- **Name (1.0.0):** the product is **EasyAudio**, formerly Clarity-XL. Visible names (PRODUCT_NAME, UI, manual, zips, preset folder) say EasyAudio; internal identifiers keep `Clarity` (classes, CMake target `ClarityXL`, test targets, `CLARITY_*` options) and the plugin IDs never change (`Clrt`/`Clxl`, CLAP ID `com.clarity-audio.clarity-xl`, parameter IDs, `.clxpreset`) so old projects load. Release tags: `easyaudio-vX.Y.Z` (commit message `[release easyaudio-vX.Y.Z]`).

- **Build/test loop (Linux):** configure with `-DCLARITY_BUILD_TESTS=ON`, then run `ClarityEnhanceTest`, `ClarityEngineTest`, `ClarityTransientTest` and `ClaritySnapshot --proctest` (`ClarityLatencyProbe` prints where the latency comes from). All must print OK/PASSED before shipping. `ClaritySnapshot <png> <preset> <buttonComponentID>` renders the UI (e.g. `tabShaper`, `tabAnalyzer`, `tabMotion`) for visual checks.
- **Use `-j4` or less** when compiling JUCE on small machines; on Windows the bat uses `/m:1` + `CL=/MP2` because parallel MSBuild crashed a low-RAM laptop. LTO is disabled (MSVC ICE in LTCG).
- **Adding a parameter:** `ParamID` in `PluginProcessor.h` -> `createLayout()` -> the matching `current*()` struct builder -> UI attachment. Presets reset everything except `bypass` and `*On` toggles before applying their values.
- **Adding a processing stage:** keep latency constant (pad with `DelayLine`), add it to `prepareToPlay` latency sum and to `dryTotal`, provide a neutral path, extend `--proctest`.
- **Band splitting:** use `BandSplitter` (never raw LR filters) so the global filter mode applies; for fixed internal splits use Linear mode with slope 2 (minimal pre-ringing).
- **Linear-phase EQ curves:** build a magnitude lambda and call `BandSplitter::designFromMagnitude`; analog prototypes can be evaluated directly (no bilinear cramping, works above Nyquist corners such as a 40 kHz air band).
- Windows path assumptions live only in `Build-Windows.bat`.
- **SIMD:** hot loops go through `SimdMath.h` (SSE2 baseline, AVX2/FMA at runtime, NEON on ARM). No inline assembler (64-bit MSVC has none).
- **State migration:** when a parameter replaces an older one, keep the old ID in the layout (rename it "(legacy)") and convert in `ClarityAudioProcessor::migrateState` (runs for host state and user presets); test it in `--proctest`.
- **Shaper hub:** a band that is hub-neutral (`ShapeBand::hubNeutral()`) must take the old `shapeBand` path so old projects stay bit-exact. `Source/mmc/` is shared with mmCompressor - fix bugs in both repos.
- **Keep work safe:** push work in progress to a `*-wip` branch after every step; release by merging to `main` with `[release vX.Y.Z]` in the commit message.

- CLAP (1.5.4): `clap_juce_extensions_plugin` in CMakeLists.txt, pinned commit of free-audio/clap-juce-extensions (FetchContent). JUCE 8.0.11+ needs a newer clap-juce-extensions (headless module refactor) - bump both together.
- **Keep the user manual current (rule since 1.5.7):** every change a user can see or hear updates `docs/MANUAL.md` in the same commit (chapter, signal flow, `version:`), re-renders `docs/img/*.png` (`ClaritySnapshot <png> 0 "<buttonIDs>" 1590`: `""`, `tabMotion`, `tabShaper`, `tabShaper,subSat`, `tabAnalyzer`) and rebuilds the PDF (`docs/EasyAudio-Manual.pdf`) with `python3 docs/build_manual.py <ClaritySnapshot>` (the parameter appendix is generated from the plugin - never edit `docs/PARAMETERS.md` by hand). CI ships `docs/EasyAudio-Manual.pdf` + `docs/img` in every release zip under `Manual/`.
