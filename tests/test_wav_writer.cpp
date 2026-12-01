// Tests for the WAV recorder: header fields, sample round-trip and clipping.

#include <gtest/gtest.h>

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "TestDsp.hpp"
#include "sdr/audio/WavWriter.hpp"

namespace {

using namespace sdrtest;

std::string tempPath(const std::string& name) {
    return (std::filesystem::temp_directory_path() / ("sdr_test_" + name + ".wav")).string();
}

std::uint32_t readLe32(const std::vector<char>& data, std::size_t offset) {
    return static_cast<std::uint32_t>(static_cast<unsigned char>(data[offset])) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(data[offset + 1])) << 8) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(data[offset + 2])) << 16) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(data[offset + 3])) << 24);
}

std::vector<char> readFile(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    return std::vector<char>(std::istreambuf_iterator<char>(file),
                             std::istreambuf_iterator<char>());
}

TEST(WavWriter, WritesValidHeaderAndSamples) {
    const std::string path = tempPath("header");
    std::remove(path.c_str());

    {
        sdr::WavWriter writer(path, 48000.0, 1);
        const std::vector<AudioSample> audio{0.0f, 0.5f, -0.5f, 1.0f, -1.0f};
        writer.write(audio);
        EXPECT_EQ(writer.framesWritten(), 5u);
        writer.close();
        EXPECT_FALSE(writer.isOpen());
    }

    const auto data = readFile(path);
    ASSERT_GE(data.size(), 44u);
    EXPECT_EQ(std::string(data.data(), 4), "RIFF");
    EXPECT_EQ(std::string(data.data() + 8, 4), "WAVE");
    EXPECT_EQ(std::string(data.data() + 12, 4), "fmt ");
    EXPECT_EQ(readLe32(data, 16), 16u);
    EXPECT_EQ(readLe32(data, 24), 48000u);       // sample rate
    EXPECT_EQ(readLe32(data, 28), 96000u);       // byte rate (mono 16-bit)
    EXPECT_EQ(readLe32(data, 40), 10u);          // 5 frames * 2 bytes
    EXPECT_EQ(readLe32(data, 4), 36u + 10u);     // RIFF size

    EXPECT_EQ(std::string(data.data() + 36, 4), "data");

    auto readSample = [&](std::size_t index) {
        const auto offset = 44 + index * 2;
        return static_cast<std::int16_t>(
            static_cast<std::uint16_t>(static_cast<unsigned char>(data[offset])) |
            (static_cast<std::uint16_t>(static_cast<unsigned char>(data[offset + 1])) << 8));
    };
    EXPECT_EQ(readSample(0), 0);
    EXPECT_NEAR(readSample(1), 16384, 2);    // 0.5 * 32767
    EXPECT_NEAR(readSample(2), -16384, 2);
    EXPECT_EQ(readSample(3), 32767);
    EXPECT_EQ(readSample(4), -32767);
}

TEST(WavWriter, ClipsOutOfRangeSamples) {
    const std::string path = tempPath("clip");
    std::remove(path.c_str());

    sdr::WavWriter writer(path, 48000.0, 1);
    const std::vector<AudioSample> audio{5.0f, -5.0f};
    writer.write(audio);
    writer.close();

    const auto data = readFile(path);
    ASSERT_EQ(data.size(), 44u + 4u);
    const auto sample0 = static_cast<std::int16_t>(
        static_cast<std::uint16_t>(static_cast<unsigned char>(data[44])) |
        (static_cast<std::uint16_t>(static_cast<unsigned char>(data[45])) << 8));
    const auto sample1 = static_cast<std::int16_t>(
        static_cast<std::uint16_t>(static_cast<unsigned char>(data[46])) |
        (static_cast<std::uint16_t>(static_cast<unsigned char>(data[47])) << 8));
    EXPECT_EQ(sample0, 32767);
    EXPECT_EQ(sample1, -32767);
}

TEST(WavWriter, SupportsStereoInterleaving) {
    const std::string path = tempPath("stereo");
    std::remove(path.c_str());

    sdr::WavWriter writer(path, 44100.0, 2);
    const std::vector<AudioSample> audio{0.1f, -0.1f, 0.2f, -0.2f};
    writer.write(audio);
    EXPECT_EQ(writer.framesWritten(), 2u);
    writer.close();

    const auto data = readFile(path);
    ASSERT_EQ(data.size(), 44u + 8u);
    EXPECT_EQ(readLe32(data, 24), 44100u);
}

TEST(WavWriter, RejectsInvalidArguments) {
    EXPECT_THROW(sdr::WavWriter(tempPath("bad_rate"), 0.0), std::invalid_argument);
    EXPECT_THROW(sdr::WavWriter(tempPath("bad_channels"), 48000.0, 3), std::invalid_argument);
    EXPECT_THROW(
        sdr::WavWriter("/nonexistent-directory/does/not/exist/file.wav", 48000.0),
        std::runtime_error);
}

TEST(WavWriter, RejectsPartialFrameWrite) {
    sdr::WavWriter writer(tempPath("partial"), 48000.0, 2);
    const std::vector<AudioSample> odd{0.1f, 0.2f, 0.3f};
    EXPECT_THROW(writer.write(odd), std::invalid_argument);
}

}  // namespace
