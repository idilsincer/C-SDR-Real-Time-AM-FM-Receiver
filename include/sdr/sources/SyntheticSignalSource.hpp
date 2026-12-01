#pragma once

#include <cstdint>
#include <random>
#include <string>

#include "sdr/core/Types.hpp"
#include "sdr/sources/ISdrSource.hpp"

namespace sdr {

/// Modulation applied to the synthetic carrier.
enum class Modulation {
    /// Unmodulated carrier (CW test tone).
    None,
    /// Standard AM with envelope modulation (DSB-LC / "AM broadcast").
    AM,
    /// Angle modulation: instantaneous frequency deviation (NBFM or WBFM).
    FM,
};

/// Parameters of the simulated RF environment.
///
/// The generator produces baseband IQ whose carrier sits at
/// `carrierOffsetHz` relative to the tuned center frequency of the
/// SourceConfig passed to open(). Time advances at the configured sample
/// rate, so the same downstream DSP pipeline works for synthetic and real
/// samples unchanged.
struct SyntheticConfig {
    Modulation modulation = Modulation::FM;

    /// Frequency of the modulating audio tone (Hz).
    double audioFrequencyHz = 1000.0;

    /// AM only: modulation depth m in [0, 1]; envelope = 1 + m*sin(...).
    double amModulationDepth = 0.5;

    /// FM only: peak frequency deviation (Hz). Broadcast WBFM uses 75 kHz,
    /// narrowband FM typically 2.5-5 kHz.
    double fmPeakDeviationHz = 75.0e3;

    /// Baseband offset of the carrier relative to the tuned frequency (Hz).
    FrequencyHz carrierOffsetHz = -250.0e3;

    /// Carrier amplitude in linear units (1.0 = full scale).
    double amplitude = 0.5;

    /// Standard deviation of the additive white Gaussian noise, per I and Q
    /// component, in linear units. 0 disables the noise.
    double noiseStdDev = 0.0;

    /// Seed of the noise generator; identical seeds give identical output,
    /// which makes tests reproducible.
    std::uint32_t seed = 2024u;
};

/// Deterministic synthetic IQ source used for simulation and unit tests.
///
/// Phase is continuous across read() calls, and the noise stream is
/// reproducible for a given seed. reset() restarts generation from the
/// initial state.
class SyntheticSignalSource final : public ISdrSource {
public:
    explicit SyntheticSignalSource(SyntheticConfig synthetic = {});

    void open(const SourceConfig& config) override;
    void close() noexcept override;
    [[nodiscard]] bool isOpen() const noexcept override;
    std::size_t read(std::span<ComplexSample> out) override;
    [[nodiscard]] SourceConfig config() const override;
    [[nodiscard]] std::string_view name() const noexcept override;

    [[nodiscard]] const SyntheticConfig& syntheticConfig() const noexcept;

    /// Restart generation at n = 0 with the original phase and noise state.
    void reset();

    [[nodiscard]] std::uint64_t samplesGenerated() const noexcept;

private:
    SyntheticConfig synthetic_;
    SourceConfig config_{};
    bool isOpen_ = false;

    // Continuous phase state (radians).
    double carrierPhase_ = 0.0;
    double audioPhase_ = 0.0;
    std::uint64_t samplesGenerated_ = 0;

    std::mt19937 noiseEngine_{};
    std::normal_distribution<double> noiseDist_{0.0, 1.0};
};

}  // namespace sdr