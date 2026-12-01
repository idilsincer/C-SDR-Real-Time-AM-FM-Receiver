#pragma once

#include <cstdint>
#include <fstream>
#include <string>
#include <string_view>

#include "sdr/core/Types.hpp"

namespace sdr {

/// Minimal streaming writer for 16-bit little-endian mono/stereo PCM WAV.
///
/// Useful for hardware-free verification (and for recording reception):
/// the audio pipeline can be dumped to a file without an audio device.
class WavWriter {
public:
    /// Open `path` for writing. `sampleRateHz` must be positive and the
    /// channel count 1 or 2. Throws std::runtime_error on I/O failure.
    WavWriter(std::string path, SampleRateHz sampleRateHz, int channels = 1);
    ~WavWriter();

    WavWriter(const WavWriter&) = delete;
    WavWriter& operator=(const WavWriter&) = delete;

    /// Append interleaved float samples in [-1, 1]. Values outside the range
    /// are clipped. Throws std::runtime_error on I/O failure.
    void write(AudioView samples);

    /// Flush buffered audio and patch the RIFF sizes. Idempotent.
    void close();

    [[nodiscard]] bool isOpen() const noexcept;
    [[nodiscard]] std::uint64_t framesWritten() const noexcept;
    [[nodiscard]] const std::string& path() const noexcept;

private:
    void writeHeader();
    void patchSizes();

    std::string path_;
    std::ofstream file_;
    SampleRateHz sampleRateHz_ = 48000.0;
    int channels_ = 1;
    std::uint64_t framesWritten_ = 0;
    bool open_ = false;
};

}  // namespace sdr
