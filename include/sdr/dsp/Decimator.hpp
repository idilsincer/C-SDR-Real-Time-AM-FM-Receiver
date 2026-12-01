#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "sdr/core/Types.hpp"
#include "sdr/dsp/FirFilter.hpp"

namespace sdr {

/// Anti-aliasing FIR filter followed by integer downsampling (complex).
///
/// The filter runs at the input rate and every factor-th filtered sample is
/// kept. The decimation phase is continuous across calls, so block boundaries
/// do not change the output stream.
class ComplexDecimator {
public:
    ComplexDecimator(std::vector<float> taps, std::size_t factor);

    /// Filter and decimate `input`, appending the surviving samples to `out`.
    void process(IqView input, std::vector<ComplexSample>& out);

    void reset() noexcept;

    [[nodiscard]] std::size_t factor() const noexcept;
    [[nodiscard]] std::size_t tapCount() const noexcept;
    [[nodiscard]] std::size_t groupDelay() const noexcept;

private:
    ComplexSample computeOutput() const noexcept;

    std::vector<float> taps_;
    std::vector<ComplexSample> history_;
    std::size_t writeIndex_ = 0;
    std::size_t factor_;
    std::size_t phase_ = 0;
};

/// Anti-aliasing FIR filter followed by integer downsampling (real audio).
class RealDecimator {
public:
    RealDecimator(std::vector<float> taps, std::size_t factor);

    void process(AudioView input, std::vector<AudioSample>& out);

    void reset() noexcept;

    [[nodiscard]] std::size_t factor() const noexcept;
    [[nodiscard]] std::size_t tapCount() const noexcept;
    [[nodiscard]] std::size_t groupDelay() const noexcept;

private:
    float computeOutput() const noexcept;

    std::vector<float> taps_;
    std::vector<float> history_;
    std::size_t writeIndex_ = 0;
    std::size_t factor_;
    std::size_t phase_ = 0;
};

}  // namespace sdr
