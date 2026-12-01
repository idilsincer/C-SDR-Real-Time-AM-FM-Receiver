// Unit tests for the AM/FM demodulators: envelope accuracy, DC rejection,
// FM discriminator linearity and de-emphasis.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

#include "TestDsp.hpp"
#include "sdr/core/Types.hpp"
#include "sdr/dsp/Demodulator.hpp"

namespace {

using namespace sdrtest;

TEST(AmDemodulator, RecoversEnvelopeAmplitude) {
    // x[n] = A*(1 + m*sin) at DC; envelope detector output must reproduce
    // the modulation after the DC blocker settles.
    const double fs = 48000.0;
    const double audioHz = 1000.0;
    const double depth = 0.5;
    const double amplitude = 0.8;

    std::vector<ComplexSample> iq(48000);
    for (std::size_t n = 0; n < iq.size(); ++n) {
        const double modulation =
            amplitude * (1.0 + depth * std::sin(kTwoPi * audioHz * static_cast<double>(n) / fs));
        iq[n] = ComplexSample{static_cast<float>(modulation), 0.0f};
    }

    sdr::AmDemodulator demod(fs, 20.0);
    std::vector<AudioSample> audio;
    demod.process(iq, audio);
    ASSERT_EQ(audio.size(), iq.size());

    const std::span<const AudioSample> tail(audio.begin() + 4800, audio.end());
    // Mean must be ~0 (carrier removed) and the tone amplitude is A*m.
    EXPECT_NEAR(mean(tail), 0.0, 0.01);
    EXPECT_NEAR(toneAmplitude(tail, fs, audioHz), amplitude * depth, 0.02);
}

TEST(AmDemodulator, RejectsInvalidRate) {
    EXPECT_THROW(sdr::AmDemodulator(0.0), std::invalid_argument);
    EXPECT_THROW(sdr::AmDemodulator(48000.0, 30000.0), std::invalid_argument);
}

TEST(FmDemodulator, RecoversInstantaneousFrequencyDeviation) {
    // Tone-modulated FM: instantaneous frequency = df*sin(w_a*t). With the
    // de-emphasis stage disabled the discriminator output must be that
    // waveform normalized by peakDeviation.
    const double fs = 48000.0;
    const double audioHz = 1000.0;
    const double deviation = 3000.0;

    std::vector<ComplexSample> iq(48000);
    double phase = 0.0;
    for (std::size_t n = 0; n < iq.size(); ++n) {
        const double tone = std::sin(kTwoPi * audioHz * static_cast<double>(n) / fs);
        phase += kTwoPi * deviation * tone / fs;
        iq[n] = ComplexSample{static_cast<float>(std::cos(phase)),
                              static_cast<float>(std::sin(phase))};
    }

    sdr::FmDemodulator demod(sdr::FmDemodulator::Config{
        .inputRateHz = fs,
        .peakDeviationHz = deviation,
        .deemphasis = false,
        .deemphasisTauSeconds = 75.0e-6,
    });
    std::vector<AudioSample> audio;
    demod.process(iq, audio);

    ASSERT_GE(audio.size(), iq.size() - 1);
    const std::span<const AudioSample> tail(audio.begin() + 100, audio.end());
    EXPECT_NEAR(mean(tail), 0.0, 0.01);
    EXPECT_NEAR(toneAmplitude(tail, fs, audioHz), 1.0, 0.03);
}

TEST(FmDemodulator, DeemphasisAttenuatesHighAudioFrequencies) {
    const double fs = 192000.0;
    const double tau = 75.0e-6;

    auto measure = [&](double audioHz) {
        std::vector<ComplexSample> iq(192000);
        double phase = 0.0;
        for (std::size_t n = 0; n < iq.size(); ++n) {
            const double tone = std::sin(kTwoPi * audioHz * static_cast<double>(n) / fs);
            phase += kTwoPi * 10000.0 * tone / fs;
            iq[n] = ComplexSample{static_cast<float>(std::cos(phase)),
                                  static_cast<float>(std::sin(phase))};
        }
        sdr::FmDemodulator demod(sdr::FmDemodulator::Config{
            .inputRateHz = fs,
            .peakDeviationHz = 10000.0,
            .deemphasis = true,
            .deemphasisTauSeconds = tau,
        });
        std::vector<AudioSample> audio;
        demod.process(iq, audio);
        const std::span<const AudioSample> tail(audio.begin() + 19200, audio.end());
        return toneAmplitude(tail, fs, audioHz);
    };

    const double low = measure(500.0);
    const double high = measure(5000.0);
    const double expectedRatio =
        1.0 / std::sqrt(1.0 + std::pow(kTwoPi * 5000.0 * tau, 2.0)) /
        (1.0 / std::sqrt(1.0 + std::pow(kTwoPi * 500.0 * tau, 2.0)));

    EXPECT_LT(high, low);
    EXPECT_NEAR(high / low, expectedRatio, 0.1);
}

TEST(FmDemodulator, RejectsInvalidConfig) {
    EXPECT_THROW(sdr::FmDemodulator(sdr::FmDemodulator::Config{.inputRateHz = 0.0}),
                 std::invalid_argument);
    EXPECT_THROW(sdr::FmDemodulator(sdr::FmDemodulator::Config{
                     .inputRateHz = 48000.0, .peakDeviationHz = 0.0}),
                 std::invalid_argument);
}

}  // namespace
