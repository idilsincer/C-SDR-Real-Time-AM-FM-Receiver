// Unit tests for SpectrumAnalyzer: FFT bin mapping, magnitude scaling,
// peak detection and averaging.
//
// Reproducible parameters (see the test bodies):
//   fs = 2048 Hz, N = 256 or 512 (exact-bin tones, zero scalloping loss).

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
#include <stdexcept>
#include <vector>

#include "sdr/core/Types.hpp"
#include "sdr/dsp/SpectrumAnalyzer.hpp"

namespace {

using sdr::ComplexSample;
using sdr::kTwoPi;
using sdr::SpectrumAnalyzer;
using sdr::SpectrumConfig;

/// Complex tone of linear amplitude A at exactly `binIndex` FFT bins.
std::vector<ComplexSample> exactBinTone(std::size_t n, double fs, std::size_t binIndex,
                                        double amplitude = 1.0, double phase0 = 0.37) {
    const double binWidthHz = fs / static_cast<double>(n);
    const double freq = static_cast<double>(binIndex) * binWidthHz;
    std::vector<ComplexSample> buffer(n);
    for (std::size_t i = 0; i < n; ++i) {
        const double phase = kTwoPi * freq * static_cast<double>(i) / fs + phase0;
        buffer[i] = ComplexSample{static_cast<float>(amplitude * std::cos(phase)),
                                  static_cast<float>(amplitude * std::sin(phase))};
    }
    return buffer;
}

std::vector<ComplexSample> sumTones(const std::vector<ComplexSample>& a,
                                    const std::vector<ComplexSample>& b) {
    std::vector<ComplexSample> out(a.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        out[i] = a[i] + b[i];
    }
    return out;
}

}  // namespace

TEST(SpectrumAnalyzer, MapsBinsToFrequencyInCenteredOrder) {
    SpectrumConfig config;
    config.fftSize = 256;
    config.sampleRateHz = 2048.0;  // bin width = 8 Hz
    config.centered = true;
    SpectrumAnalyzer analyzer(config);

    EXPECT_EQ(analyzer.binCount(), 256u);
    EXPECT_DOUBLE_EQ(analyzer.binFrequencyHz(0), -1024.0);
    EXPECT_DOUBLE_EQ(analyzer.binFrequencyHz(128), 0.0);  // DC
    EXPECT_DOUBLE_EQ(analyzer.binFrequencyHz(129), 8.0);
    EXPECT_DOUBLE_EQ(analyzer.binFrequencyHz(255), 1016.0);
    EXPECT_THROW((void)analyzer.binFrequencyHz(256), std::out_of_range);
}

TEST(SpectrumAnalyzer, MapsBinsToFrequencyInNaturalFftOrder) {
    SpectrumConfig config;
    config.fftSize = 256;
    config.sampleRateHz = 2048.0;
    config.centered = false;
    SpectrumAnalyzer analyzer(config);

    EXPECT_DOUBLE_EQ(analyzer.binFrequencyHz(0), 0.0);     // DC
    EXPECT_DOUBLE_EQ(analyzer.binFrequencyHz(1), 8.0);
    EXPECT_DOUBLE_EQ(analyzer.binFrequencyHz(128), 1024.0);  // +Nyquist
    EXPECT_DOUBLE_EQ(analyzer.binFrequencyHz(200), -448.0);  // 200 > N/2 -> negative
}

TEST(SpectrumAnalyzer, FindsToneAtPositiveFrequency) {
    // fs = 2048 Hz, N = 512 -> bin width 4 Hz. Tone on bin 37 = 148 Hz.
    SpectrumConfig config;
    config.fftSize = 512;
    config.sampleRateHz = 2048.0;
    config.centered = true;
    SpectrumAnalyzer analyzer(config);

    analyzer.process(exactBinTone(512, 2048.0, 37, 0.5));

    // N = 512 -> DC sits at output bin 256 in centered order.
    EXPECT_EQ(analyzer.peakBin(), 256u + 37u);
    EXPECT_DOUBLE_EQ(analyzer.peakFrequencyHz(), 148.0);
    EXPECT_NEAR(analyzer.peakPowerDb(), 20.0 * std::log10(0.5), 0.05);  // -6.02 dB
}

TEST(SpectrumAnalyzer, FindsToneAtNegativeFrequency) {
    SpectrumConfig config;
    config.fftSize = 512;
    config.sampleRateHz = 2048.0;
    config.centered = true;
    SpectrumAnalyzer analyzer(config);

    analyzer.process(exactBinTone(512, 2048.0, 512 - 37, 0.5));  // -148 Hz

    EXPECT_EQ(analyzer.peakBin(), 256u - 37u);
    EXPECT_DOUBLE_EQ(analyzer.peakFrequencyHz(), -148.0);

    // Same frame in natural order: peak sits at bin 475.
    config.centered = false;
    SpectrumAnalyzer naturalOrder(config);
    naturalOrder.process(exactBinTone(512, 2048.0, 512 - 37, 0.5));
    EXPECT_EQ(naturalOrder.peakBin(), 512u - 37u);
    EXPECT_DOUBLE_EQ(naturalOrder.peakFrequencyHz(), -148.0);
}

TEST(SpectrumAnalyzer, ReportsPowerRelativeToFullScale) {
    // A complex sinusoid of linear amplitude A has power A^2; the analyzer
    // normalizes by the Hann coherent gain so full scale (A = 1) reads 0 dB.
    SpectrumConfig config;
    config.fftSize = 512;
    config.sampleRateHz = 2048.0;
    SpectrumAnalyzer analyzer(config);

    analyzer.process(exactBinTone(512, 2048.0, 100, 1.0));
    EXPECT_NEAR(analyzer.peakPowerDb(), 0.0, 0.05);

    analyzer.process(exactBinTone(512, 2048.0, 100, 0.25));
    EXPECT_NEAR(analyzer.peakPowerDb(), 20.0 * std::log10(0.25), 0.05);  // -12.04 dB
}

TEST(SpectrumAnalyzer, FindsStrongestOfTwoTones) {
    SpectrumConfig config;
    config.fftSize = 512;
    config.sampleRateHz = 2048.0;
    config.centered = true;
    SpectrumAnalyzer analyzer(config);

    const auto weak = exactBinTone(512, 2048.0, 37, 0.1);
    const auto strong = exactBinTone(512, 2048.0, 200 - 128, 0.8);  // bin 72
    analyzer.process(sumTones(weak, strong));

    EXPECT_EQ(analyzer.peakBin(), 256u + 72u);
    EXPECT_NEAR(analyzer.peakPowerDb(), 20.0 * std::log10(0.8), 0.1);
}

TEST(SpectrumAnalyzer, ExponentialAveragingConvergesToStaticSpectrum) {
    SpectrumConfig config;
    config.fftSize = 256;
    config.sampleRateHz = 2048.0;
    config.averagingAlpha = 0.25;
    config.centered = true;
    SpectrumAnalyzer analyzer(config);

    const auto tone = exactBinTone(256, 2048.0, 64, 0.5);
    for (int frame = 0; frame < 200; ++frame) {
        analyzer.process(tone);
    }

    // For a stationary input the EMA converges to the single-frame estimate.
    EXPECT_NEAR(analyzer.peakPowerDb(), 20.0 * std::log10(0.5), 0.05);
    EXPECT_EQ(analyzer.peakBin(), 128u + 64u);
}

TEST(SpectrumAnalyzer, ExponentialAveragingSmoothsFrameToFrameChanges) {
    // P_avg = alpha*P + (1-alpha)*P_avg. With alpha = 0.5 and the first
    // frame initializing the state, two frames yield exactly 0.5 and 0.25
    // of the first frame's peak power at its bin.
    SpectrumConfig config;
    config.fftSize = 256;
    config.sampleRateHz = 2048.0;
    config.averagingAlpha = 0.5;
    config.centered = true;
    SpectrumAnalyzer analyzer(config);

    const double expectedFirst = 10.0 * std::log10(0.25);  // A = 0.5 -> power 0.25
    analyzer.process(exactBinTone(256, 2048.0, 64, 0.5));
    EXPECT_NEAR(analyzer.peakPowerDb(), expectedFirst, 0.05);

    analyzer.process(exactBinTone(256, 2048.0, 100, 0.5));  // different bin
    const std::size_t oldBin = 128u + 64u;
    EXPECT_NEAR(analyzer.powerDb()[oldBin], expectedFirst - 3.01, 0.05);
}

TEST(SpectrumAnalyzer, RejectsUndersizedInput) {
    SpectrumConfig config;
    config.fftSize = 256;
    config.sampleRateHz = 2048.0;
    SpectrumAnalyzer analyzer(config);

    std::vector<ComplexSample> tooSmall(255);
    EXPECT_THROW(analyzer.process(tooSmall), std::invalid_argument);
}

TEST(SpectrumAnalyzer, RejectsInvalidConfiguration) {
    {
        SpectrumConfig config;
        config.fftSize = 4;
        EXPECT_THROW(SpectrumAnalyzer{config}, std::invalid_argument);
    }
    {
        SpectrumConfig config;
        config.sampleRateHz = 0.0;
        EXPECT_THROW(SpectrumAnalyzer{config}, std::invalid_argument);
    }
    {
        SpectrumConfig config;
        config.averagingAlpha = 1.5;
        EXPECT_THROW(SpectrumAnalyzer{config}, std::invalid_argument);
    }
}