#include "sdr/dsp/Decimator.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace sdr {

ComplexDecimator::ComplexDecimator(std::vector<float> taps, std::size_t factor)
    : taps_(std::move(taps)), factor_(factor) {
    if (taps_.empty()) {
        throw std::invalid_argument("ComplexDecimator: tap list must not be empty");
    }
    if (factor_ == 0) {
        throw std::invalid_argument("ComplexDecimator: factor must be >= 1");
    }
    history_.assign(taps_.size(), ComplexSample{0.0f, 0.0f});
}

ComplexSample ComplexDecimator::computeOutput() const noexcept {
    const std::size_t n = taps_.size();
    ComplexSample output{0.0f, 0.0f};
    std::size_t index = writeIndex_;
    for (std::size_t j = 0; j < n; ++j) {
        output += taps_[j] * history_[index];
        index = (index + n - 1) % n;
    }
    return output;
}

void ComplexDecimator::process(IqView input, std::vector<ComplexSample>& out) {
    const std::size_t n = taps_.size();
    out.reserve(out.size() + input.size() / factor_ + 1);

    for (const ComplexSample sample : input) {
        history_[writeIndex_] = sample;
        ++phase_;
        if (phase_ == factor_) {
            out.push_back(computeOutput());
            phase_ = 0;
        }
        writeIndex_ = (writeIndex_ + 1) % n;
    }
}

void ComplexDecimator::reset() noexcept {
    std::fill(history_.begin(), history_.end(), ComplexSample{0.0f, 0.0f});
    writeIndex_ = 0;
    phase_ = 0;
}

std::size_t ComplexDecimator::factor() const noexcept {
    return factor_;
}

std::size_t ComplexDecimator::tapCount() const noexcept {
    return taps_.size();
}

std::size_t ComplexDecimator::groupDelay() const noexcept {
    return (taps_.size() - 1) / 2;
}

RealDecimator::RealDecimator(std::vector<float> taps, std::size_t factor)
    : taps_(std::move(taps)), factor_(factor) {
    if (taps_.empty()) {
        throw std::invalid_argument("RealDecimator: tap list must not be empty");
    }
    if (factor_ == 0) {
        throw std::invalid_argument("RealDecimator: factor must be >= 1");
    }
    history_.assign(taps_.size(), 0.0f);
}

float RealDecimator::computeOutput() const noexcept {
    const std::size_t n = taps_.size();
    float output = 0.0f;
    std::size_t index = writeIndex_;
    for (std::size_t j = 0; j < n; ++j) {
        output += taps_[j] * history_[index];
        index = (index + n - 1) % n;
    }
    return output;
}

void RealDecimator::process(AudioView input, std::vector<AudioSample>& out) {
    const std::size_t n = taps_.size();
    out.reserve(out.size() + input.size() / factor_ + 1);

    for (const AudioSample sample : input) {
        history_[writeIndex_] = sample;
        ++phase_;
        if (phase_ == factor_) {
            out.push_back(computeOutput());
            phase_ = 0;
        }
        writeIndex_ = (writeIndex_ + 1) % n;
    }
}

void RealDecimator::reset() noexcept {
    std::fill(history_.begin(), history_.end(), 0.0f);
    writeIndex_ = 0;
    phase_ = 0;
}

std::size_t RealDecimator::factor() const noexcept {
    return factor_;
}

std::size_t RealDecimator::tapCount() const noexcept {
    return taps_.size();
}

std::size_t RealDecimator::groupDelay() const noexcept {
    return (taps_.size() - 1) / 2;
}

}  // namespace sdr
