#include "sdr/dsp/SignalProcessor.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>

#include "sdr/dsp/FirFilter.hpp"

namespace sdr {
namespace {

std::size_t makeOdd(std::size_t value) {
    return (value % 2 == 0) ? value + 1 : value;
}

SignalProcessorConfig validateConfig(SignalProcessorConfig config) {
    if (config.rfSampleRateHz <= 0.0) {
        throw std::invalid_argument("SignalProcessor: rfSampleRateHz must be > 0");
    }
    if (config.audioSampleRateHz <= 0.0) {
        throw std::invalid_argument("SignalProcessor: audioSampleRateHz must be > 0");
    }
    if (config.channelBandwidthHz <= 0.0 ||
        config.channelBandwidthHz >= config.rfSampleRateHz) {
        throw std::invalid_argument(
            "SignalProcessor: channelBandwidthHz must lie in (0, rfSampleRateHz)");
    }
    if (std::abs(config.channelOffsetHz) >= config.rfSampleRateHz / 2.0) {
        throw std::invalid_argument(
            "SignalProcessor: |channelOffsetHz| must be < rfSampleRateHz/2");
    }
    if (config.audioBandwidthHz <= 0.0 ||
        2.0 * config.audioBandwidthHz > config.channelBandwidthHz) {
        throw std::invalid_argument(
            "SignalProcessor: audioBandwidthHz must be > 0 and <= channelBandwidthHz/2");
    }
    if (config.audioBandwidthHz >= config.audioSampleRateHz / 2.0) {
        throw std::invalid_argument(
            "SignalProcessor: audioBandwidthHz must lie below the audio Nyquist");
    }
    if (config.fmPeakDeviationHz <= 0.0) {
        throw std::invalid_argument("SignalProcessor: fmPeakDeviationHz must be > 0");
    }
    if (config.outputGain <= 0.0) {
        throw std::invalid_argument("SignalProcessor: outputGain must be > 0");
    }
    if (config.channelFilterTaps != 0 &&
        (config.channelFilterTaps < 3 || config.channelFilterTaps % 2 == 0)) {
        throw std::invalid_argument(
            "SignalProcessor: channelFilterTaps must be 0 or an odd number >= 3");
    }
    return config;
}

/// Channel rate after decimation: comfortably above the channel bandwidth and
/// at least the audio rate, so the final rate conversion is a small ratio.
double targetChannelRate(const SignalProcessorConfig& config) {
    return std::max(2.5 * config.channelBandwidthHz, config.audioSampleRateHz);
}

/// Per-stage tap count for a decimate-by-two stage.
std::size_t stageTaps(double inputRateHz, double cutoffHz, std::size_t overrideTaps) {
    if (overrideTaps != 0) {
        return overrideTaps;
    }
    const double transition = inputRateHz / 2.0 - cutoffHz;
    if (transition <= 0.0) {
        throw std::invalid_argument(
            "SignalProcessor: decimation leaves no filter transition band");
    }
    // Blackman-windowed sinc: N ~ 5.5 * fs / transition for ~58 dB.
    const double estimate = 5.5 * inputRateHz / transition;
    const auto taps = makeOdd(static_cast<std::size_t>(std::ceil(estimate)));
    return std::clamp<std::size_t>(taps, 31, 2047);
}

/// Build decimate-by-two stages until the rate reaches the channel target.
/// Repeated halving keeps every stage's transition band wide, so the filters
/// stay short and the total cost is far below a single narrow filter at the
/// RF rate.
std::vector<ComplexDecimator> buildChannelStages(const SignalProcessorConfig& config,
                                                 double& channelRateOut,
                                                 std::size_t& totalDecimationOut) {
    std::vector<ComplexDecimator> stages;
    const double cutoff = config.channelBandwidthHz / 2.0;
    const double target = targetChannelRate(config);

    double rate = config.rfSampleRateHz;
    totalDecimationOut = 1;
    while (rate >= 2.0 * target && rate / 2.0 >= config.channelBandwidthHz) {
        const auto taps = designLowPassFir(FirDesignSpec{
            .cutoffHz = cutoff,
            .sampleRateHz = rate,
            .numTaps = stageTaps(rate, cutoff, config.channelFilterTaps),
        });
        stages.emplace_back(taps, 2);
        rate /= 2.0;
        totalDecimationOut *= 2;
    }

    channelRateOut = rate;
    return stages;
}

}  // namespace

SignalProcessorConfig SignalProcessorConfig::forMode(DemodMode mode, SampleRateHz rfSampleRateHz) {
    SignalProcessorConfig config;
    config.mode = mode;
    config.rfSampleRateHz = rfSampleRateHz;
    if (mode == DemodMode::FM) {
        config.channelBandwidthHz = 200.0e3;
        config.audioBandwidthHz = 15.0e3;
        config.fmPeakDeviationHz = 75.0e3;
        config.fmDeemphasis = true;
        config.fmDeemphasisTauSeconds = 75.0e-6;
        // Full-deviation FM maps to +/-1 before this gain; back off so
        // normal broadcast levels do not hard-clip the 16-bit output.
        config.outputGain = 0.5;
    } else {
        config.channelBandwidthHz = 10.0e3;
        config.audioBandwidthHz = 5.0e3;
        config.fmDeemphasis = false;
    }
    return config;
}

SignalProcessor::SignalProcessor(SignalProcessorConfig config)
    : config_(validateConfig(config)),
      shifter_(config_.rfSampleRateHz, config_.channelOffsetHz),
      channelStages_(buildChannelStages(config_, channelRateHz_, totalDecimation_)),
      amDemod_(channelRateHz_),
      fmDemod_(FmDemodulator::Config{
          .inputRateHz = channelRateHz_,
          .peakDeviationHz = config_.fmPeakDeviationHz,
          .deemphasis = config_.fmDeemphasis,
          .deemphasisTauSeconds = config_.fmDeemphasisTauSeconds,
      }),
      audio_(AudioProcessor::Config{
          .inputRateHz = channelRateHz_,
          .outputRateHz = config_.audioSampleRateHz,
          .lowPassCutoffHz = config_.audioBandwidthHz,
          .dcBlockCutoffHz = 20.0,
          .outputGain = config_.outputGain,
          .limitOutput = true,
      }) {}

void SignalProcessor::process(IqView input, std::vector<AudioSample>& audioOut) {
    audioOut.clear();

    mixed_.resize(input.size());
    shifter_.process(input, mixed_);

    stageInput_.assign(mixed_.begin(), mixed_.end());
    for (auto& stage : channelStages_) {
        stageOutput_.clear();
        stage.process(stageInput_, stageOutput_);
        stageInput_.swap(stageOutput_);
    }

    demodulated_.clear();
    if (config_.mode == DemodMode::FM) {
        fmDemod_.process(stageInput_, demodulated_);
    } else {
        amDemod_.process(stageInput_, demodulated_);
    }

    audio_.process(demodulated_, audioOut);
}

void SignalProcessor::reset() noexcept {
    shifter_.reset();
    for (auto& stage : channelStages_) {
        stage.reset();
    }
    amDemod_.reset();
    fmDemod_.reset();
    audio_.reset();
}

const SignalProcessorConfig& SignalProcessor::config() const noexcept {
    return config_;
}

std::size_t SignalProcessor::channelDecimationFactor() const noexcept {
    return totalDecimation_;
}

SampleRateHz SignalProcessor::channelRateHz() const noexcept {
    return channelRateHz_;
}

double SignalProcessor::actualAudioRateHz() const noexcept {
    return audio_.config().outputRateHz;
}

}  // namespace sdr
