// End-to-end tests of the SignalProcessor: a synthetic RF stream is fed
// through translation, channel filtering, demodulation and audio conversion,
// and the recovered audio is checked for the original tone.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

#include "TestDsp.hpp"
#include "sdr/core/SourceConfig.hpp"
#include "sdr/dsp/SignalProcessor.hpp"
#include "sdr/sources/SyntheticSignalSource.hpp"

namespace {

using namespace sdrtest;

constexpr double kRfRate = 1.024e6;
constexpr double kAudioHz = 1000.0;
constexpr double kCarrierOffset = 150.0e3;

struct PipelineResult {
    std::vector<AudioSample> audio;
    double rms = 0.0;
};

PipelineResult runPipeline(sdr::DemodMode mode, double seconds = 2.0,
                           double noiseStdDev = 0.0) {
    sdr::SyntheticConfig synthetic;
    synthetic.modulation = (mode == sdr::DemodMode::FM) ? sdr::Modulation::FM
                                                        : sdr::Modulation::AM;
    synthetic.audioFrequencyHz = kAudioHz;
    synthetic.amModulationDepth = 0.5;
    synthetic.fmPeakDeviationHz = 40.0e3;
    synthetic.carrierOffsetHz = kCarrierOffset;
    synthetic.amplitude = 0.6;
    synthetic.noiseStdDev = noiseStdDev;

    sdr::SourceConfig sourceConfig;
    sourceConfig.centerFrequencyHz = 100.0e6;
    sourceConfig.sampleRateHz = kRfRate;

    sdr::SyntheticSignalSource source(synthetic);
    source.open(sourceConfig);

    sdr::SignalProcessorConfig config = sdr::SignalProcessorConfig::forMode(mode, kRfRate);
    config.channelOffsetHz = kCarrierOffset;
    config.outputGain = 1.0;
    sdr::SignalProcessor processor(config);

    const auto total = static_cast<std::size_t>(seconds * kRfRate);
    std::vector<sdr::ComplexSample> block(4096);
    PipelineResult result;

    std::size_t produced = 0;
    std::vector<AudioSample> chunk;
    while (produced < total) {
        const std::size_t take = std::min(block.size(), total - produced);
        source.read(std::span<sdr::ComplexSample>(block).first(take));
        processor.process(std::span<const sdr::ComplexSample>(block).first(take), chunk);
        result.audio.insert(result.audio.end(), chunk.begin(), chunk.end());
        produced += take;
    }
    result.rms = rms(result.audio);
    return result;
}

TEST(SignalProcessor, FmPipelineRecoversAudioTone) {
    const auto result = runPipeline(sdr::DemodMode::FM);
    ASSERT_GT(result.audio.size(), 48000u);

    const std::span<const AudioSample> tail(result.audio.begin() + 4800, result.audio.end());
    EXPECT_GT(rms(tail), 0.05);
    EXPECT_NEAR(toneAmplitude(tail, 48000.0, kAudioHz), result.rms * std::sqrt(2.0), 0.05);
    EXPECT_NEAR(mean(tail), 0.0, 0.02);

    // The recovered tone dominates: no other frequency should be as strong.
    const double other = toneAmplitude(tail, 48000.0, 3000.0);
    EXPECT_LT(other, 0.2 * rms(tail) * std::sqrt(2.0));
}

TEST(SignalProcessor, AmPipelineRecoversAudioTone) {
    const auto result = runPipeline(sdr::DemodMode::AM);
    ASSERT_GT(result.audio.size(), 48000u);

    const std::span<const AudioSample> tail(result.audio.begin() + 4800, result.audio.end());
    EXPECT_GT(rms(tail), 0.05);
    EXPECT_NEAR(toneAmplitude(tail, 48000.0, kAudioHz), result.rms * std::sqrt(2.0), 0.05);
    EXPECT_NEAR(mean(tail), 0.0, 0.02);
}

TEST(SignalProcessor, SurvivesModerateNoise) {
    const auto clean = runPipeline(sdr::DemodMode::FM, 2.0, 0.0);
    const auto noisy = runPipeline(sdr::DemodMode::FM, 2.0, 0.05);

    const std::span<const AudioSample> tail(noisy.audio.begin() + 4800, noisy.audio.end());
    // The tone must still be clearly present above the noise floor.
    EXPECT_GT(toneAmplitude(tail, 48000.0, kAudioHz), 0.05);
    EXPECT_LT(rms(tail), 1.5 * rms(std::span<const AudioSample>(clean.audio)));
}

TEST(SignalProcessor, BlockBoundariesDoNotChangeOutput) {
    sdr::SyntheticConfig synthetic;
    synthetic.modulation = sdr::Modulation::FM;
    synthetic.carrierOffsetHz = kCarrierOffset;
    sdr::SourceConfig sourceConfig;
    sourceConfig.sampleRateHz = kRfRate;

    sdr::SyntheticSignalSource source(synthetic);
    source.open(sourceConfig);
    const std::vector<sdr::ComplexSample> input(48000);
    source.read(std::span<sdr::ComplexSample>(const_cast<sdr::ComplexSample*>(input.data()),
                                              input.size()));

    sdr::SignalProcessorConfig config = sdr::SignalProcessorConfig::forMode(sdr::DemodMode::FM, kRfRate);
    config.channelOffsetHz = kCarrierOffset;

    sdr::SignalProcessor whole(config);
    std::vector<AudioSample> reference;
    whole.process(input, reference);

    sdr::SignalProcessor split(config);
    std::vector<AudioSample> assembled;
    for (std::size_t offset = 0; offset + 1000 <= input.size(); offset += 1000) {
        std::vector<AudioSample> chunk;
        split.process(std::span<const sdr::ComplexSample>(input).subspan(offset, 1000), chunk);
        assembled.insert(assembled.end(), chunk.begin(), chunk.end());
    }

    ASSERT_EQ(reference.size(), assembled.size());
    // The mixer renormalizes its oscillator every 256 samples, so block
    // boundaries may differ in the last float bits; allow a small tolerance.
    for (std::size_t i = 0; i < reference.size(); ++i) {
        EXPECT_NEAR(reference[i], assembled[i], 1e-5f);
    }
}

TEST(SignalProcessor, ReportsRatePlan) {
    const sdr::SignalProcessorConfig config =
        sdr::SignalProcessorConfig::forMode(sdr::DemodMode::FM, 2.048e6);
    sdr::SignalProcessor processor(config);

    EXPECT_EQ(processor.config().mode, sdr::DemodMode::FM);
    EXPECT_GT(processor.channelDecimationFactor(), 1u);
    EXPECT_NEAR(processor.channelRateHz(),
                config.rfSampleRateHz / static_cast<double>(processor.channelDecimationFactor()),
                1e-6);
    EXPECT_NEAR(processor.actualAudioRateHz(), 48000.0, 1e-9);
    // The channel rate must keep the channel bandwidth inside Nyquist.
    EXPECT_GT(processor.channelRateHz(), config.channelBandwidthHz);
}

TEST(SignalProcessor, RejectsInvalidConfiguration) {
    auto config = sdr::SignalProcessorConfig::forMode(sdr::DemodMode::FM, 2.048e6);
    config.channelOffsetHz = 2.0e6;
    EXPECT_THROW(sdr::SignalProcessor{config}, std::invalid_argument);

    config = sdr::SignalProcessorConfig::forMode(sdr::DemodMode::AM, 2.048e6);
    config.audioBandwidthHz = 20.0e3;  // > channelBandwidth/2 = 5 kHz
    EXPECT_THROW(sdr::SignalProcessor{config}, std::invalid_argument);

    config = sdr::SignalProcessorConfig::forMode(sdr::DemodMode::FM, 2.048e6);
    config.audioSampleRateHz = 0.0;
    EXPECT_THROW(sdr::SignalProcessor{config}, std::invalid_argument);
}

}  // namespace
