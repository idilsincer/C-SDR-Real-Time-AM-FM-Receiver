#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

#include "sdr/core/SourceConfig.hpp"
#include "sdr/core/Types.hpp"

namespace sdr {

/// Abstract producer of complex baseband IQ samples.
///
/// Implementations:
///   - SyntheticSignalSource  (simulation / testing, no hardware)
///   - RTLSDRSource           (librtlsdr, when built with hardware support)
///
/// Contract:
///   * open() validates the configuration and starts sample production.
///   * read() blocks until the whole output span is filled or the source is
///     closed, and returns the number of samples actually written.
///   * close() is idempotent, never throws, and unblocks a pending read().
///   * Errors are reported by throwing std::runtime_error with a message that
///     names the failing operation.
class ISdrSource {
public:
    virtual ~ISdrSource() = default;

    ISdrSource(const ISdrSource&) = delete;
    ISdrSource& operator=(const ISdrSource&) = delete;
    ISdrSource(ISdrSource&&) = delete;
    ISdrSource& operator=(ISdrSource&&) = delete;

    /// Configure and start the source. Throws std::invalid_argument on a bad
    /// configuration, std::runtime_error on hardware failure.
    virtual void open(const SourceConfig& config) = 0;

    /// Stop the source and release all resources. Never throws.
    virtual void close() noexcept = 0;

    [[nodiscard]] virtual bool isOpen() const noexcept = 0;

    /// Fill `out` with IQ samples. Returns the number of samples written,
    /// which is out.size() except when the source is stopped or fails.
    virtual std::size_t read(std::span<ComplexSample> out) = 0;

    [[nodiscard]] virtual SourceConfig config() const = 0;

    /// Short human-readable identifier used in logs and the GUI status line.
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;

protected:
    ISdrSource() = default;
};

}  // namespace sdr