// Unit tests for SyntheticSignalSource: deterministic IQ generation of AM,
// FM and unmodulated carriers with optional AWGN.
//
// Reproducible parameters (see the test bodies):
//   fs = 48 kHz (or as noted), audio tone 1 kHz, seed 2024.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <complex>
#include <numeric>
#include <span>
#include <stdexcept>
#include <vector>

#include "sdr/core/SourceConfig.hpp"
#include "sdr/sources/SyntheticSignalSource.hpp"

namespace {

using sdr::ComplexSample;
using sdr::kTwoPi;
using sdr::Modulation;
using sdr::SourceConfig;
using sdr::SyntheticConfig;
using sdr::SyntheticSignalSource;

SourceConfig baseConfig() {
    SourceConfig config;
    config.centerFrequencyHz = 100.0e6;
    config.sampleRateHz = 48000.0;
    return config;
}

/// Defaults tuned to the 48 kHz test sample rate: the carrier must sit
/// inside (-fs/2, fs/2) = (-24 kHz, 24 kHz).
SyntheticConfig baseSynthetic() {
    SyntheticConfig synthetic;
    synthetic.carrierOffsetHz = -12000.0;
    return synthetic;
}

std::vector<ComplexSample> capture(SyntheticSignalSource& source, std::size_t count) {
    std::vector<ComplexSample> buffer(count);
    const std::size_t produced = source.read(buffer);
    EXPECT_EQ(produced, count);
    return buffer;
}

}  // namespace

TEST(SyntheticSignalSource, ReportsNameAndConfiguration) {
    SyntheticConfig synthetic;
    synthetic.carrierOffsetHz = -12000.0;
    SyntheticSignalSource source(synthetic);

    SourceConfig config = baseConfig();
    config.centerFrequencyHz = 95.7e6;
    config.gainDb = 12.0;
    source.open(config);

    EXPECT_EQ(source.name(), "SyntheticSignalSource");
    EXPECT_TRUE(source.isOpen());
    EXPECT_DOUBLE_EQ(source.config().centerFrequencyHz, 95.7e6);
    EXPECT_DOUBLE_EQ(source.config().sampleRateHz, 48000.0);
    EXPECT_DOUBLE_EQ(source.syntheticConfig().carrierOffsetHz, -12000.0);

    source.close();
    EXPECT_FALSE(source.isOpen());
}

TEST(SyntheticSignalSource, GeneratesRequestedSampleCount) {
    SyntheticSignalSource source{baseSynthetic()};
    source.open(baseConfig());

    std::vector<ComplexSample> buffer(1000);
    EXPECT_EQ(source.read(buffer), 1000u);
    EXPECT_EQ(source.read(std::span<ComplexSample>(buffer).first(37)), 37u);
    EXPECT_EQ(source.samplesGenerated(), 1037u);
}

TEST(SyntheticSignalSource, ReadBeforeOpenThrows) {
    SyntheticSignalSource source;
    std::vector<ComplexSample> buffer(16);
    EXPECT_THROW(source.read(buffer), std::runtime_error);
}

TEST(SyntheticSignalSource, IsDeterministicForGivenSeed) {
    SyntheticConfig synthetic = baseSynthetic();
    synthetic.modulation = Modulation::FM;
    synthetic.noiseStdDev = 0.02;

    SyntheticSignalSource a(synthetic);
    SyntheticSignalSource b(synthetic);
    a.open(baseConfig());
    b.open(baseConfig());

    const auto bufferA = capture(a, 4096);
    const auto bufferB = capture(b, 4096);
    EXPECT_EQ(bufferA, bufferB);

    // reset() replays the identical stream.
    a.reset();
    const auto replay = capture(a, 4096);
    EXPECT_EQ(bufferA, replay);
}

TEST(SyntheticSignalSource, DifferentSeedsGiveDifferentNoise) {
    SyntheticConfig synthetic = baseSynthetic();
    synthetic.modulation = Modulation::None;
    synthetic.noiseStdDev = 0.05;
    synthetic.seed = 1;
    SyntheticSignalSource a(synthetic);
    synthetic.seed = 2;
    SyntheticSignalSource b(synthetic);
    a.open(baseConfig());
    b.open(baseConfig());

    const auto bufferA = capture(a, 1024);
    const auto bufferB = capture(b, 1024);
    EXPECT_NE(bufferA, bufferB);
}

TEST(SyntheticSignalSource, IsContinuousAcrossReadCalls) {
    SyntheticConfig synthetic = baseSynthetic();
    synthetic.modulation = Modulation::FM;
    synthetic.fmPeakDeviationHz = 3000.0;
    synthetic.noiseStdDev = 0.01;

    SyntheticSignalSource oneChunk(synthetic);
    SyntheticSignalSource twoChunks(synthetic);
    oneChunk.open(baseConfig());
    twoChunks.open(baseConfig());

    const auto reference = capture(oneChunk, 4096);
    std::vector<ComplexSample> assembled(4096);
    twoChunks.read(std::span<ComplexSample>(assembled).first(2048));
    twoChunks.read(std::span<ComplexSample>(assembled).subspan(2048));

    EXPECT_EQ(reference, assembled);
}

TEST(SyntheticSignalSource, UnmodulatedCarrierHasConstantEnvelope) {
    SyntheticConfig synthetic;
    synthetic.modulation = Modulation::None;
    synthetic.amplitude = 0.5;
    synthetic.carrierOffsetHz = 3000.0;
    SyntheticSignalSource source(synthetic);
    source.open(baseConfig());

    for (const auto& sample : capture(source, 2048)) {
        EXPECT_NEAR(std::abs(sample), 0.5, 1e-5);
    }
}

TEST(SyntheticSignalSource, AmEnvelopeMatchesModulationDepth) {
    // Expected: |x[n]| = A*(1 + m*sin(2*pi*fa*n/fs)).
    // Over an integer number of audio periods, min/max approach A*(1-m)/A*(1+m).
    SyntheticConfig synthetic;
    synthetic.modulation = Modulation::AM;
    synthetic.audioFrequencyHz = 1000.0;
    synthetic.amModulationDepth = 0.5;
    synthetic.amplitude = 0.4;
    synthetic.carrierOffsetHz = 8000.0;
    SyntheticSignalSource source(synthetic);
    source.open(baseConfig());

    const auto buffer = capture(source, 48000);  // 1 s = 1000 audio periods
    double minAbs = 1e9;
    double maxAbs = -1e9;
    double sum = 0.0;
    for (const auto& sample : buffer) {
        const double mag = std::abs(sample);
        minAbs = std::min(minAbs, mag);
        maxAbs = std::max(maxAbs, mag);
        sum += mag;
    }
    const double mean = sum / static_cast<double>(buffer.size());

    EXPECT_NEAR(maxAbs / mean, 1.5, 0.02);  // (1+m)/(1+~0) with m = 0.5
    EXPECT_NEAR(minAbs / mean, 0.5, 0.02);  // (1-m)
    EXPECT_NEAR(mean, 0.4, 0.01);           // mean of |x| = A*(1 + m*<sin>) ~ A
}

TEST(SyntheticSignalSource, FmInstantaneousFrequencyTracksModulation) {
    // Mean instantaneous frequency of a tone-modulated FM signal equals the
    // carrier offset; the peak deviation bounds the excursion.
    SyntheticConfig synthetic;
    synthetic.modulation = Modulation::FM;
    synthetic.audioFrequencyHz = 1000.0;
    synthetic.fmPeakDeviationHz = 2500.0;
    synthetic.amplitude = 0.7;
    synthetic.carrierOffsetHz = -6000.0;
    SyntheticSignalSource source(synthetic);
    source.open(baseConfig());

    const auto buffer = capture(source, 48000);  // integer audio periods
    double sumInstFreq = 0.0;
    double maxInstFreq = -1e9;
    double minInstFreq = 1e9;
    for (std::size_t n = 1; n < buffer.size(); ++n) {
        const double phaseDiff = std::arg(buffer[n] * std::conj(buffer[n - 1]));
        const double instFreq = phaseDiff * source.config().sampleRateHz / kTwoPi;
        sumInstFreq += instFreq;
        maxInstFreq = std::max(maxInstFreq, instFreq);
        minInstFreq = std::min(minInstFreq, instFreq);
    }
    const double meanInstFreq = sumInstFreq / static_cast<double>(buffer.size() - 1);

    EXPECT_NEAR(meanInstFreq, -6000.0, 20.0);
    EXPECT_NEAR(maxInstFreq, -6000.0 + 2500.0, 50.0);
    EXPECT_NEAR(minInstFreq, -6000.0 - 2500.0, 50.0);
}

TEST(SyntheticSignalSource, NoiseHasConfiguredStandardDeviation) {
    SyntheticConfig synthetic = baseSynthetic();
    synthetic.modulation = Modulation::None;
    synthetic.amplitude = 0.0;  // noise only
    synthetic.noiseStdDev = 0.03;
    SyntheticSignalSource source(synthetic);
    source.open(baseConfig());

    const auto buffer = capture(source, 16384);
    double sumI = 0.0;
    double sumQ = 0.0;
    for (const auto& sample : buffer) {
        sumI += sample.real();
        sumQ += sample.imag();
    }
    const double meanI = sumI / buffer.size();
    const double meanQ = sumQ / buffer.size();

    double varI = 0.0;
    double varQ = 0.0;
    for (const auto& sample : buffer) {
        varI += std::pow(sample.real() - meanI, 2);
        varQ += std::pow(sample.imag() - meanQ, 2);
    }
    const double stdI = std::sqrt(varI / (buffer.size() - 1));
    const double stdQ = std::sqrt(varQ / (buffer.size() - 1));

    EXPECT_NEAR(stdI, 0.03, 0.003);
    EXPECT_NEAR(stdQ, 0.03, 0.003);
    EXPECT_NEAR(meanI, 0.0, 0.005);
    EXPECT_NEAR(meanQ, 0.0, 0.005);
}

TEST(SyntheticSignalSource, RejectsInvalidConfigurations) {
    {
        SyntheticConfig synthetic;
        synthetic.audioFrequencyHz = 30000.0;  // > fs/2 = 24000
        SyntheticSignalSource source(synthetic);
        EXPECT_THROW(source.open(baseConfig()), std::invalid_argument);
    }
    {
        SyntheticConfig synthetic;
        synthetic.amModulationDepth = 1.5;
        SyntheticSignalSource source(synthetic);
        EXPECT_THROW(source.open(baseConfig()), std::invalid_argument);
    }
    {
        SyntheticConfig synthetic;
        synthetic.carrierOffsetHz = 50000.0;  // outside (-fs/2, fs/2)
        SyntheticSignalSource source(synthetic);
        EXPECT_THROW(source.open(baseConfig()), std::invalid_argument);
    }
    {
        SyntheticConfig synthetic;
        synthetic.noiseStdDev = -0.1;
        SyntheticSignalSource source(synthetic);
        EXPECT_THROW(source.open(baseConfig()), std::invalid_argument);
    }
    {
        SourceConfig config = baseConfig();
        config.sampleRateHz = 0.0;
        SyntheticSignalSource source;
        EXPECT_THROW(source.open(config), std::invalid_argument);
    }
}