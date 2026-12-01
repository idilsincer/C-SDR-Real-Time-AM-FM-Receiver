#pragma once

#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

#include "sdr/core/Types.hpp"

namespace sdrtest {

using sdr::AudioSample;
using sdr::AudioView;
using sdr::ComplexSample;
using sdr::kTwoPi;

inline std::vector<ComplexSample> complexTone(std::size_t count, double fs, double frequencyHz,
                                              double amplitude = 1.0, double phase0 = 0.0) {
    std::vector<ComplexSample> out(count);
    for (std::size_t n = 0; n < count; ++n) {
        const double phase = kTwoPi * frequencyHz * static_cast<double>(n) / fs + phase0;
        out[n] = ComplexSample{static_cast<float>(amplitude * std::cos(phase)),
                               static_cast<float>(amplitude * std::sin(phase))};
    }
    return out;
}

inline std::vector<AudioSample> realTone(std::size_t count, double fs, double frequencyHz,
                                         double amplitude = 1.0, double phase0 = 0.0) {
    std::vector<AudioSample> out(count);
    for (std::size_t n = 0; n < count; ++n) {
        const double phase = kTwoPi * frequencyHz * static_cast<double>(n) / fs + phase0;
        out[n] = static_cast<AudioSample>(amplitude * std::sin(phase));
    }
    return out;
}

/// Single-bin DFT amplitude estimate (Goertzel). Returns the peak amplitude
/// of a sinusoid at `frequencyHz`.
inline double toneAmplitude(AudioView signal, double fs, double frequencyHz) {
    if (signal.empty()) {
        return 0.0;
    }
    const double omega = kTwoPi * frequencyHz / fs;
    const double coefficient = 2.0 * std::cos(omega);
    double s1 = 0.0;
    double s2 = 0.0;
    for (const AudioSample sample : signal) {
        const double s0 = static_cast<double>(sample) + coefficient * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    const double power = s1 * s1 + s2 * s2 - coefficient * s1 * s2;
    return 2.0 * std::sqrt(std::max(power, 0.0)) / static_cast<double>(signal.size());
}

inline double rms(AudioView signal) {
    if (signal.empty()) {
        return 0.0;
    }
    double sum = 0.0;
    for (const AudioSample sample : signal) {
        sum += static_cast<double>(sample) * static_cast<double>(sample);
    }
    return std::sqrt(sum / static_cast<double>(signal.size()));
}

inline double mean(AudioView signal) {
    if (signal.empty()) {
        return 0.0;
    }
    double sum = 0.0;
    for (const AudioSample sample : signal) {
        sum += static_cast<double>(sample);
    }
    return sum / static_cast<double>(signal.size());
}

/// Counts upward zero crossings; for a sinusoid this is the frequency in Hz
/// when the observation window is one second.
inline std::size_t upwardZeroCrossings(AudioView signal) {
    std::size_t count = 0;
    for (std::size_t i = 1; i < signal.size(); ++i) {
        if (signal[i - 1] <= 0.0f && signal[i] > 0.0f) {
            ++count;
        }
    }
    return count;
}

}  // namespace sdrtest
