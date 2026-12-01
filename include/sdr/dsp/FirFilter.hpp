#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "sdr/core/Types.hpp"

namespace sdr {

/// Specification of a linear-phase windowed-sinc low-pass FIR filter.
struct FirDesignSpec {
    /// -6 dB cutoff frequency (Hz). Must lie strictly inside (0, fs/2).
    double cutoffHz = 0.0;
    /// Sample rate of the signal the filter will run at (Hz).
    SampleRateHz sampleRateHz = 0.0;
    /// Number of taps. Must be odd so the group delay is an integer number
    /// of samples and the filter is exactly linear phase.
    std::size_t numTaps = 63;
};

/// Design a Blackman-windowed sinc low-pass filter with unity DC gain.
///
/// The returned taps are symmetric and normalized so that the sum is 1.
/// Throws std::invalid_argument on an invalid specification.
[[nodiscard]] std::vector<float> designLowPassFir(const FirDesignSpec& spec);

/// Streaming FIR filter for complex baseband (IQ) samples.
///
/// The filter keeps state between calls, so an input stream may be split at
/// arbitrary block boundaries without changing the result. Group delay is
/// (numTaps - 1) / 2 samples.
class ComplexFirFilter {
public:
    explicit ComplexFirFilter(std::vector<float> taps);

    /// Process one sample and return the filtered sample.
    ComplexSample process(ComplexSample input) noexcept;

    /// Filter a block of arbitrary length. `out` must be at least as large as
    /// `input`; the first input.size() entries are written.
    void process(IqView input, std::span<ComplexSample> out) noexcept;

    void reset() noexcept;

    [[nodiscard]] std::size_t tapCount() const noexcept;
    [[nodiscard]] const std::vector<float>& taps() const noexcept;
    [[nodiscard]] std::size_t groupDelay() const noexcept;

private:
    std::vector<float> taps_;
    std::vector<ComplexSample> history_;
    std::size_t writeIndex_ = 0;
};

/// Streaming FIR filter for real-valued (audio) samples.
class RealFirFilter {
public:
    explicit RealFirFilter(std::vector<float> taps);

    AudioSample process(AudioSample input) noexcept;
    void process(AudioView input, std::span<AudioSample> out) noexcept;

    void reset() noexcept;

    [[nodiscard]] std::size_t tapCount() const noexcept;
    [[nodiscard]] const std::vector<float>& taps() const noexcept;
    [[nodiscard]] std::size_t groupDelay() const noexcept;

private:
    std::vector<float> taps_;
    std::vector<float> history_;
    std::size_t writeIndex_ = 0;
};

}  // namespace sdr
