#include "sdr/sources/RTLSDRSource.hpp"

#include <rtl-sdr.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

namespace sdr {
namespace {

constexpr double kMinSampleRateHz = 225001.0;
constexpr double kMaxSampleRateHz = 3200000.0;
constexpr std::size_t kRingCapacity = 4u * 1024u * 1024u;

std::string deviceString(const char* value) {
    return value != nullptr ? std::string(value) : std::string();
}

}  // namespace

RTLSDRSource::RTLSDRSource() = default;

RTLSDRSource::RTLSDRSource(std::uint32_t deviceIndex) : deviceIndex_(deviceIndex) {}

RTLSDRSource::~RTLSDRSource() {
    close();
}

std::vector<RTLSDRSource::DeviceInfo> RTLSDRSource::listDevices() {
    std::vector<DeviceInfo> devices;
    const std::uint32_t count = rtlsdr_get_device_count();
    for (std::uint32_t i = 0; i < count; ++i) {
        DeviceInfo info;
        info.index = i;
        info.name = deviceString(rtlsdr_get_device_name(i));

        char manufacturer[256] = {};
        char product[256] = {};
        char serial[256] = {};
        if (rtlsdr_get_device_usb_strings(i, manufacturer, product, serial) == 0) {
            info.manufacturer = deviceString(manufacturer);
            info.product = deviceString(product);
            info.serial = deviceString(serial);
        }
        devices.push_back(std::move(info));
    }
    return devices;
}

void RTLSDRSource::open(const SourceConfig& config) {
    if (open_) {
        close();
    }
    if (config.sampleRateHz < kMinSampleRateHz || config.sampleRateHz > kMaxSampleRateHz) {
        throw std::invalid_argument(
            "RTLSDRSource: sampleRateHz must lie in [225001, 3200000], got " +
            std::to_string(config.sampleRateHz));
    }
    if (config.centerFrequencyHz <= 0.0) {
        throw std::invalid_argument("RTLSDRSource: centerFrequencyHz must be > 0");
    }

    rtlsdr_dev_t* device = nullptr;
    int status = rtlsdr_open(&device, deviceIndex_);
    if (status != 0 || device == nullptr) {
        throw std::runtime_error("RTLSDRSource: rtlsdr_open failed for device " +
                                 std::to_string(deviceIndex_));
    }

    auto fail = [&](const std::string& operation, int code) {
        rtlsdr_close(device);
        throw std::runtime_error("RTLSDRSource: " + operation + " failed (code " +
                                 std::to_string(code) + ")");
    };

    if ((status = rtlsdr_set_sample_rate(device,
                                         static_cast<std::uint32_t>(config.sampleRateHz))) != 0) {
        fail("rtlsdr_set_sample_rate", status);
    }
    if ((status = rtlsdr_set_center_freq(
             device, static_cast<std::uint32_t>(config.centerFrequencyHz))) != 0) {
        fail("rtlsdr_set_center_freq", status);
    }

    if (config.automaticGain) {
        if ((status = rtlsdr_set_tuner_gain_mode(device, 0)) != 0) {
            fail("rtlsdr_set_tuner_gain_mode(AGC)", status);
        }
    } else {
        if ((status = rtlsdr_set_tuner_gain_mode(device, 1)) != 0) {
            fail("rtlsdr_set_tuner_gain_mode(manual)", status);
        }
        rtlsdr_set_tuner_gain(device, static_cast<int>(std::lround(config.gainDb * 10.0)));
    }

    if ((status = rtlsdr_reset_buffer(device)) != 0) {
        fail("rtlsdr_reset_buffer", status);
    }

    device_ = device;
    config_ = config;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ring_.assign(kRingCapacity, ComplexSample{0.0f, 0.0f});
        readIndex_ = 0;
        writeIndex_ = 0;
        count_ = 0;
        droppedSamples_ = 0;
        stopping_ = false;
    }
    open_ = true;

    reader_ = std::thread([this] {
        auto* dev = static_cast<rtlsdr_dev_t*>(device_);
        rtlsdr_read_async(dev, &RTLSDRSource::callback, this, 0, 0);
    });
}

void RTLSDRSource::close() noexcept {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!open_ && !reader_.joinable()) {
            return;
        }
        stopping_ = true;
    }
    dataReady_.notify_all();

    if (device_ != nullptr) {
        rtlsdr_cancel_async(static_cast<rtlsdr_dev_t*>(device_));
    }
    if (reader_.joinable()) {
        reader_.join();
    }
    if (device_ != nullptr) {
        rtlsdr_close(static_cast<rtlsdr_dev_t*>(device_));
        device_ = nullptr;
    }
    open_ = false;
    dataReady_.notify_all();
}

bool RTLSDRSource::isOpen() const noexcept {
    return open_;
}

void RTLSDRSource::callback(unsigned char* buffer, std::uint32_t length, void* context) {
    auto* self = static_cast<RTLSDRSource*>(context);
    const std::uint32_t samples = length / 2;

    std::lock_guard<std::mutex> lock(self->mutex_);
    for (std::uint32_t i = 0; i < samples; ++i) {
        if (self->count_ == self->ring_.size()) {
            ++self->droppedSamples_;
            continue;
        }
        // CU8 is unsigned 8-bit offset-binary; map 127.5 -> 0 and scale to
        // approximately [-1, 1).
        const float inPhase = (static_cast<float>(buffer[2 * i]) - 127.5f) / 127.5f;
        const float quadrature = (static_cast<float>(buffer[2 * i + 1]) - 127.5f) / 127.5f;
        self->ring_[self->writeIndex_] = ComplexSample{inPhase, quadrature};
        self->writeIndex_ = (self->writeIndex_ + 1) % self->ring_.size();
        ++self->count_;
    }
    self->dataReady_.notify_one();
}

std::size_t RTLSDRSource::read(std::span<ComplexSample> out) {
    if (!open_) {
        throw std::runtime_error("RTLSDRSource: read() called before open()");
    }

    std::unique_lock<std::mutex> lock(mutex_);
    std::size_t written = 0;

    while (written < out.size()) {
        dataReady_.wait(lock, [this] { return count_ > 0 || stopping_; });

        if (count_ == 0) {
            break;  // stopping
        }

        const std::size_t available = count_;
        const std::size_t wanted = out.size() - written;
        const std::size_t chunk = std::min(available, wanted);

        for (std::size_t i = 0; i < chunk; ++i) {
            out[written + i] = ring_[readIndex_];
            readIndex_ = (readIndex_ + 1) % ring_.size();
        }
        count_ -= chunk;
        written += chunk;
    }

    return written;
}

SourceConfig RTLSDRSource::config() const {
    return config_;
}

std::string_view RTLSDRSource::name() const noexcept {
    return "RTLSDRSource";
}

std::uint64_t RTLSDRSource::droppedSamples() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    return droppedSamples_;
}

}  // namespace sdr
