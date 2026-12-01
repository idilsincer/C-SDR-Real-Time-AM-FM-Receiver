#pragma once

#include <string>

#include "sdr/core/Types.hpp"

namespace sdr {

/// Radio-frequency configuration shared by every signal source.
///
/// `centerFrequencyHz` is the frequency the receiver is tuned to: a signal at
/// that frequency appears at 0 Hz in the baseband IQ stream. `sampleRateHz`
/// sets the captured bandwidth; the displayed spectrum spans
/// [center - sampleRate/2, center + sampleRate/2).
struct SourceConfig {
    FrequencyHz centerFrequencyHz = 100.0e6;
    SampleRateHz sampleRateHz = 2.048e6;
    /// Receiver gain in dB. The RTL-SDR quantizes this to the tuner's valid
    /// steps; 0 selects minimum gain when automatic gain control is disabled.
    double gainDb = 0.0;
    /// Enable the tuner's automatic gain control (hardware sources only).
    bool automaticGain = true;

    [[nodiscard]] std::string describe() const;
};

}  // namespace sdr