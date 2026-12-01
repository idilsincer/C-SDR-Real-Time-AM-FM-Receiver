# Architecture and Signal-Processing Design

This document is the design reference for the real-time AM/FM SDR receiver. It
describes the modules that exist in the repository, their contracts, the DSP
mathematics, the hardware assumptions and the known limitations.

## 1. Target architecture

```
                 +-----------------+
   USB (RTL) --->|  RTLSDRSource   |---+
                 +-----------------+   |     +----------------+     +---------------+
                                       +---->|                |---->| AudioOutput   |--> speakers
                 +-----------------+   |     | SignalProcessor|     | (PortAudio)   |
                 | SyntheticSource |---+     |  freq shift    |     +---------------+
                 +-----------------+         |  FIR channel   |
                        (IQ, complex float)  |  decimation    |     +---------------+
                                             |  AM/FM demod   |---->| Spectrum      |
                                             |  audio LPF     |     | Analyzer      |
                                             +----------------+     | (FFTW3, Hann) |
                                                    ^               +---------------+
                                                    |
                                             +----------------+
                                             |  sdr-receiver  |   CLI orchestration,
                                             +----------------+   state, safe shutdown
```

Modules (one concern each):

| Module | Responsibility | Status |
|---|---|---|
| `ISdrSource` | abstract IQ producer contract | done |
| `SyntheticSignalSource` | deterministic synthetic RF (AM/FM/tone/AWGN) | done |
| `RTLSDRSource` | librtlsdr acquisition, CU8 -> complex float, drop accounting | done (optional at build) |
| `FrequencyShifter` | complex mixer, phase-continuous NCO | done |
| `ComplexFirFilter` / `RealFirFilter` | streaming FIR filtering | done |
| `designLowPassFir` | Blackman-windowed-sinc FIR design | done |
| `ComplexDecimator` / `RealDecimator` | anti-alias FIR + integer decimation | done |
| `AmDemodulator` | envelope detection + DC blocker | done |
| `FmDemodulator` | phase-difference discriminator + de-emphasis | done |
| `LinearResampler` | arbitrary-rate linear interpolation | done |
| `AudioProcessor` | DC block -> audio LPF -> decimate -> resample -> gain/limit | done |
| `SignalProcessor` | multi-stage channel filter + demodulation + audio chain | done |
| `SpectrumAnalyzer` | windowed FFT, bin mapping, dB display | done |
| `WavWriter` | streaming 16-bit PCM WAV recording | done |
| `AudioOutput` | PortAudio streaming, underrun tracking | done (optional at build) |
| `sdr-receiver` | CLI: tuning, mode, spectrum, recording, playback | done |
| `RadioGUI` | graphical front end | not planned |

Key rule enforced throughout: **the DSP core has no dependency** on a GUI toolkit,
PortAudio, or librtlsdr. `sdr_core` links only the C++ standard library and FFTW3.
`AudioOutput` lives in `sdr_audio`; `RTLSDRSource` lives in `sdr_rtlsdr`, which is
only built when `librtlsdr` is found. The receiver binary links whichever optional
backends are available.

## 2. Signal flow and sample-rate plan

One baseband stream, three rate domains:

```
RF:   x[n] @ fs = 2.048 MS/s   complex float, ~2 MHz captured bandwidth
        |  frequency translation (tune within the captured band)
        |  FIR low-pass (channel selection) + decimate by 2, repeated
CH:   x[m] @ e.g. 512 kS/s (FM) / 16 kS/s (AM)
        |  demodulation (envelope / phase difference)
        |  audio DC block, audio LPF, decimation, rate conversion
AUD:  a[k] @ 48 kHz   mono float, fed to PortAudio and/or WavWriter
```

Every stage names its input and output rate explicitly; rate changes are only legal
through a decimation stage that applies an anti-aliasing FIR first.

The channel decimator is **multi-stage**: each stage halves the rate with its own
anti-aliasing filter whose transition band is `fs_stage/2 - channelBW/2`. Repeated
halving keeps transition bands wide and filters short, so the total work is far
below one narrow filter at the RF rate. The number of stages is chosen so the
channel rate stays at least `2.5 * channelBandwidth` and at least the audio rate.

Example (defaults, `fs = 2.048 MS/s`):

| Mode | Channel BW | Stages | Channel rate | Audio |
|---|---|---|---|---|
| FM | 200 kHz | 3 (div 8) | 256 kS/s | 48 kHz |
| AM | 10 kHz | 7 (div 128) | 16 kS/s | 48 kHz |

## 3. DSP mathematics

### 3.1 Complex baseband sampling

Samples are `x[n] = I[n] + j*Q[n]`, nominally linear full scale = 1.0. The receiver is
tuned to a center frequency `fc`; a carrier at `fc` appears at 0 Hz, and a carrier at
`fc + f` appears at `+f` in the baseband spectrum. The captured bandwidth equals the
sample rate `fs`, so the displayed spectrum covers `[fc - fs/2, fc + fs/2)`.

`SourceConfig` holds `centerFrequencyHz`, `sampleRateHz`, `gainDb` and
`automaticGain`; `SourceConfig::describe()` produces the one-line status used by the
CLI.

### 3.2 Synthetic signal generation

Audio tone `m(t) = sin(2*pi*fa*t)`.

* **AM (DSB-LC):** `x[n] = A*(1 + d*m(t))*exp(j*2*pi*fo*t)`, depth `d in [0,1]`.
  Envelope `|x[n]| = A*(1 + d*m(t))` is exactly what an envelope detector recovers.
* **FM:** instantaneous frequency `f_i(t) = fo + df*m(t)`, phase integrated as
  `phi[n] = phi[n-1] + 2*pi*(fo + df*m(t_n))/fs`. Peak deviation `df` = 75 kHz for
  broadcast WBFM, 2.5-5 kHz for NBFM.
* **Noise:** additive white Gaussian, `sigma` per I/Q component, seeded
  `std::mt19937` + `std::normal_distribution`, reproducible per seed.

Phases are wrapped to `[-pi, pi)` every sample (via `std::remainder`) so arbitrarily
long runs do not lose precision. Generation is stateful and continuous across
`read()` calls.

### 3.3 Frequency translation

The desired carrier sits at `channelOffsetHz` in the captured band. The
`FrequencyShifter` multiplies by `exp(-j*2*pi*offset*n/fs)` using a recursive complex
rotation (two real multiplies and two adds per sample), recomputing the oscillator
from absolute phase every 256 samples to stop drift. The phase is continuous across
`process()` calls.

### 3.4 FIR design and filtering

`designLowPassFir` builds a linear-phase windowed-sinc low-pass:

```
h[i] = 2*fc/fs * sinc(2*fc/fs * (i - M)) * w[i],   M = (N-1)/2
w[i] = Blackman: 0.42 - 0.5*cos(2*pi*i/(N-1)) + 0.08*cos(4*pi*i/(N-1))
```

Taps are normalized so `sum(h) = 1` (unity DC gain). The Blackman window gives about
58 dB stopband attenuation; the required length for a transition band `Δf` is
approximately `N ~ 5.5 * fs / Δf`. `N` must be odd so the group delay `(N-1)/2` is an
integer.

`ComplexFirFilter` and `RealFirFilter` keep a circular history buffer and are exactly
block-size independent: splitting an input stream at any boundary yields the same
output samples.

### 3.5 Decimation

`ComplexDecimator` / `RealDecimator` run the anti-aliasing FIR at the input rate and
keep one filtered sample every `factor` samples. The decimation phase is preserved
across calls, so the output stream is continuous.

### 3.6 AM demodulation

The envelope is `|x[n]|`; a one-pole DC blocker with corner `f_c` removes the carrier
term:

```
y[n] = |x[n]| - s[n-1]
s[n] = a*s[n-1] + (1-a)*|x[n]|,   a = exp(-2*pi*f_c/fs)
```

The state is initialized to the first sample to avoid a startup transient. For a
DSB-LC signal, `y[n]` is the audio modulation scaled by `A*d`.

### 3.7 FM demodulation

The phase-difference discriminator computes the phase advance between consecutive
samples:

```
Δφ[n] = arg(x[n] * conj(x[n-1]))
f_i[n] = Δφ[n] * fs / (2*pi)
a[n] = f_i[n] / peakDeviation
```

`arg()` wraps into `(-pi, pi]`, which is unambiguous as long as the peak deviation
stays below `fs/2` (guaranteed by the channel rate plan). The output is normalized
so that full deviation maps to `±1`.

**De-emphasis** is a one-pole low-pass with time constant `tau` (75 us in the
Americas, 50 us in Europe), matching the transmitter's pre-emphasis:

```
deemph[n] = (1-b)*a[n] + b*deemph[n-1],   b = exp(-1/(fs*tau))
```

### 3.8 Audio chain

`AudioProcessor` maps demodulated audio at the channel rate to 48 kHz:

1. **DC block** — one-pole high-pass at `dcBlockCutoffHz` (20 Hz).
2. **Audio low-pass + decimation** — Blackman FIR at `lowPassCutoffHz` (15 kHz FM,
   5 kHz AM), decimating by `min(inputRate/outputRate, inputRate/(2*cutoff))` so the
   intermediate rate stays above twice the audio bandwidth.
3. **Rate conversion** — `LinearResampler` interpolates from the intermediate rate to
   the exact device rate. Linear interpolation is adequate because the signal is
   already band-limited well below the intermediate Nyquist.
4. **Gain and limit** — output gain applied, then optional hard clamp to `[-1, 1]` so
   a strong signal cannot wrap around in 16-bit PCM or PortAudio.

### 3.9 Spectrum analysis

Pipeline: **window -> FFT -> power -> optional averaging -> dB -> optional shift**.

* Hann window `w[i] = 0.5*(1 - cos(2*pi*i/(N-1)))`.
* Power normalized by the window coherent gain:
  `p[k] = |X[k]|^2 / (sum_i w[i])^2`,
  so a complex sinusoid of linear amplitude `A` reads `p = A^2`, i.e. a full-scale
  (`A = 1`) tone reads **0 dB**.
* dB conversion: `P_dB[k] = 10*log10(max(p[k], 1e-30))`.
* Exponential averaging: `P_avg[k] = alpha*P[k] + (1-alpha)*P_avg[k]`, `alpha in (0,1]`;
  `alpha = 0` disables averaging.
* Bin mapping (`fs` = sample rate, `N` = FFT size, `BW = fs/N`):
  * centered (plot order): bin `i` -> `f = (i - N/2)*BW`, DC at `i = N/2`;
  * natural FFT order: bin `k` -> `f = k*BW` for `k <= N/2`, `(k-N)*BW` otherwise.

**Units discipline:** all displayed powers are *relative* (dB relative to ADC full
scale of the captured stream). They are not calibrated: an RTL-SDR's ADC scale and
tuner gain are unknown, so absolute dBm cannot be claimed and the CLI labels the
quantity `dB`, not dBm.

## 4. External dependencies and why

| Library | Used for | Why this one |
|---|---|---|
| FFTW3 (`fftw3f`) | spectral analysis only | Mature, fast, plan-based FFT; single precision matches the sample type. |
| librtlsdr | USB IQ capture | The standard open RTL-SDR API; tiny, stable C interface. |
| PortAudio | audio playback | Cross-platform low-latency blocking audio; keeps the backend swappable. |
| GoogleTest | unit tests | De-facto standard; integrates with CTest via `gtest_discover_tests`. |

Everything else (FIR design, filtering, decimation, demodulation, resampling, WAV
writing, queues) is implemented in this repository on purpose: the DSP is the
substance of the project.

## 5. Hardware and signal assumptions

* **Hardware:** RTL-SDR-compatible dongle (R820T/R820T2 tuner, RTL2832U), USB 2.0.
  Tuning range ~24 MHz - 1.7 GHz; usable sample rates 0.25 - 3.2 MS/s
  (2.048 MS/s default). Drivers via `librtlsdr` (Linux: `rtl-sdr` package).
* **Broadcast bands:** FM 88 - 108 MHz, 200 kHz channel spacing, +/-75 kHz peak
  deviation, 50/75 us pre-emphasis (50 us in Europe). AM broadcast 531 - 1602 kHz,
  9 kHz spacing (10 kHz in the Americas), audio bandwidth <= 5 kHz.
* **Audio:** 48 kHz mono float internally, 16-bit mono WAV on disk.
* **Platform:** Linux first (Arch/Debian-family); Windows possible later since all
  platform-specific code is confined to `sources/`, `audio/`, `app/`.
* **Quality of reception:** no attempt at calibrated power measurement, RDS, stereo
  decoding, or weak-signal (SSB/CW) modes.

## 6. Technical limitations & risky design decisions

1. **USB sample loss.** RTL-SDR over USB 2.0 drops samples under CPU/IO pressure.
   The driver cannot report gaps; `RTLSDRSource` counts samples discarded because its
   ring buffer overflowed and the CLI reports them, but the DSP must tolerate
   discontinuities (FM clicks, AM thumps).
2. **Displayed power is relative.** Without a calibration source the spectrum can
   only show dB relative to full scale. Presenting it as dBm would be dishonest.
3. **FIR cost at RF rates.** The multi-stage decimator keeps every stage's transition
   band wide; a single narrow channel filter at 2.048 MS/s would dominate CPU time.
4. **DC offset / IQ imbalance** of the RTL2832U shows as a spike at the tuned
   frequency. The DC blocker in the demodulator removes the static part; no adaptive
   IQ-imbalance correction is implemented.
5. **Thread model.** `RTLSDRSource` runs the driver callback on its own thread and
   hands samples to the receive loop through a mutex-protected ring buffer. DSP,
   audio and the CLI run in one thread. This is deliberate: the pipeline is validated
   single-threaded, and concurrency bugs would otherwise be indistinguishable from
   DSP bugs.
6. **Linear-interpolation resampling** is not a polyphase filter; it is acceptable
   only because the audio low-pass already band-limits the signal well below the
   intermediate Nyquist. For very high-quality audio a half-band polyphase stage
   would be the next step.
7. **No GUI.** The receiver is a CLI application; the spectrum is rendered as a
   live ASCII bar. A Dear ImGui front end is not planned.

## 7. Validation

| Phase | Content | Validation |
|---|---|---|
| 1 Foundation | CMake, IQ types, synthetic source, spectrum analyzer | 21 tests: IQ generation, AM/FM parameters, bin mapping, magnitude scaling, averaging, error paths |
| 2 DSP | FIR + multi-stage decimation, mixer, AM/FM demodulators, audio chain | 22 tests: FIR unity DC gain/symmetry/stopband, block-size independence, decimation rate and tone preservation, mixer translation, envelope accuracy, FM deviation linearity, de-emphasis response, resampler frequency/amplitude, end-to-end tone recovery for AM and FM under noise |
| 3 Audio | WAV recording, PortAudio output | 5 tests: WAV header, sample round-trip, clipping, stereo, I/O errors |
| 4 Hardware | librtlsdr source | compiles against the librtlsdr API in stub builds; live reception requires hardware (`--source rtl --list`) |
| 5 CLI | tuning, spectrum, recording, playback | 4 CTest smoke tests (FM + spectrum, AM, `--help`, `--version`); manual demo via `scripts/demo.sh` |

`ctest` currently runs **53 tests**, all passing.

## 8. Build & test (Linux)

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

The configure output reports whether PortAudio (`playback enabled`) and librtlsdr
(`RTL-SDR hardware source enabled`) were found. Both are optional; the synthetic
source and WAV recording always work.
