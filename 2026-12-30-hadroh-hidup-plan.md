# Hadroh Hidup Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A Windows VST3 that makes mixer recordings sound more alive in OBS with one knob.

**Architecture:** All sound processing lives in one plain C++ header, testable without JUCE. A thin JUCE plugin exposes the knobs and calls it. GitHub Actions builds the `.vst3`.

**Tech Stack:** C++17, JUCE 8.0.4, CMake, GitHub Actions (windows-latest).

**Spec:** `2026-12-30-hadroh-hidup-design.md`

## Global Constraints
- Windows 64-bit, OBS 33.1 or later, stereo, VST3.
- Limiter always on, ceiling -1 dB.
- Name "Hadroh Hidup". Knobs: Impact, Mid Air, High Air, Kendang/Kick, Lebar, Bass, Mendem, Vokal, Treble, Input, Bypass.
- Impact default 50%. Settings persist with OBS.
- No reverb.

## Review Focus
1. Sample rate 44.1 or 96 kHz: same behavior, no instability (Task 1).
2. NaN or infinite sample arrives: output stays finite, processing recovers (Task 1).
3. All knobs maxed on a clipped input: output never exceeds -1 dB (Task 1).
4. Mono source in OBS: plugin loads and processes (Task 2).
5. Knob turned during a live recording: no click or filter reset (Task 1).

---

### Task 1: Sound engine
**Files:** Create `src/Dsp.h`, `tests/dsp_test.cpp`

**Interfaces (produces):**
- `struct Params { float inputDb=-6, impact=0.5f, midAirDb=0, highAirDb=0, punch=0.3f, width=1.4f, bassDb=3, mudDb=-3, vocalDb=3, trebleDb=2; };`
- `class Engine { void prepare(double sampleRate); void set(const Params&); void process(float* left, float* right, int n); };`

Chain: input gain, 30 Hz high-pass, EQ (80 Hz shelf, 280 Hz bell, 3.5 kHz bell, 7 kHz shelf; formulas from "Hadroh Enhancer"), air exciter, transient punch below 200 Hz, compressor, width, limiter.
- Mid Air: saturated band around 2.5-6 kHz mixed back. High Air: same above 10 kHz. Effective amount = `impact * 8 dB + knob offset`, clamped to 0..12 dB.
- Compressor amount scales with `impact`. Punch = fast envelope minus slow envelope, applied to the low band.
- `set` must not clear filter state; gains ramp over 20 ms.

- [ ] **Step 1: Write failing tests** in `tests/dsp_test.cpp` (plain `assert`, one `main`), each at 44100, 48000, 96000:
  - `ceiling`: all knobs max, full-scale square input: `peak <= 0.8913f`.
  - `nan_recovers`: one NaN block then sine: every output `isfinite`, later RMS > 0.
  - `impact_zero_is_clean`: impact=0, air=0, punch=0, width=1, EQ and input=0, 1 kHz at 0.2: output RMS within 0.2 dB of input.
  - `impact_adds_air`: 4 kHz and 12 kHz tones: level at impact=1 is higher than at impact=0 by > 2 dB.
  - `punch`: 60 Hz burst: onset peak rises with punch=1.
  - `knob_change_no_click`: change impact 0 to 1 mid-sine: max sample-to-sample step < 0.2.
- [ ] **Step 2:** Run `g++ -std=c++17 tests/dsp_test.cpp -o /tmp/t && /tmp/t`. Expected: compile failure, `Dsp.h` missing.
- [ ] **Step 3:** Implement `src/Dsp.h`.
- [ ] **Step 4:** Run the same command. Expected: exit 0.
- [ ] **Step 5:** `git add src tests && git commit -m "add sound engine"`

### Task 2: Plugin and window
**Files:** Create `src/Plugin.cpp`, `CMakeLists.txt`

**Interfaces:** Consumes `Params`, `Engine` from Task 1. Produces CMake target `HadrohHidup_VST3`.

- Parameters held in `AudioProcessorValueTreeState`, ids: `input impact midair highair punch width bass mud vocal treble bypass`. State saved and restored as XML.
- `isBusesLayoutSupported` accepts mono and stereo; mono feeds both engine channels.
- Window layout as drawn in the spec: large Impact knob on top.

- [ ] **Step 1:** Write `CMakeLists.txt` (FetchContent JUCE 8.0.4, `FORMATS VST3`) and `src/Plugin.cpp`.
- [ ] **Step 2:** Verified by the Windows build in Task 3. Expected: no compile errors.
- [ ] **Step 3:** `git add CMakeLists.txt src && git commit -m "add VST3 plugin"`

### Task 3: Windows build and install guide
**Files:** Create `.github/workflows/build.yml`, `README.md`

- [ ] **Step 1:** Workflow on push and manual run: build and run `dsp_test`, build `HadrohHidup_VST3` Release, run pluginval strictness 5 (covers state restore and mono), upload artifact `HadrohHidup-windows`.
- [ ] **Step 2:** `README.md` in Indonesian: create GitHub repo, upload files, download artifact, copy to `C:\Program Files\Common Files\VST3`, add the OBS "VST3 Plugin" filter.
- [ ] **Step 3:** Push to the user's repo. Expected: workflow green, artifact present.
- [ ] **Step 4:** User loads it in OBS and records 30 s; tune values from what they hear.
