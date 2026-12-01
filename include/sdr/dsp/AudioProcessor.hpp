#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "sdr/core/Types.hpp"
#include "sdr/dsp/Decimator.hpp"

namespace sdr {

/// Streaming linear-interpolation rate converter for real (audio) signals.
///
/// The input is expected to be band-limited below the smaller of the two
/// Nyquist frequencies (the audio processor applies that filter). The output
/// stream is continuous across calls.
class LinearResampler {
public:
    LinearResampler(SampleRateHz inputRateHz, SampleRateHz outputRateHz);

    /// Resample `input`, appending output samples to `out`.
    void process(AudioView input, std::vector<AudioSample>& out);

    void reset() noexcept;

    [[nodiscard]] SampleRateHz inputRateHz() const noexcept;
    [[nodiscard]] SampleRateHz outputRateHz() const noexcept;
    [[nodiscard]] double ratio() const noexcept;

private:
    double step_ = 1.0;  // input samples consumed per output sample
    SampleRateHz inputRateHz_ = 0.0;
    SampleRateHz outputRateHz_ = 0.0;
    std::vector<float> buffer_;
    double position_ = 0.0;
};

/// Audio conditioning chain: DC blocking -> anti-alias low-pass ->
/// integer decimation -> arbitrary-rate conversion.
///
/// The chain maps demodulated audio at the channel rate (e.g. 204.8 kS/s)
/// to the audio device rate (48 kS/s) while enforcing the audio bandwidth.
class AudioProcessor {
public:
    struct Config {
        SampleRateHz inputRateHz = 0.0;
        SampleRateHz outputRateHz = 48000.0;
        /// Audio low-pass cutoff (Hz), e.g. 15 kHz for FM, 5 kHz for AM.
        double lowPassCutoffHz = 15.0e3;
        /// DC blocker corner frequency (Hz).
        double dcBlockCutoffHz = 20.0;
        /// Linear output gain applied after filtering.
        double outputGain = 1.0;
        /// Hard-limit the output to [-1, 1] (prevents WAV/PortAudio clipping
        /// wrap-around on strong signals).
        bool limitOutput = true;
    };

    explicit AudioProcessor(Config config);

    /// Process a block at config().inputRateHz, appending to `out` at
    /// config().outputRateHz.
    void process(AudioView input, std::vector<AudioSample>& out);

    void reset() noexcept;

    [[nodiscard]] const Config& config() const noexcept;
    [[nodiscard]] std::size_t decimationFactor() const noexcept;
    [[nodiscard]] SampleRateHz intermediateRateHz() const noexcept;

private:
    Config config_;
    float dcState_ = 0.0f;
    double dcCoefficient_ = 0.0;
    bool dcStateValid_ = false;
    std::size_t decimationFactor_ = 1;
    RealDecimator decimator_;
    LinearResampler resampler_;
};

}  // namespace sdr
