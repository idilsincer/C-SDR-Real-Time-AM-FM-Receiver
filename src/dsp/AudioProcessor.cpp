#include "sdr/dsp/AudioProcessor.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

#include "sdr/dsp/FirFilter.hpp"

namespace sdr {

LinearResampler::LinearResampler(SampleRateHz inputRateHz, SampleRateHz outputRateHz)
    : inputRateHz_(inputRateHz), outputRateHz_(outputRateHz) {
    if (inputRateHz <= 0.0 || outputRateHz <= 0.0) {
        throw std::invalid_argument("LinearResampler: both sample rates must be > 0");
    }
    step_ = inputRateHz / outputRateHz;
    buffer_.reserve(static_cast<std::size_t>(step_) + 64);
}

void LinearResampler::process(AudioView input, std::vector<AudioSample>& out) {
    buffer_.insert(buffer_.end(), input.begin(), input.end());

    // Emit every output sample whose interpolation neighbours are available.
    while (position_ + 1.0 < static_cast<double>(buffer_.size())) {
        const auto index = static_cast<std::size_t>(position_);
        const double fraction = position_ - static_cast<double>(index);
        const float a = buffer_[index];
        const float b = buffer_[index + 1];
        out.push_back(static_cast<float>(static_cast<double>(a) +
                                         fraction * (static_cast<double>(b) - a)));
        position_ += step_;
    }

    // Discard input that can no longer influence future outputs, keeping the
    // last consumed sample as the interpolation anchor.
    if (position_ > 1.0) {
        const auto drop = static_cast<std::size_t>(position_);
        const std::size_t keepFrom = std::min(drop, buffer_.size());
        buffer_.erase(buffer_.begin(), buffer_.begin() + static_cast<std::ptrdiff_t>(keepFrom));
        position_ -= static_cast<double>(keepFrom);
    }
}

void LinearResampler::reset() noexcept {
    buffer_.clear();
    position_ = 0.0;
}

SampleRateHz LinearResampler::inputRateHz() const noexcept {
    return inputRateHz_;
}

SampleRateHz LinearResampler::outputRateHz() const noexcept {
    return outputRateHz_;
}

double LinearResampler::ratio() const noexcept {
    return 1.0 / step_;
}

namespace {

std::size_t decimationFor(const AudioProcessor::Config& config) {
    if (config.inputRateHz <= 0.0 || config.outputRateHz <= 0.0 ||
        config.lowPassCutoffHz <= 0.0) {
        return 1;
    }
    const auto byRate =
        static_cast<std::size_t>(config.inputRateHz / config.outputRateHz);
    const auto byBandwidth =
        static_cast<std::size_t>(config.inputRateHz / (2.0 * config.lowPassCutoffHz));
    return std::max<std::size_t>(1, std::min(byRate, byBandwidth));
}

std::vector<float> audioTapsFor(const AudioProcessor::Config& config) {
    return designLowPassFir(FirDesignSpec{
        .cutoffHz = config.lowPassCutoffHz,
        .sampleRateHz = config.inputRateHz,
        .numTaps = 63,
    });
}

}  // namespace

AudioProcessor::AudioProcessor(Config config)
    : config_(config),
      decimationFactor_(decimationFor(config_)),
      decimator_(audioTapsFor(config_), decimationFactor_),
      resampler_(config_.inputRateHz / static_cast<double>(decimationFactor_),
                 config_.outputRateHz) {
    if (config_.inputRateHz <= 0.0 || config_.outputRateHz <= 0.0) {
        throw std::invalid_argument("AudioProcessor: sample rates must be > 0");
    }
    if (config_.lowPassCutoffHz <= 0.0 ||
        config_.lowPassCutoffHz >= config_.inputRateHz / 2.0) {
        throw std::invalid_argument(
            "AudioProcessor: lowPassCutoffHz must lie in (0, inputRate/2)");
    }
    if (config_.lowPassCutoffHz >= config_.outputRateHz / 2.0) {
        throw std::invalid_argument(
            "AudioProcessor: lowPassCutoffHz must lie below the output Nyquist");
    }
    if (config_.dcBlockCutoffHz <= 0.0 ||
        config_.dcBlockCutoffHz >= config_.lowPassCutoffHz) {
        throw std::invalid_argument(
            "AudioProcessor: dcBlockCutoffHz must lie in (0, lowPassCutoffHz)");
    }
    if (config_.outputGain <= 0.0) {
        throw std::invalid_argument("AudioProcessor: outputGain must be > 0");
    }

    dcCoefficient_ = std::exp(-kTwoPi * config_.dcBlockCutoffHz / config_.inputRateHz);
}

void AudioProcessor::process(AudioView input, std::vector<AudioSample>& out) {
    // 1. DC blocking.
    std::vector<AudioSample> dcBlocked;
    dcBlocked.reserve(input.size());
    const float alpha = static_cast<float>(dcCoefficient_);

    for (const AudioSample sample : input) {
        if (!dcStateValid_) {
            dcState_ = sample;
            dcStateValid_ = true;
        }
        const float filtered = sample - dcState_;
        dcState_ = alpha * dcState_ + (1.0f - alpha) * sample;
        dcBlocked.push_back(filtered);
    }

    // 2. Anti-alias low-pass + decimation.
    std::vector<AudioSample> decimated;
    decimated.reserve(dcBlocked.size() / decimationFactor_ + 1);
    decimator_.process(dcBlocked, decimated);

    // 3. Exact rate conversion to the audio device rate.
    std::vector<AudioSample> resampled;
    resampled.reserve(static_cast<std::size_t>(
        static_cast<double>(decimated.size()) * config_.outputRateHz / intermediateRateHz() + 2));
    resampler_.process(decimated, resampled);

    // 4. Gain and optional hard limit.
    const float gain = static_cast<float>(config_.outputGain);
    for (const AudioSample sample : resampled) {
        float value = sample * gain;
        if (config_.limitOutput) {
            value = std::clamp(value, -1.0f, 1.0f);
        }
        out.push_back(value);
    }
}

void AudioProcessor::reset() noexcept {
    dcState_ = 0.0f;
    dcStateValid_ = false;
    decimator_.reset();
    resampler_.reset();
}

const AudioProcessor::Config& AudioProcessor::config() const noexcept {
    return config_;
}

std::size_t AudioProcessor::decimationFactor() const noexcept {
    return decimationFactor_;
}

SampleRateHz AudioProcessor::intermediateRateHz() const noexcept {
    return config_.inputRateHz / static_cast<double>(decimationFactor_);
}

}  // namespace sdr
