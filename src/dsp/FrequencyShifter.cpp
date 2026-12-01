#include "sdr/dsp/FrequencyShifter.hpp"

#include <cmath>
#include <stdexcept>
#include <string>

namespace sdr {

FrequencyShifter::FrequencyShifter(SampleRateHz sampleRateHz, FrequencyHz offsetHz)
    : sampleRateHz_(sampleRateHz), offsetHz_(offsetHz) {
    if (sampleRateHz_ <= 0.0) {
        throw std::invalid_argument("FrequencyShifter: sampleRateHz must be > 0");
    }
    if (std::abs(offsetHz_) >= sampleRateHz_ / 2.0) {
        throw std::invalid_argument(
            "FrequencyShifter: |offsetHz| must be < fs/2, got " +
            std::to_string(offsetHz_) + " Hz at fs = " + std::to_string(sampleRateHz_) + " Hz");
    }
    // Translate +offset to 0 Hz: multiply by exp(-j*2*pi*offset*n/fs).
    phaseStep_ = -kTwoPi * offsetHz_ / sampleRateHz_;
}

void FrequencyShifter::process(IqView input, std::span<ComplexSample> out) noexcept {
    const float stepReal = static_cast<float>(std::cos(phaseStep_));
    const float stepImag = static_cast<float>(std::sin(phaseStep_));

    // Recurrence z <- z * exp(j*step) via rotation; renormalize every 256
    // samples to stop floating-point drift from accumulating.
    float real = static_cast<float>(std::cos(phase_));
    float imag = static_cast<float>(std::sin(phase_));
    const float phase0 = static_cast<float>(phase_);

    for (std::size_t i = 0; i < input.size(); ++i) {
        const ComplexSample oscillator{real, imag};
        out[i] = input[i] * oscillator;

        if ((i & 0xFFu) == 0xFFu) {
            const double phase = phase0 + phaseStep_ * static_cast<double>(i + 1);
            real = static_cast<float>(std::cos(phase));
            imag = static_cast<float>(std::sin(phase));
        } else {
            const float nextReal = real * stepReal - imag * stepImag;
            const float nextImag = real * stepImag + imag * stepReal;
            real = nextReal;
            imag = nextImag;
        }
    }

    phase_ = std::remainder(phase_ + phaseStep_ * static_cast<double>(input.size()), kTwoPi);
}

void FrequencyShifter::reset() noexcept {
    phase_ = 0.0;
}

FrequencyHz FrequencyShifter::offsetHz() const noexcept {
    return offsetHz_;
}

SampleRateHz FrequencyShifter::sampleRateHz() const noexcept {
    return sampleRateHz_;
}

}  // namespace sdr
