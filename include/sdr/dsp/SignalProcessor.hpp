#pragma once

#include <cstddef>
#include <vector>

#include "sdr/core/Types.hpp"
#include "sdr/dsp/AudioProcessor.hpp"
#include "sdr/dsp/Decimator.hpp"
#include "sdr/dsp/Demodulator.hpp"
#include "sdr/dsp/FrequencyShifter.hpp"

namespace sdr {

/// Complete single-channel receive chain configuration.
struct SignalProcessorConfig {
    DemodMode mode = DemodMode::FM;

    /// Sample rate of the incoming IQ stream (Hz).
    SampleRateHz rfSampleRateHz = 2.048e6;

    /// Offset of the desired carrier relative to the tuned center frequency.
    /// The DSP mixes this component to 0 Hz before channel filtering.
    FrequencyHz channelOffsetHz = 0.0;

    /// RF bandwidth of the channel (Hz), e.g. 200 kHz for broadcast FM and
    /// 10 kHz for AM. The channel decimation factor is derived from this.
    double channelBandwidthHz = 200.0e3;

    /// Requested audio output rate (Hz).
    SampleRateHz audioSampleRateHz = 48000.0;

    /// Audio bandwidth (Hz), e.g. 15 kHz for FM and 5 kHz for AM.
    double audioBandwidthHz = 15.0e3;

    /// FM only: peak deviation used to normalize the discriminator output.
    double fmPeakDeviationHz = 75.0e3;
    /// FM only: apply de-emphasis.
    bool fmDeemphasis = true;
    /// FM only: 75 us (Americas) or 50 us (Europe).
    double fmDeemphasisTauSeconds = 75.0e-6;

    /// Number of taps of each channel-selection FIR stage. 0 selects an
    /// automatic length derived from the stage's transition band.
    std::size_t channelFilterTaps = 0;
    /// Output gain after demodulation.
    double outputGain = 1.0;

    /// Build a sensible default for the given mode and RF rate.
    [[nodiscard]] static SignalProcessorConfig forMode(DemodMode mode, SampleRateHz rfSampleRateHz);
};

/// Full DSP pipeline: frequency translation -> channel FIR -> decimation ->
/// AM/FM demodulation -> audio filtering and rate conversion.
///
/// One instance processes one channel. It is not thread-safe; feed it from a
/// single DSP thread. All stages keep state between blocks.
class SignalProcessor {
public:
    explicit SignalProcessor(SignalProcessorConfig config);

    /// Process a block of IQ samples, appending audio samples to `audioOut`.
    /// `audioOut` is cleared first.
    void process(IqView input, std::vector<AudioSample>& audioOut);

    /// Discard all filter/demodulator state (e.g. after retuning).
    void reset() noexcept;

    [[nodiscard]] const SignalProcessorConfig& config() const noexcept;
    [[nodiscard]] std::size_t channelDecimationFactor() const noexcept;
    [[nodiscard]] SampleRateHz channelRateHz() const noexcept;
    [[nodiscard]] double actualAudioRateHz() const noexcept;

private:
    SignalProcessorConfig config_;
    FrequencyShifter shifter_;
    SampleRateHz channelRateHz_ = 0.0;
    std::size_t totalDecimation_ = 1;
    std::vector<ComplexDecimator> channelStages_;
    AmDemodulator amDemod_;
    FmDemodulator fmDemod_;
    AudioProcessor audio_;
    std::vector<ComplexSample> mixed_;
    std::vector<ComplexSample> stageInput_;
    std::vector<ComplexSample> stageOutput_;
    std::vector<AudioSample> demodulated_;
};

}  // namespace sdr
