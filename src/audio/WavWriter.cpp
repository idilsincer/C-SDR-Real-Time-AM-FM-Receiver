#include "sdr/audio/WavWriter.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace sdr {
namespace {

void writeU16(std::ofstream& out, std::uint16_t value) {
    const char bytes[2] = {static_cast<char>(value & 0xFF),
                           static_cast<char>((value >> 8) & 0xFF)};
    out.write(bytes, 2);
}

void writeU32(std::ofstream& out, std::uint32_t value) {
    const char bytes[4] = {static_cast<char>(value & 0xFF),
                           static_cast<char>((value >> 8) & 0xFF),
                           static_cast<char>((value >> 16) & 0xFF),
                           static_cast<char>((value >> 24) & 0xFF)};
    out.write(bytes, 4);
}

}  // namespace

WavWriter::WavWriter(std::string path, SampleRateHz sampleRateHz, int channels)
    : path_(std::move(path)), sampleRateHz_(sampleRateHz), channels_(channels) {
    if (sampleRateHz_ <= 0.0) {
        throw std::invalid_argument("WavWriter: sampleRateHz must be > 0");
    }
    if (channels_ != 1 && channels_ != 2) {
        throw std::invalid_argument("WavWriter: channels must be 1 or 2");
    }

    file_.open(path_, std::ios::binary | std::ios::trunc);
    if (!file_) {
        throw std::runtime_error("WavWriter: cannot open '" + path_ + "' for writing");
    }
    open_ = true;
    writeHeader();
}

WavWriter::~WavWriter() {
    try {
        close();
    } catch (...) {
        // Destructors must not throw; a failed flush is lost with the file.
    }
}

void WavWriter::writeHeader() {
    const auto rate = static_cast<std::uint32_t>(std::lround(sampleRateHz_));
    const auto blockAlign = static_cast<std::uint16_t>(channels_ * 2);
    const auto byteRate = rate * blockAlign;

    file_.write("RIFF", 4);
    writeU32(file_, 36);  // patched by close()
    file_.write("WAVE", 4);
    file_.write("fmt ", 4);
    writeU32(file_, 16);             // PCM fmt chunk size
    writeU16(file_, 1);              // PCM
    writeU16(file_, static_cast<std::uint16_t>(channels_));
    writeU32(file_, rate);
    writeU32(file_, byteRate);
    writeU16(file_, blockAlign);
    writeU16(file_, 16);             // bits per sample
    file_.write("data", 4);
    writeU32(file_, 0);              // patched by close()

    if (!file_) {
        throw std::runtime_error("WavWriter: failed to write header to '" + path_ + "'");
    }
}

void WavWriter::write(AudioView samples) {
    if (!open_) {
        throw std::runtime_error("WavWriter: write() on a closed file");
    }
    if (samples.size() % static_cast<std::size_t>(channels_) != 0) {
        throw std::invalid_argument(
            "WavWriter: sample count must be a multiple of the channel count");
    }

    std::vector<std::int16_t> pcm(samples.size());
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const float clamped = std::clamp(samples[i], -1.0f, 1.0f);
        pcm[i] = static_cast<std::int16_t>(std::lround(clamped * 32767.0f));
    }

    const auto bytes = static_cast<std::streamsize>(pcm.size() * sizeof(std::int16_t));
    file_.write(reinterpret_cast<const char*>(pcm.data()), bytes);
    if (!file_) {
        throw std::runtime_error("WavWriter: failed to write audio to '" + path_ + "'");
    }
    framesWritten_ += samples.size() / static_cast<std::size_t>(channels_);
}

void WavWriter::patchSizes() {
    const auto dataBytes = static_cast<std::uint32_t>(
        (framesWritten_ * static_cast<std::uint64_t>(channels_) * 2ull) & 0xFFFFFFFFull);

    file_.seekp(4, std::ios::beg);
    writeU32(file_, dataBytes + 36);
    file_.seekp(40, std::ios::beg);
    writeU32(file_, dataBytes);
    file_.seekp(0, std::ios::end);
}

void WavWriter::close() {
    if (!open_) {
        return;
    }
    file_.flush();
    patchSizes();
    file_.close();
    open_ = false;
}

bool WavWriter::isOpen() const noexcept {
    return open_;
}

std::uint64_t WavWriter::framesWritten() const noexcept {
    return framesWritten_;
}

const std::string& WavWriter::path() const noexcept {
    return path_;
}

}  // namespace sdr
