#pragma once

#include <cstdint>
#include <string>

#include "sdr/core/Types.hpp"

namespace sdr {

/// Blocking float audio output backed by PortAudio.
///
/// When the project is built without PortAudio, open() throws
/// std::runtime_error with an explanatory message; the rest of the receiver
/// (WAV recording, spectrum display) keeps working.
class AudioOutput {
public:
    AudioOutput();
    ~AudioOutput();

    AudioOutput(const AudioOutput&) = delete;
    AudioOutput& operator=(const AudioOutput&) = delete;

    /// Open the default output device. Throws std::runtime_error on failure.
    void open(SampleRateHz sampleRateHz, unsigned framesPerBuffer = 256);

    /// Stop and close the stream. Idempotent and never throws.
    void close() noexcept;

    [[nodiscard]] bool isOpen() const noexcept;

    /// Write mono float samples, blocking until the device has consumed them.
    /// Throws std::runtime_error if the stream is not open.
    void write(AudioView samples);

    [[nodiscard]] SampleRateHz sampleRateHz() const noexcept;
    [[nodiscard]] std::uint64_t framesWritten() const noexcept;
    [[nodiscard]] std::uint64_t underrunCount() const noexcept;

    /// True when the library was compiled with PortAudio support.
    [[nodiscard]] static bool isCompiledIn() noexcept;

private:
    struct Impl;
    Impl* impl_ = nullptr;
};

}  // namespace sdr
