// Compile-coverage test for the public umbrella header: a downstream user
// should be able to include <sdr/sdr.hpp> and use the documented API.

#include <gtest/gtest.h>

#include <sdr/sdr.hpp>

TEST(UmbrellaHeader, ExposesCoreDspAndSyntheticSource) {
    sdr::SourceConfig config;
    config.sampleRateHz = 48000.0;

    sdr::SyntheticConfig synthetic;
    synthetic.modulation = sdr::Modulation::AM;
    synthetic.carrierOffsetHz = -12000.0;

    sdr::SyntheticSignalSource source(synthetic);
    source.open(config);
    EXPECT_TRUE(source.isOpen());

    sdr::SignalProcessorConfig processorConfig =
        sdr::SignalProcessorConfig::forMode(sdr::DemodMode::AM, config.sampleRateHz);
    processorConfig.channelOffsetHz = -12000.0;
    sdr::SignalProcessor processor(processorConfig);

    sdr::SpectrumAnalyzer analyzer(
        sdr::SpectrumConfig{.fftSize = 256, .sampleRateHz = config.sampleRateHz});

    std::vector<sdr::ComplexSample> iq(4096);
    source.read(iq);
    analyzer.process(iq);

    std::vector<sdr::AudioSample> audio;
    processor.process(iq, audio);

    EXPECT_EQ(analyzer.binCount(), 256u);
    EXPECT_FALSE(audio.empty());
    EXPECT_NEAR(analyzer.binFrequencyHz(0), -config.sampleRateHz / 2.0, 1e-9);
}
