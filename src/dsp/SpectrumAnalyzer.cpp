#include "sdr/dsp/SpectrumAnalyzer.hpp"

#include <fftw3.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

namespace sdr {

namespace {

float* allocateFftBuffer(std::size_t count) {
    auto* buffer = static_cast<float*>(fftwf_malloc(count * sizeof(float)));
    if (buffer == nullptr) {
        throw std::runtime_error("SpectrumAnalyzer: fftwf_malloc failed for " +
                                 std::to_string(count) + " floats");
    }
    return buffer;
}

}  // namespace

SpectrumAnalyzer::SpectrumAnalyzer(SpectrumConfig config) : config_(config) {
    if (config_.fftSize < 8) {
        throw std::invalid_argument("SpectrumAnalyzer: fftSize must be >= 8, got " +
                                    std::to_string(config_.fftSize));
    }
    if (config_.sampleRateHz <= 0.0) {
        throw std::invalid_argument("SpectrumAnalyzer: sampleRateHz must be > 0, got " +
                                    std::to_string(config_.sampleRateHz));
    }
    if (config_.averagingAlpha < 0.0 || config_.averagingAlpha > 1.0) {
        throw std::invalid_argument("SpectrumAnalyzer: averagingAlpha must be in [0, 1], got " +
                                    std::to_string(config_.averagingAlpha));
    }

    averagingEnabled_ = config_.averagingAlpha > 0.0;
    rebuild();
}

SpectrumAnalyzer::~SpectrumAnalyzer() {
    if (plan_ != nullptr) {
        fftwf_destroy_plan(static_cast<fftwf_plan>(plan_));
    }
    fftwf_free(fftIn_);
    fftwf_free(fftOut_);
}

void SpectrumAnalyzer::rebuild() {
    const std::size_t n = config_.fftSize;

    window_.resize(n);
    windowSum_ = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        // Hann window: w[i] = 0.5*(1 - cos(2*pi*i/(N-1))).
        const double w = 0.5 * (1.0 - std::cos(kTwoPi * static_cast<double>(i) /
                                              static_cast<double>(n - 1)));
        window_[i] = static_cast<float>(w);
        windowSum_ += w;
    }

    fftIn_ = allocateFftBuffer(2 * n);
    fftOut_ = allocateFftBuffer(2 * n);

    // FFTW plan creation is destructive to the input buffer; create the plan
    // before any data is processed.
    plan_ = fftwf_plan_dft_1d(static_cast<int>(n),
                              reinterpret_cast<fftwf_complex*>(fftIn_),
                              reinterpret_cast<fftwf_complex*>(fftOut_),
                              FFTW_FORWARD, FFTW_ESTIMATE);
    if (plan_ == nullptr) {
        throw std::runtime_error("SpectrumAnalyzer: fftwf_plan_dft_1d failed");
    }

    linearPower_.assign(n, 0.0f);
    averagedPower_.assign(n, 0.0f);
    powerDb_.assign(n, -300.0f);
    haveFrame_ = false;
}

void SpectrumAnalyzer::process(IqView input) {
    const std::size_t n = config_.fftSize;
    if (input.size() < n) {
        throw std::invalid_argument("SpectrumAnalyzer: need at least " + std::to_string(n) +
                                    " samples per frame, got " + std::to_string(input.size()));
    }

    // Windowed time-domain block, re/im interleaved for FFTW.
    for (std::size_t i = 0; i < n; ++i) {
        const float w = window_[i];
        fftIn_[2 * i] = input[i].real() * w;
        fftIn_[2 * i + 1] = input[i].imag() * w;
    }

    fftwf_execute(static_cast<fftwf_plan>(plan_));

    // Normalize by the window coherent gain (sum w) so that a complex
    // sinusoid of linear amplitude A reads power A^2:
    //   p[k] = |X[k]|^2 / (sum w)^2.
    const double norm = 1.0 / (windowSum_ * windowSum_);
    for (std::size_t k = 0; k < n; ++k) {
        const double re = fftOut_[2 * k];
        const double im = fftOut_[2 * k + 1];
        linearPower_[k] = static_cast<float>((re * re + im * im) * norm);
    }

    const double alpha = config_.averagingAlpha;
    if (averagingEnabled_) {
        for (std::size_t k = 0; k < n; ++k) {
            if (!haveFrame_) {
                averagedPower_[k] = linearPower_[k];
            } else {
                averagedPower_[k] = static_cast<float>(
                    alpha * linearPower_[k] + (1.0 - alpha) * averagedPower_[k]);
            }
        }
        haveFrame_ = true;
    }

    const std::vector<float>& source = averagingEnabled_ ? averagedPower_ : linearPower_;

    // Convert to dB relative to full scale and optionally fftshift.
    const std::size_t half = n / 2;
    for (std::size_t i = 0; i < n; ++i) {
        const std::size_t k = config_.centered ? ((i + half) % n) : i;
        const double p = std::max(static_cast<double>(source[k]), 1.0e-30);
        powerDb_[i] = static_cast<float>(10.0 * std::log10(p));
    }
}

std::size_t SpectrumAnalyzer::binCount() const noexcept {
    return config_.fftSize;
}

std::span<const float> SpectrumAnalyzer::powerDb() const noexcept {
    return powerDb_;
}

double SpectrumAnalyzer::binFrequencyHz(std::size_t bin) const {
    if (bin >= config_.fftSize) {
        throw std::out_of_range("SpectrumAnalyzer: bin " + std::to_string(bin) +
                                " out of range (fftSize=" + std::to_string(config_.fftSize) + ")");
    }
    const double binWidthHz = config_.sampleRateHz / static_cast<double>(config_.fftSize);
    const auto n = static_cast<double>(config_.fftSize);
    if (config_.centered) {
        return (static_cast<double>(bin) - n / 2.0) * binWidthHz;
    }
    return (static_cast<double>(bin) <= n / 2.0)
               ? static_cast<double>(bin) * binWidthHz
               : (static_cast<double>(bin) - n) * binWidthHz;
}

std::size_t SpectrumAnalyzer::peakBin() const {
    if (powerDb_.empty()) {
        throw std::logic_error("SpectrumAnalyzer: peakBin() before process()");
    }
    return static_cast<std::size_t>(
        std::distance(powerDb_.begin(), std::max_element(powerDb_.begin(), powerDb_.end())));
}

double SpectrumAnalyzer::peakFrequencyHz() const {
    return binFrequencyHz(peakBin());
}

double SpectrumAnalyzer::peakPowerDb() const {
    return powerDb_[peakBin()];
}

const SpectrumConfig& SpectrumAnalyzer::config() const noexcept {
    return config_;
}

}  // namespace sdr