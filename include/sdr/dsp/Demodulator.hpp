#pragma once

#include <vector>

#include "sdr/core/Types.hpp"

namespace sdr {

/// Supported analog modulation modes.
enum class DemodMode {
    /// Envelope detection of DSB-LC (standard broadcast AM).
    AM,
    /// Phase-difference discriminator for angle modulation.
    FM,
};

/// Streaming AM envelope detector.
///
/// The magnitude |x[n]| is the recovered envelope. A one-pole DC blocker
/// removes the carrier term, leaving the audio modulation. The output is the
/// demodulated audio at the *input* sample rate.
class AmDemodulator {
public:
    /// `dcBlockCutoffHz` is the corner of the DC blocker (typically 20 Hz).
    AmDemodulator(SampleRateHz inputRateHz, double dcBlockCutoffHz = 20.0);

    /// Demodulate a block of IQ samples and append audio to `out`.
    void process(IqView input, std::vector<AudioSample>& out);

    void reset() noexcept;

    [[nodiscard]] SampleRateHz inputRateHz() const noexcept;

private:
    SampleRateHz inputRateHz_;
    double dcCoefficient_ = 0.0;
    float dcState_ = 0.0f;
    bool dcStateValid_ = false;
};

/// Streaming FM phase-difference discriminator with optional de-emphasis.
///
/// The instantaneous frequency is computed from the phase advance between
/// consecutive samples and normalized by the configured peak deviation, so a
/// signal at full deviation produces audio in [-1, 1]. The output is at the
/// *input* sample rate.
class FmDemodulator {
public:
    struct Config {
        SampleRateHz inputRateHz = 0.0;
        /// Peak frequency deviation used for normalization (Hz).
        double peakDeviationHz = 75.0e3;
        /// Apply the standard FM de-emphasis high-frequency roll-off.
        bool deemphasis = true;
        /// De-emphasis time constant: 75 us (Americas) or 50 us (Europe).
        double deemphasisTauSeconds = 75.0e-6;
    };

    explicit FmDemodulator(Config config);

    void process(IqView input, std::vector<AudioSample>& out);

    void reset() noexcept;

    [[nodiscard]] const Config& config() const noexcept;

private:
    Config config_;
    ComplexSample previous_{1.0f, 0.0f};
    bool havePrevious_ = false;
    float deemphState_ = 0.0f;
    double deemphCoefficient_ = 0.0;
};

}  // namespace sdr
