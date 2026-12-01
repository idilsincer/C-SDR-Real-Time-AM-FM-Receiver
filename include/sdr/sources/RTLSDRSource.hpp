#pragma once

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "sdr/core/Types.hpp"
#include "sdr/sources/ISdrSource.hpp"

namespace sdr {

/// RTL-SDR (RTL2832U + R820T) IQ source backed by librtlsdr.
///
/// Samples are acquired asynchronously on a driver thread, converted from
/// unsigned 8-bit CU8 to complex float in [-1, 1), and buffered until read().
/// close() cancels the driver callback and unblocks any pending read().
///
/// The class is only linked when librtlsdr is found at configure time
/// (SDR_HAVE_RTLSDR); otherwise constructing it is not possible because the
/// translation unit is not built. Use `sdr-receiver --list` to enumerate
/// devices.
class RTLSDRSource final : public ISdrSource {
public:
    /// One enumerated device.
    struct DeviceInfo {
        std::uint32_t index = 0;
        std::string name;
        std::string manufacturer;
        std::string product;
        std::string serial;
    };

    RTLSDRSource();
    ~RTLSDRSource() override;

    /// Enumerate attached RTL-SDR devices without opening one.
    [[nodiscard]] static std::vector<DeviceInfo> listDevices();

    /// `deviceIndex` selects among multiple dongles.
    explicit RTLSDRSource(std::uint32_t deviceIndex);

    void open(const SourceConfig& config) override;
    void close() noexcept override;
    [[nodiscard]] bool isOpen() const noexcept override;
    std::size_t read(std::span<ComplexSample> out) override;
    [[nodiscard]] SourceConfig config() const override;
    [[nodiscard]] std::string_view name() const noexcept override;

    /// Number of IQ samples discarded because the ring buffer overflowed.
    /// Non-zero values indicate the host could not keep up with the dongle.
    [[nodiscard]] std::uint64_t droppedSamples() const noexcept;

private:
    static void callback(unsigned char* buffer, std::uint32_t length, void* context);

    std::uint32_t deviceIndex_ = 0;
    SourceConfig config_{};
    bool open_ = false;

    void* device_ = nullptr;  // rtlsdr_dev_t*
    std::thread reader_;
    mutable std::mutex mutex_;
    std::condition_variable dataReady_;
    std::vector<ComplexSample> ring_;
    std::size_t readIndex_ = 0;
    std::size_t writeIndex_ = 0;
    std::size_t count_ = 0;
    bool stopping_ = false;
    std::uint64_t droppedSamples_ = 0;
};

}  // namespace sdr
