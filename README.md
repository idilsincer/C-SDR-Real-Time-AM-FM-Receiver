# Real-Time AM/FM Software-Defined Radio Receiver

A modular, real-time AM/FM broadcast receiver written in **C++20**. It runs against a
real **RTL-SDR** USB dongle or a fully synthetic RF source, so the whole receiver can be
built, tested and demonstrated without any hardware.

```
SDRSource (RTL-SDR or synthetic) -> IQ blocks -> DSP pipeline -> audio (WAV / PortAudio)
                                                    |
                                                    +-> FFT spectrum (live ASCII)
```

## Features

- **Sources**
  - Deterministic synthetic RF: AM (DSB-LC), FM (configurable deviation),
    unmodulated carrier, AWGN, carrier offset, amplitude, reproducible seed.
  - `RTLSDRSource`: librtlsdr acquisition, asynchronous CU8 -> complex-float
    conversion, ring buffer, dropped-sample accounting, clean shutdown.
- **DSP chain**
  - complex mixer (carrier translation with phase-continuous NCO),
  - Blackman-windowed-sinc FIR design and streaming FIR filtering,
  - anti-aliasing FIR + integer decimation,
  - AM envelope detector with DC blocker,
  - FM phase-difference discriminator with 50/75 us de-emphasis,
  - audio DC blocking, anti-alias filtering, decimation and exact rate
    conversion to 48 kHz.
- **Spectrum**: Hann-windowed FFT (FFTW3, single precision), exponential averaging,
  centered bin mapping, dB relative to full scale (never presented as dBm).
- **Output**: 16-bit WAV recording (always available) and PortAudio playback
  (optional at build time).
- **CLI receiver** with tuning, mode selection, live ASCII spectrum, status
  line (peak frequency/power, audio level), duration or `Ctrl-C` stop.
- **53 tests** (GoogleTest + CTest): signal generation, FFT bin mapping and
  scaling, FIR design/response, decimation, mixer, demodulator accuracy,
  de-emphasis response, rate conversion, end-to-end tone recovery, WAV
  format, error handling, plus receiver smoke tests.

## Repository layout

```
include/sdr/core/     Sample types, source configuration
include/sdr/dsp/      Spectrum, FIR, mixer, decimator, demodulators, audio chain
include/sdr/sources/  ISdrSource, synthetic source, RTL-SDR source
include/sdr/audio/    WAV writer, PortAudio output
src/                  Implementations
src/app/main.cpp      Command-line receiver
tests/                GoogleTest unit + integration tests
scripts/demo.sh       Hardware-free demo (synthesize -> receive -> WAV)
docs/                 Architecture, DSP theory and design decisions
```

## Requirements

| Dependency | Purpose | Status |
|---|---|---|
| C++20 compiler (GCC 10+/Clang 12+) | language | required |
| CMake >= 3.16 | build system | required |
| FFTW3 (single precision, `fftw3f`) | spectral analysis | required |
| PortAudio | real-time audio playback | optional (WAV always works) |
| librtlsdr | RTL-SDR hardware access | optional (`--source synthetic` otherwise) |
| GoogleTest | tests (`-DSDR_BUILD_TESTS=OFF` disables) | optional |

### Installing dependencies

Arch Linux:

```sh
sudo pacman -S --needed cmake fftw googletest portaudio rtl-sdr
```

Debian / Ubuntu:

```sh
sudo apt install cmake libfftw3-dev libgtest-dev portaudio19-dev librtlsdr-dev
```

## Building and testing

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

The configure step reports which optional backends were found. Optional flags:
`-DSDR_BUILD_TESTS=OFF`, `-DSDR_USE_PORTAUDIO=OFF`, `-DSDR_USE_RTLSDR=OFF`.

## Using the receiver

Hardware-free demo (synthesized FM and AM, recorded to WAV):

```sh
./scripts/demo.sh
```

Synthetic FM, live spectrum, record to `fm.wav`:

```sh
./build/sdr-receiver --source synthetic --mode fm --duration 5 --wav fm.wav --spectrum
```

Synthetic AM:

```sh
./build/sdr-receiver --source synthetic --mode am --duration 5 --wav am.wav
```

Real RTL-SDR (broadcast FM at 100.1 MHz, speakers + spectrum):

```sh
./build/sdr-receiver --list
./build/sdr-receiver --source rtl --freq 100.1 --mode fm --play --spectrum
```

AM broadcast at 999 kHz:

```sh
./build/sdr-receiver --source rtl --freq 0.999 --mode am --play
```

Run `./build/sdr-receiver --help` for all options (gain, bandwidth, deviation,
noise level, FFT size, device index, ...).

## Architecture

See [docs/architecture.md](docs/architecture.md) for module design, the rate plan,
DSP mathematics, hardware assumptions and known limitations.

## License

MIT — see [LICENSE](LICENSE).
