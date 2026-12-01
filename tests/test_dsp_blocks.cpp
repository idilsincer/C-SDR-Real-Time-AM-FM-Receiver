// Unit tests for the DSP primitives: FIR design/filtering, decimation,
// frequency translation and rational rate conversion.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>
#include <vector>

#include "TestDsp.hpp"
#include "sdr/core/Types.hpp"
#include "sdr/dsp/Decimator.hpp"
#include "sdr/dsp/FirFilter.hpp"
#include "sdr/dsp/FrequencyShifter.hpp"
#include "sdr/dsp/AudioProcessor.hpp"

namespace {

using namespace sdrtest;

TEST(FirDesign, HasUnityDcGainAndLinearPhaseSymmetry) {
    const auto taps = sdr::designLowPassFir(
        sdr::FirDesignSpec{.cutoffHz = 1000.0, .sampleRateHz = 48000.0, .numTaps = 101});

    ASSERT_EQ(taps.size(), 101u);
    const double sum = std::accumulate(taps.begin(), taps.end(), 0.0);
    EXPECT_NEAR(sum, 1.0, 1e-6);

    for (std::size_t i = 0; i < taps.size(); ++i) {
        EXPECT_NEAR(taps[i], taps[taps.size() - 1 - i], 1e-9f);
    }
}

TEST(FirDesign, RejectsInvalidSpecifications) {
    EXPECT_THROW((void)sdr::designLowPassFir(
                     {.cutoffHz = 0.0, .sampleRateHz = 48000.0, .numTaps = 31}),
                 std::invalid_argument);
    EXPECT_THROW((void)sdr::designLowPassFir(
                     {.cutoffHz = 24000.0, .sampleRateHz = 48000.0, .numTaps = 31}),
                 std::invalid_argument);
    EXPECT_THROW((void)sdr::designLowPassFir(
                     {.cutoffHz = 1000.0, .sampleRateHz = 48000.0, .numTaps = 32}),
                 std::invalid_argument);
    EXPECT_THROW((void)sdr::designLowPassFir(
                     {.cutoffHz = 1000.0, .sampleRateHz = 48000.0, .numTaps = 1}),
                 std::invalid_argument);
}

TEST(ComplexFirFilter, PassesDcAndRejectsOutOfBandTone) {
    const double fs = 48000.0;
    const auto taps = sdr::designLowPassFir(
        sdr::FirDesignSpec{.cutoffHz = 2000.0, .sampleRateHz = fs, .numTaps = 201});
    sdr::ComplexFirFilter filter(taps);

    // DC input -> unity gain in steady state.
    std::vector<ComplexSample> dc(2000, ComplexSample{1.0f, 0.0f});
    std::vector<ComplexSample> filtered(dc.size());
    filter.process(dc, filtered);
    EXPECT_NEAR(filtered.back().real(), 1.0f, 1e-3f);
    EXPECT_NEAR(filtered.back().imag(), 0.0f, 1e-4f);

    // 12 kHz tone -> strongly attenuated.
    filter.reset();
    const auto high = complexTone(4000, fs, 12000.0, 1.0);
    std::vector<ComplexSample> highFiltered(high.size());
    filter.process(high, highFiltered);
    const auto tail = std::span<const ComplexSample>(highFiltered).last(2000);
    double power = 0.0;
    for (const auto sample : tail) {
        power += std::norm(sample);
    }
    const double amplitude = std::sqrt(power / static_cast<double>(tail.size()));
    EXPECT_LT(amplitude, 0.01);
}

TEST(ComplexFirFilter, BlockSizeDoesNotChangeTheResult) {
    const double fs = 48000.0;
    const auto taps = sdr::designLowPassFir(
        sdr::FirDesignSpec{.cutoffHz = 3000.0, .sampleRateHz = fs, .numTaps = 65});
    const auto input = complexTone(1000, fs, 1234.0, 0.7);

    sdr::ComplexFirFilter whole(taps);
    std::vector<ComplexSample> reference(input.size());
    whole.process(input, reference);

    sdr::ComplexFirFilter split(taps);
    std::vector<ComplexSample> assembled(input.size());
    std::size_t offset = 0;
    for (const std::size_t chunk : {1u, 7u, 100u, 333u}) {
        const std::size_t take = std::min(chunk, input.size() - offset);
        split.process(std::span<const ComplexSample>(input).subspan(offset, take),
                      std::span<ComplexSample>(assembled).subspan(offset, take));
        offset += take;
    }
    split.process(std::span<const ComplexSample>(input).subspan(offset),
                  std::span<ComplexSample>(assembled).subspan(offset));

    for (std::size_t i = 0; i < input.size(); ++i) {
        EXPECT_FLOAT_EQ(reference[i].real(), assembled[i].real());
        EXPECT_FLOAT_EQ(reference[i].imag(), assembled[i].imag());
    }
}

TEST(ComplexDecimator, ProducesOneSamplePerFactorAndPreservesTone) {
    const double fs = 48000.0;
    const std::size_t factor = 4;
    const auto taps = sdr::designLowPassFir(
        sdr::FirDesignSpec{.cutoffHz = 4000.0, .sampleRateHz = fs, .numTaps = 121});
    sdr::ComplexDecimator decimator(taps, factor);

    const auto input = complexTone(48000, fs, 1000.0, 0.5);
    std::vector<ComplexSample> output;
    decimator.process(input, output);

    EXPECT_EQ(output.size(), input.size() / factor);

    // Skip the filter transient and measure the tone amplitude via DFT.
    const std::span<const ComplexSample> tail(output.begin() + 200, output.end());
    double real = 0.0;
    double imag = 0.0;
    const double omega = sdr::kTwoPi * 1000.0 / (fs / factor);
    for (std::size_t n = 0; n < tail.size(); ++n) {
        real += tail[n].real() * std::cos(omega * n);
        imag -= tail[n].real() * std::sin(omega * n);
    }
    const double amplitude = 2.0 * std::hypot(real, imag) / static_cast<double>(tail.size());
    EXPECT_NEAR(amplitude, 0.5, 0.01);
}

TEST(ComplexDecimator, RejectsZeroFactor) {
    EXPECT_THROW(sdr::ComplexDecimator({1.0f}, 0), std::invalid_argument);
}

TEST(FrequencyShifter, BringsOffsetToneToDc) {
    const double fs = 48000.0;
    const auto input = complexTone(4000, fs, 3000.0, 0.5);
    sdr::FrequencyShifter shifter(fs, 3000.0);

    std::vector<ComplexSample> output(input.size());
    shifter.process(input, output);

    for (const auto sample : output) {
        EXPECT_NEAR(sample.real(), 0.5f, 1e-3f);
        EXPECT_NEAR(sample.imag(), 0.0f, 1e-3f);
    }
}

TEST(FrequencyShifter, RejectsOutOfRangeOffset) {
    EXPECT_THROW(sdr::FrequencyShifter(48000.0, 24000.0), std::invalid_argument);
    EXPECT_THROW(sdr::FrequencyShifter(0.0, 0.0), std::invalid_argument);
}

TEST(LinearResampler, PreservesToneAmplitudeAndRate) {
    const double inputRate = 16000.0;
    const double outputRate = 48000.0;
    const auto input = realTone(16000, inputRate, 440.0, 0.8);

    sdr::LinearResampler resampler(inputRate, outputRate);
    std::vector<AudioSample> output;
    resampler.process(input, output);

    EXPECT_NEAR(static_cast<double>(output.size()), 48000.0, 3.0);
    const std::span<const AudioSample> tail(output.begin() + 1000, output.end());
    EXPECT_NEAR(toneAmplitude(tail, outputRate, 440.0), 0.8, 0.02);
    EXPECT_NEAR(rms(tail), 0.8 / std::sqrt(2.0), 0.02);
}

TEST(LinearResampler, DownsamplingPreservesFrequency) {
    const double inputRate = 48000.0;
    const double outputRate = 44100.0;
    const auto input = realTone(48000, inputRate, 1000.0, 0.5);

    sdr::LinearResampler resampler(inputRate, outputRate);
    std::vector<AudioSample> output;
    resampler.process(input, output);

    EXPECT_NEAR(static_cast<double>(output.size()), 44100.0, 3.0);
    const std::span<const AudioSample> tail(output.begin() + 1000, output.end());
    EXPECT_NEAR(toneAmplitude(tail, outputRate, 1000.0), 0.5, 0.02);
}

TEST(LinearResampler, ConstantInputStaysConstant) {
    sdr::LinearResampler resampler(15000.0, 48000.0);
    std::vector<AudioSample> input(3000, 0.25f);
    std::vector<AudioSample> output;
    resampler.process(input, output);

    for (const AudioSample sample : output) {
        EXPECT_FLOAT_EQ(sample, 0.25f);
    }
}

}  // namespace
