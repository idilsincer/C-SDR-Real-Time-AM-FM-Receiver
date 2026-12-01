#pragma once

#include <complex>
#include <cstddef>
#include <numbers>
#include <span>
#include <vector>

namespace sdr {

/// One complex baseband (IQ) sample.
///
/// The receiver represents all RF data as complex-valued baseband samples
///   x[n] = I[n] + j*Q[n]
/// in linear units where 1.0 nominally corresponds to ADC full scale.
/// Values are *relative*, not calibrated to any absolute power level.
using ComplexSample = std::complex<float>;

/// Contiguous, owning storage for blocks of IQ samples.
using IqBuffer = std::vector<ComplexSample>;

/// Non-owning, read-only view of a block of IQ samples.
using IqView = std::span<const ComplexSample>;

/// One demodulated audio sample, normalized so 1.0 is full scale.
using AudioSample = float;

/// Contiguous, owning storage for blocks of audio samples.
using AudioBuffer = std::vector<AudioSample>;

/// Non-owning, read-only view of a block of audio samples.
using AudioView = std::span<const AudioSample>;

/// A sample rate in samples per second (Hz).
using SampleRateHz = double;

/// A radio frequency in Hz.
using FrequencyHz = double;

/// A power level in decibels relative to full scale (dBFS-like, *not* dBm).
using PowerDb = double;

inline constexpr double kPi = std::numbers::pi_v<double>;
inline constexpr double kTwoPi = 2.0 * kPi;

}  // namespace sdr