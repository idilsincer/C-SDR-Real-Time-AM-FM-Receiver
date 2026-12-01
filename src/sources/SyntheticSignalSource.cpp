#include "sdr/sources/SyntheticSignalSource.hpp"

#include <cmath>
#include <stdexcept>
#include <string>

namespace sdr {
namespace {

void validate(const SyntheticConfig& synthetic, const SourceConfig& config) {
    if (config.sampleRateHz <= 0.0) {
        throw std::invalid_argument("SyntheticSignalSource: sampleRateHz must be > 0, got " +
                                    std::to_string(config.sampleRateHz));
    }
    if (synthetic.audioFrequencyHz <= 0.0 ||
        synthetic.audioFrequencyHz >= config.sampleRateHz / 2.0) {
        throw std::invalid_argument(
            "SyntheticSignalSource: audioFrequencyHz must lie in (0, fs/2), got " +
            std::to_string(synthetic.audioFrequencyHz));
    }
    if (synthetic.amModulationDepth < 0.0 || synthetic.amModulationDepth > 1.0) {
        throw std::invalid_argument(
            "SyntheticSignalSource: amModulationDepth must be in [0, 1], got " +
            std::to_string(synthetic.amModulationDepth));
    }
    if (synthetic.fmPeakDeviationHz < 0.0) {
        throw std::invalid_argument("SyntheticSignalSource: fmPeakDeviationHz must be >= 0, got " +
                                    std::to_string(synthetic.fmPeakDeviationHz));
    }
    if (std::abs(synthetic.carrierOffsetHz) >= config.sampleRateHz / 2.0) {
        throw std::invalid_argument(
            "SyntheticSignalSource: carrierOffsetHz must lie within (-fs/2, fs/2), got " +
            std::to_string(synthetic.carrierOffsetHz));
    }
    if (synthetic.amplitude < 0.0) {
        throw std::invalid_argument("SyntheticSignalSource: amplitude must be >= 0, got " +
                                    std::to_string(synthetic.amplitude));
    }
    if (synthetic.noiseStdDev < 0.0) {
        throw std::invalid_argument("SyntheticSignalSource: noiseStdDev must be >= 0, got " +
                                    std::to_string(synthetic.noiseStdDev));
    }
}

/// Wrap an accumulated phase into [-pi, pi) so long runs keep full precision.
double wrapPhase(double phase) {
    return std::remainder(phase, kTwoPi);
}

}  // namespace

SyntheticSignalSource::SyntheticSignalSource(SyntheticConfig synthetic)
    : synthetic_(synthetic) {}

void SyntheticSignalSource::open(const SourceConfig& config) {
    validate(synthetic_, config);
    config_ = config;
    reset();
    isOpen_ = true;
}

void SyntheticSignalSource::close() noexcept {
    isOpen_ = false;
}

bool SyntheticSignalSource::isOpen() const noexcept {
    return isOpen_;
}

std::size_t SyntheticSignalSource::read(std::span<ComplexSample> out) {
    if (!isOpen_) {
        throw std::runtime_error("SyntheticSignalSource: read() called before open()");
    }

    const double fs = config_.sampleRateHz;
    const double audioStep = kTwoPi * synthetic_.audioFrequencyHz / fs;
    const double carrierStep = kTwoPi * synthetic_.carrierOffsetHz / fs;
    const double fmDeviationStep = kTwoPi * synthetic_.fmPeakDeviationHz / fs;
    const double amplitude = synthetic_.amplitude;
    const double depth = synthetic_.amModulationDepth;
    const double noiseSigma = synthetic_.noiseStdDev;

    for (std::size_t i = 0; i < out.size(); ++i) {
        audioPhase_ = wrapPhase(audioPhase_ + audioStep);
        const double audio = std::sin(audioPhase_);

        ComplexSample sample{0.0f, 0.0f};
        switch (synthetic_.modulation) {
            case Modulation::None:
                carrierPhase_ = wrapPhase(carrierPhase_ + carrierStep);
                sample = ComplexSample{static_cast<float>(amplitude * std::cos(carrierPhase_)),
                                       static_cast<float>(amplitude * std::sin(carrierPhase_))};
                break;

            case Modulation::AM:
                // Envelope detection target: |x[n]| = A*(1 + m*sin(w_a*n)).
                carrierPhase_ = wrapPhase(carrierPhase_ + carrierStep);
                {
                    const double envelope = amplitude * (1.0 + depth * audio);
                    sample = ComplexSample{static_cast<float>(envelope * std::cos(carrierPhase_)),
                                           static_cast<float>(envelope * std::sin(carrierPhase_))};
                }
                break;

            case Modulation::FM:
                // Instantaneous frequency f_c + df*sin(w_a*n); integrate phase.
                carrierPhase_ =
                    wrapPhase(carrierPhase_ + carrierStep + fmDeviationStep * audio);
                sample = ComplexSample{static_cast<float>(amplitude * std::cos(carrierPhase_)),
                                       static_cast<float>(amplitude * std::sin(carrierPhase_))};
                break;
        }

        if (noiseSigma > 0.0) {
            sample += ComplexSample{static_cast<float>(noiseSigma * noiseDist_(noiseEngine_)),
                                    static_cast<float>(noiseSigma * noiseDist_(noiseEngine_))};
        }

        out[i] = sample;
    }

    samplesGenerated_ += out.size();
    return out.size();
}

SourceConfig SyntheticSignalSource::config() const {
    return config_;
}

std::string_view SyntheticSignalSource::name() const noexcept {
    return "SyntheticSignalSource";
}

const SyntheticConfig& SyntheticSignalSource::syntheticConfig() const noexcept {
    return synthetic_;
}

void SyntheticSignalSource::reset() {
    carrierPhase_ = 0.0;
    audioPhase_ = 0.0;
    samplesGenerated_ = 0;
    noiseEngine_.seed(synthetic_.seed);
    noiseDist_.reset();  // discard any cached Gaussian deviate
}

std::uint64_t SyntheticSignalSource::samplesGenerated() const noexcept {
    return samplesGenerated_;
}

}  // namespace sdr