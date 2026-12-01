#include "sdr/audio/AudioOutput.hpp"

#include <stdexcept>
#include <string>

#ifdef SDR_HAVE_PORTAUDIO
#include <portaudio.h>
#endif

namespace sdr {

struct AudioOutput::Impl {
#ifdef SDR_HAVE_PORTAUDIO
    PaStream* stream = nullptr;
#else
    void* stream = nullptr;
#endif
    SampleRateHz sampleRateHz = 48000.0;
    unsigned framesPerBuffer = 256;
    std::uint64_t framesWritten = 0;
    std::uint64_t underruns = 0;
};

AudioOutput::AudioOutput() : impl_(new Impl()) {}

AudioOutput::~AudioOutput() {
    close();
    delete impl_;
}

#ifdef SDR_HAVE_PORTAUDIO

void AudioOutput::open(SampleRateHz sampleRateHz, unsigned framesPerBuffer) {
    if (sampleRateHz <= 0.0) {
        throw std::invalid_argument("AudioOutput: sampleRateHz must be > 0");
    }
    if (framesPerBuffer == 0) {
        throw std::invalid_argument("AudioOutput: framesPerBuffer must be > 0");
    }
    if (isOpen()) {
        close();
    }

    const PaError initialized = Pa_Initialize();
    if (initialized != paNoError) {
        throw std::runtime_error(std::string("AudioOutput: Pa_Initialize failed: ") +
                                 Pa_GetErrorText(initialized));
    }

    PaStream* stream = nullptr;
    const PaError opened = Pa_OpenDefaultStream(
        &stream, 0, 1, paFloat32, sampleRateHz, framesPerBuffer, nullptr, nullptr);
    if (opened != paNoError) {
        Pa_Terminate();
        throw std::runtime_error(std::string("AudioOutput: Pa_OpenDefaultStream failed: ") +
                                 Pa_GetErrorText(opened));
    }

    const PaError started = Pa_StartStream(stream);
    if (started != paNoError) {
        Pa_CloseStream(stream);
        Pa_Terminate();
        throw std::runtime_error(std::string("AudioOutput: Pa_StartStream failed: ") +
                                 Pa_GetErrorText(started));
    }

    impl_->stream = stream;
    impl_->sampleRateHz = sampleRateHz;
    impl_->framesPerBuffer = framesPerBuffer;
    impl_->framesWritten = 0;
    impl_->underruns = 0;
}

void AudioOutput::close() noexcept {
    if (impl_ == nullptr || impl_->stream == nullptr) {
        return;
    }
    Pa_StopStream(impl_->stream);
    Pa_CloseStream(impl_->stream);
    Pa_Terminate();
    impl_->stream = nullptr;
}

bool AudioOutput::isOpen() const noexcept {
    return impl_ != nullptr && impl_->stream != nullptr;
}

void AudioOutput::write(AudioView samples) {
    if (!isOpen()) {
        throw std::runtime_error("AudioOutput: write() called before open()");
    }
    if (samples.empty()) {
        return;
    }

    const auto* frames = reinterpret_cast<const float*>(samples.data());
    const auto frameCount = static_cast<unsigned long>(samples.size());
    const PaError result = Pa_WriteStream(impl_->stream, frames, frameCount);
    if (result != paNoError && result != paOutputUnderflowed) {
        throw std::runtime_error(std::string("AudioOutput: Pa_WriteStream failed: ") +
                                 Pa_GetErrorText(result));
    }
    if (result == paOutputUnderflowed) {
        ++impl_->underruns;
    }
    impl_->framesWritten += samples.size();
}

SampleRateHz AudioOutput::sampleRateHz() const noexcept {
    return impl_ != nullptr ? impl_->sampleRateHz : 0.0;
}

std::uint64_t AudioOutput::framesWritten() const noexcept {
    return impl_ != nullptr ? impl_->framesWritten : 0;
}

std::uint64_t AudioOutput::underrunCount() const noexcept {
    return impl_ != nullptr ? impl_->underruns : 0;
}

bool AudioOutput::isCompiledIn() noexcept {
    return true;
}

#else  // !SDR_HAVE_PORTAUDIO

void AudioOutput::open(SampleRateHz, unsigned) {
    throw std::runtime_error(
        "AudioOutput: this build has no PortAudio support; rebuild with PortAudio "
        "installed to enable playback (WAV recording works without it)");
}

void AudioOutput::close() noexcept {}

bool AudioOutput::isOpen() const noexcept {
    return false;
}

void AudioOutput::write(AudioView) {
    throw std::runtime_error("AudioOutput: no audio device backend in this build");
}

SampleRateHz AudioOutput::sampleRateHz() const noexcept {
    return 0.0;
}

std::uint64_t AudioOutput::framesWritten() const noexcept {
    return 0;
}

std::uint64_t AudioOutput::underrunCount() const noexcept {
    return 0;
}

bool AudioOutput::isCompiledIn() noexcept {
    return false;
}

#endif

}  // namespace sdr
