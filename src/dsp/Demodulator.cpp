#include "sdr/dsp/Demodulator.hpp"

#include <cmath>
#include <stdexcept>
#include <string>

namespace sdr {

AmDemodulator::AmDemodulator(SampleRateHz inputRateHz, double dcBlockCutoffHz)
    : inputRateHz_(inputRateHz) {
    if (inputRateHz_ <= 0.0) {
        throw std::invalid_argument("AmDemodulator: inputRateHz must be > 0");
    }
    if (dcBlockCutoffHz <= 0.0 || dcBlockCutoffHz >= inputRateHz_ / 2.0) {
        throw std::invalid_argument(
            "AmDemodulator: dcBlockCutoffHz must lie in (0, fs/2)");
    }
    dcCoefficient_ = std::exp(-kTwoPi * dcBlockCutoffHz / inputRateHz_);
}

void AmDemodulator::process(IqView input, std::vector<AudioSample>& out) {
    out.reserve(out.size() + input.size());
    const float alpha = static_cast<float>(dcCoefficient_);

    for (const ComplexSample sample : input) {
        const float envelope = std::abs(sample);
        if (!dcStateValid_) {
            dcState_ = envelope;
            dcStateValid_ = true;
        }

        // One-pole DC blocker: y = x - state; state tracks the mean.
        const float audio = envelope - dcState_;
        dcState_ = alpha * dcState_ + (1.0f - alpha) * envelope;
        out.push_back(audio);
    }
}

void AmDemodulator::reset() noexcept {
    dcState_ = 0.0f;
    dcStateValid_ = false;
}

SampleRateHz AmDemodulator::inputRateHz() const noexcept {
    return inputRateHz_;
}

FmDemodulator::FmDemodulator(Config config) : config_(config) {
    if (config_.inputRateHz <= 0.0) {
        throw std::invalid_argument("FmDemodulator: inputRateHz must be > 0");
    }
    if (config_.peakDeviationHz <= 0.0) {
        throw std::invalid_argument("FmDemodulator: peakDeviationHz must be > 0");
    }
    if (config_.deemphasisTauSeconds <= 0.0) {
        throw std::invalid_argument("FmDemodulator: deemphasisTauSeconds must be > 0");
    }
    if (config_.deemphasis) {
        deemphCoefficient_ = std::exp(-1.0 / (config_.inputRateHz * config_.deemphasisTauSeconds));
    }
}

void FmDemodulator::process(IqView input, std::vector<AudioSample>& out) {
    out.reserve(out.size() + input.size());

    const double radiansToHz = config_.inputRateHz / kTwoPi;
    const double scale = 1.0 / config_.peakDeviationHz;
    const float deemph = static_cast<float>(deemphCoefficient_);

    for (const ComplexSample sample : input) {
        if (!havePrevious_) {
            previous_ = sample;
            havePrevious_ = true;
            continue;
        }

        // Consecutive-sample phase advance, wrapped to (-pi, pi].
        const double delta = std::arg(sample * std::conj(previous_));
        previous_ = sample;

        const double instantaneousHz = delta * radiansToHz;
        float audio = static_cast<float>(instantaneousHz * scale);

        if (config_.deemphasis) {
            // De-emphasis is a one-pole low-pass with time constant tau.
            deemphState_ = (1.0f - deemph) * audio + deemph * deemphState_;
            audio = deemphState_;
        }

        out.push_back(audio);
    }
}

void FmDemodulator::reset() noexcept {
    previous_ = ComplexSample{1.0f, 0.0f};
    havePrevious_ = false;
    deemphState_ = 0.0f;
}

const FmDemodulator::Config& FmDemodulator::config() const noexcept {
    return config_;
}

}  // namespace sdr
