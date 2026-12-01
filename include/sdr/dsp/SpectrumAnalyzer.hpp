#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "sdr/core/Types.hpp"

namespace sdr {

/// Configuration of the FFT-based spectrum analyzer.
struct SpectrumConfig {
    /// FFT length N in samples. Any N >= 8 is accepted; powers of two are
    /// fastest with FFTW.
    std::size_t fftSize = 2048;

    /// Sample rate of the IQ stream being analyzed (Hz).
    SampleRateHz sampleRateHz = 2.048e6;

    /// Exponential averaging factor in (0, 1]:
    ///   P_avg[k] = alpha*P[k] + (1-alpha)*P_avg[k].
    /// 0.0 (default) disables averaging: every frame stands alone.
    double averagingAlpha = 0.0;

    /// true  -> output in "centered" order, bin i maps to (i - N/2)*fs/N,
    ///          so DC is in the middle of the array (what a GUI plots).
    /// false -> natural FFT order, bin k maps to k*fs/N for k <= N/2 and
    ///          (k-N)*fs/N above.
    bool centered = true;
};

/// Hann-windowed power spectrum estimator for complex IQ data.
///
/// Units: the output is power in dB *relative to full scale* for a complex
/// sinusoid (a linear amplitude of 1.0 reads 0 dB). These are relative
/// measurements of the captured signal; they are NOT calibrated power in
/// dBm and must never be presented as such.
///
/// The pipeline is: window -> FFT -> |X[k]|^2 / (sum w)^2 -> optional
/// exponential averaging -> 10*log10 -> optional fftshift.
///
/// Not thread-safe. Ownership of the FFTW plan and work buffers is RAII.
class SpectrumAnalyzer {
public:
    explicit SpectrumAnalyzer(SpectrumConfig config);
    ~SpectrumAnalyzer();

    SpectrumAnalyzer(const SpectrumAnalyzer&) = delete;
    SpectrumAnalyzer& operator=(const SpectrumAnalyzer&) = delete;
    SpectrumAnalyzer(SpectrumAnalyzer&&) = delete;
    SpectrumAnalyzer& operator=(SpectrumAnalyzer&&) = delete;

    /// Analyze the first config().fftSize samples of `input`.
    /// Throws std::invalid_argument if input is smaller than the FFT size.
    void process(IqView input);

    [[nodiscard]] std::size_t binCount() const noexcept;

    /// Power spectrum of the last processed frame, in dB relative to full
    /// scale, in the order selected by SpectrumConfig::centered.
    [[nodiscard]] std::span<const float> powerDb() const noexcept;

    /// Frequency (Hz) of the given output bin. `bin` must be < binCount().
    [[nodiscard]] double binFrequencyHz(std::size_t bin) const;

    /// Bin of the strongest spectral line of the last frame.
    [[nodiscard]] std::size_t peakBin() const;

    [[nodiscard]] double peakFrequencyHz() const;
    [[nodiscard]] double peakPowerDb() const;

    [[nodiscard]] const SpectrumConfig& config() const noexcept;

private:
    void rebuild();

    SpectrumConfig config_{};
    std::vector<float> window_;
    double windowSum_ = 0.0;

    // FFTW work buffers (allocated with fftwf_malloc to guarantee alignment).
    float* fftIn_ = nullptr;   // N * 2 floats, re/im interleaved
    float* fftOut_ = nullptr;  // N * 2 floats
    void* plan_ = nullptr;     // fftwf_plan (opaque here to keep the header
                               // free of the fftw3.h dependency)

    std::vector<float> linearPower_;  // natural FFT order, before dB/shift
    std::vector<float> averagedPower_;
    std::vector<float> powerDb_;
    bool averagingEnabled_ = false;
    bool haveFrame_ = false;
};

}  // namespace sdr