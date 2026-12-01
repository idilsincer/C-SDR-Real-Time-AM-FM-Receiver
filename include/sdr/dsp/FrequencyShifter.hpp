#pragma once

#include <span>

#include "sdr/core/Types.hpp"

namespace sdr {

/// Complex mixer that translates a baseband stream by a fixed frequency.
///
/// A component at +offsetHz in the input appears at 0 Hz in the output, i.e.
/// the stream is multiplied by exp(-j*2*pi*offsetHz*n/fs). The oscillator
/// phase is continuous across process() calls and wrapped to [-pi, pi) so
/// arbitrarily long runs keep full precision.
class FrequencyShifter {
public:
    FrequencyShifter(SampleRateHz sampleRateHz, FrequencyHz offsetHz);

    /// Multiply `input` by the complex exponential, writing input.size()
    /// samples to `out`.
    void process(IqView input, std::span<ComplexSample> out) noexcept;

    void reset() noexcept;

    [[nodiscard]] FrequencyHz offsetHz() const noexcept;
    [[nodiscard]] SampleRateHz sampleRateHz() const noexcept;

private:
    SampleRateHz sampleRateHz_;
    FrequencyHz offsetHz_;
    double phaseStep_ = 0.0;
    double phase_ = 0.0;
};

}  // namespace sdr
