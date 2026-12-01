#include "sdr/dsp/FirFilter.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

namespace sdr {
namespace {

void validateTaps(const std::vector<float>& taps) {
    if (taps.empty()) {
        throw std::invalid_argument("FirFilter: tap list must not be empty");
    }
}

double sinc(double x) {
    if (std::abs(x) < 1e-12) {
        return 1.0;
    }
    const double pix = kPi * x;
    return std::sin(pix) / pix;
}

}  // namespace

std::vector<float> designLowPassFir(const FirDesignSpec& spec) {
    if (spec.sampleRateHz <= 0.0) {
        throw std::invalid_argument("designLowPassFir: sampleRateHz must be > 0");
    }
    if (spec.cutoffHz <= 0.0 || spec.cutoffHz >= spec.sampleRateHz / 2.0) {
        throw std::invalid_argument(
            "designLowPassFir: cutoffHz must lie in (0, fs/2), got " +
            std::to_string(spec.cutoffHz));
    }
    if (spec.numTaps < 3 || spec.numTaps % 2 == 0) {
        throw std::invalid_argument("designLowPassFir: numTaps must be an odd number >= 3");
    }

    const std::size_t n = spec.numTaps;
    const double m = static_cast<double>(n - 1) / 2.0;
    const double normalizedCutoff = spec.cutoffHz / spec.sampleRateHz;

    std::vector<float> taps(n);
    double sum = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        const double x = static_cast<double>(i) - m;
        const double ideal = 2.0 * normalizedCutoff * sinc(2.0 * normalizedCutoff * x);

        // Blackman window: ~58 dB stopband attenuation, smooth transition.
        const double w =
            0.42 - 0.5 * std::cos(kTwoPi * static_cast<double>(i) / static_cast<double>(n - 1)) +
            0.08 * std::cos(2.0 * kTwoPi * static_cast<double>(i) / static_cast<double>(n - 1));

        taps[i] = static_cast<float>(ideal * w);
        sum += ideal * w;
    }

    // Unity DC gain: sum(h) = 1.
    const double scale = 1.0 / sum;
    for (float& tap : taps) {
        tap = static_cast<float>(static_cast<double>(tap) * scale);
    }
    return taps;
}

ComplexFirFilter::ComplexFirFilter(std::vector<float> taps) : taps_(std::move(taps)) {
    validateTaps(taps_);
    history_.assign(taps_.size(), ComplexSample{0.0f, 0.0f});
}

ComplexSample ComplexFirFilter::process(ComplexSample input) noexcept {
    const std::size_t n = taps_.size();
    history_[writeIndex_] = input;

    ComplexSample output{0.0f, 0.0f};
    std::size_t index = writeIndex_;
    for (std::size_t j = 0; j < n; ++j) {
        output += taps_[j] * history_[index];
        index = (index + n - 1) % n;
    }

    writeIndex_ = (writeIndex_ + 1) % n;
    return output;
}

void ComplexFirFilter::process(IqView input, std::span<ComplexSample> out) noexcept {
    for (std::size_t i = 0; i < input.size(); ++i) {
        out[i] = process(input[i]);
    }
}

void ComplexFirFilter::reset() noexcept {
    std::fill(history_.begin(), history_.end(), ComplexSample{0.0f, 0.0f});
    writeIndex_ = 0;
}

std::size_t ComplexFirFilter::tapCount() const noexcept {
    return taps_.size();
}

const std::vector<float>& ComplexFirFilter::taps() const noexcept {
    return taps_;
}

std::size_t ComplexFirFilter::groupDelay() const noexcept {
    return (taps_.size() - 1) / 2;
}

RealFirFilter::RealFirFilter(std::vector<float> taps) : taps_(std::move(taps)) {
    validateTaps(taps_);
    history_.assign(taps_.size(), 0.0f);
}

AudioSample RealFirFilter::process(AudioSample input) noexcept {
    const std::size_t n = taps_.size();
    history_[writeIndex_] = input;

    float output = 0.0f;
    std::size_t index = writeIndex_;
    for (std::size_t j = 0; j < n; ++j) {
        output += taps_[j] * history_[index];
        index = (index + n - 1) % n;
    }

    writeIndex_ = (writeIndex_ + 1) % n;
    return output;
}

void RealFirFilter::process(AudioView input, std::span<AudioSample> out) noexcept {
    for (std::size_t i = 0; i < input.size(); ++i) {
        out[i] = process(input[i]);
    }
}

void RealFirFilter::reset() noexcept {
    std::fill(history_.begin(), history_.end(), 0.0f);
    writeIndex_ = 0;
}

std::size_t RealFirFilter::tapCount() const noexcept {
    return taps_.size();
}

const std::vector<float>& RealFirFilter::taps() const noexcept {
    return taps_;
}

std::size_t RealFirFilter::groupDelay() const noexcept {
    return (taps_.size() - 1) / 2;
}

}  // namespace sdr
