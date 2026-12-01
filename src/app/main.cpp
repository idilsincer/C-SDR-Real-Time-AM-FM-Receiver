#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "sdr/audio/AudioOutput.hpp"
#include "sdr/audio/WavWriter.hpp"
#include "sdr/core/SourceConfig.hpp"
#include "sdr/core/Types.hpp"
#include "sdr/dsp/SignalProcessor.hpp"
#include "sdr/dsp/SpectrumAnalyzer.hpp"
#include "sdr/sources/SyntheticSignalSource.hpp"

#ifdef SDR_HAVE_RTLSDR
#include "sdr/sources/RTLSDRSource.hpp"
#endif

namespace {

std::atomic<bool> gStopRequested{false};

void handleSignal(int) {
    gStopRequested = true;
}

struct Options {
    std::string source = "synthetic";
    std::string mode = "fm";
    double frequencyHz = 100.0e6;
    double sampleRateHz = 2.048e6;
    double offsetHz = 0.0;
    bool offsetExplicit = false;
    double durationSeconds = 5.0;
    double audioFrequencyHz = 1000.0;
    double fmDeviationHz = 75.0e3;
    double noiseStdDev = 0.0;
    double gainDb = 0.0;
    bool automaticGain = true;
    int deviceIndex = 0;
    double channelBandwidthHz = 0.0;
    double audioBandwidthHz = 0.0;
    std::size_t fftSize = 2048;
    std::string wavPath;
    bool play = false;
    bool spectrum = false;
    bool listDevices = false;
    bool help = false;
    bool version = false;
};

#ifndef SDR_VERSION_STRING
#define SDR_VERSION_STRING "unknown"
#endif

void printUsage(const char* program) {
    std::cout
        << "Real-time AM/FM SDR receiver " << SDR_VERSION_STRING << "\n\n"
        << "Usage: " << program << " [options]\n\n"
        << "Sources\n"
        << "  --source synthetic|rtl   sample source (default: synthetic)\n"
        << "  --list                   list RTL-SDR devices and exit\n"
        << "  --device N               RTL-SDR device index (default: 0)\n\n"
        << "Tuning\n"
        << "  --mode am|fm             demodulation mode (default: fm)\n"
        << "  --freq MHz               center frequency (default: 100.0)\n"
        << "  --rate MSPS              sample rate (default: 2.048)\n"
        << "  --offset kHz             carrier offset within the captured band\n"
        << "                           (default: -250 kHz FM, -50 kHz AM)\n"
        << "  --bandwidth kHz          RF channel bandwidth override\n"
        << "  --audio-bandwidth kHz    audio low-pass cutoff override\n"
        << "  --deviation kHz          FM peak deviation (default: 75)\n\n"
        << "Synthetic signal\n"
        << "  --audio-freq Hz          modulating tone (default: 1000)\n"
        << "  --noise STDDEV           AWGN per I/Q component (default: 0)\n"
        << "  --gain-db DB             RTL-SDR tuner gain (default: AGC)\n"
        << "  --agc / --no-agc         enable/disable RTL-SDR AGC\n\n"
        << "Output\n"
        << "  --duration SECONDS       run time, 0 = until Ctrl-C (default: 5)\n"
        << "  --wav FILE               record demodulated audio to a WAV file\n"
        << "  --play                   play audio through PortAudio\n"
        << "  --spectrum               print a live ASCII spectrum\n"
        << "  --fft N                  FFT size for the spectrum display (default: 2048)\n"
        << "  --version                show the version and exit\n"
        << "  --help                   show this help\n\n"
        << "Examples\n"
        << "  " << program << " --source synthetic --mode fm --duration 5 --wav fm.wav\n"
        << "  " << program << " --source rtl --freq 100.1 --mode fm --play --spectrum\n"
        << "  " << program << " --source rtl --freq 0.999 --mode am --play\n";
}

double parseDouble(const std::string& name, const std::string& value) {
    try {
        std::size_t consumed = 0;
        const double parsed = std::stod(value, &consumed);
        if (consumed != value.size()) {
            throw std::invalid_argument("trailing characters");
        }
        return parsed;
    } catch (const std::exception&) {
        throw std::invalid_argument("invalid value for " + name + ": '" + value + "'");
    }
}

std::size_t parseSize(const std::string& name, const std::string& value) {
    try {
        std::size_t consumed = 0;
        const auto parsed = std::stoull(value, &consumed);
        if (consumed != value.size()) {
            throw std::invalid_argument("trailing characters");
        }
        return static_cast<std::size_t>(parsed);
    } catch (const std::exception&) {
        throw std::invalid_argument("invalid value for " + name + ": '" + value + "'");
    }
}

Options parseOptions(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto requireNext = [&](const std::string& name) -> std::string {
            if (i + 1 >= argc) {
                throw std::invalid_argument("missing value for " + name);
            }
            return argv[++i];
        };

        if (arg == "--help" || arg == "-h") {
            options.help = true;
        } else if (arg == "--version" || arg == "-V") {
            options.version = true;
        } else if (arg == "--list") {
            options.listDevices = true;
        } else if (arg == "--source") {
            options.source = requireNext(arg);
        } else if (arg == "--mode") {
            options.mode = requireNext(arg);
        } else if (arg == "--freq") {
            options.frequencyHz = parseDouble(arg, requireNext(arg)) * 1.0e6;
        } else if (arg == "--rate") {
            options.sampleRateHz = parseDouble(arg, requireNext(arg)) * 1.0e6;
        } else if (arg == "--offset") {
            options.offsetHz = parseDouble(arg, requireNext(arg)) * 1.0e3;
            options.offsetExplicit = true;
        } else if (arg == "--bandwidth") {
            options.channelBandwidthHz = parseDouble(arg, requireNext(arg)) * 1.0e3;
        } else if (arg == "--audio-bandwidth") {
            options.audioBandwidthHz = parseDouble(arg, requireNext(arg)) * 1.0e3;
        } else if (arg == "--duration") {
            options.durationSeconds = parseDouble(arg, requireNext(arg));
        } else if (arg == "--audio-freq") {
            options.audioFrequencyHz = parseDouble(arg, requireNext(arg));
        } else if (arg == "--deviation") {
            options.fmDeviationHz = parseDouble(arg, requireNext(arg)) * 1.0e3;
        } else if (arg == "--noise") {
            options.noiseStdDev = parseDouble(arg, requireNext(arg));
        } else if (arg == "--gain-db") {
            options.gainDb = parseDouble(arg, requireNext(arg));
            options.automaticGain = false;
        } else if (arg == "--agc") {
            options.automaticGain = true;
        } else if (arg == "--no-agc") {
            options.automaticGain = false;
        } else if (arg == "--device") {
            options.deviceIndex = static_cast<int>(parseSize(arg, requireNext(arg)));
        } else if (arg == "--fft") {
            options.fftSize = parseSize(arg, requireNext(arg));
        } else if (arg == "--wav") {
            options.wavPath = requireNext(arg);
        } else if (arg == "--play") {
            options.play = true;
        } else if (arg == "--spectrum") {
            options.spectrum = true;
        } else {
            throw std::invalid_argument("unknown option: " + arg);
        }
    }
    return options;
}

sdr::DemodMode modeFromString(const std::string& mode) {
    if (mode == "am" || mode == "AM") {
        return sdr::DemodMode::AM;
    }
    if (mode == "fm" || mode == "FM") {
        return sdr::DemodMode::FM;
    }
    throw std::invalid_argument("--mode must be 'am' or 'fm'");
}

std::string formatHz(double hz) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(3) << hz / 1.0e6 << " MHz";
    return out.str();
}

void printSpectrum(const sdr::SpectrumAnalyzer& analyzer, double centerHz) {
    const auto powers = analyzer.powerDb();
    if (powers.empty()) {
        return;
    }

    double maxDb = -1.0e9;
    double minDb = 1.0e9;
    for (const float value : powers) {
        maxDb = std::max(maxDb, static_cast<double>(value));
        minDb = std::min(minDb, static_cast<double>(value));
    }
    minDb = std::max(minDb, maxDb - 80.0);

    constexpr int kColumns = 64;
    const std::size_t bins = powers.size();
    std::string line;
    line.reserve(kColumns);

    for (int c = 0; c < kColumns; ++c) {
        const auto begin = static_cast<std::size_t>(
            static_cast<double>(c) * static_cast<double>(bins) / kColumns);
        const auto end = static_cast<std::size_t>(
            static_cast<double>(c + 1) * static_cast<double>(bins) / kColumns);
        float peak = -1.0e9f;
        for (std::size_t i = begin; i < std::min(end, bins); ++i) {
            peak = std::max(peak, powers[i]);
        }
        const double normalized = (static_cast<double>(peak) - minDb) / (maxDb - minDb);
        const int level = std::clamp(static_cast<int>(normalized * 8.0), 0, 8);
        constexpr char kRamp[] = " .:-=+*#@";
        line.push_back(kRamp[level]);
    }

    std::cout << "  [" << line << "]  peak " << std::fixed << std::setprecision(1)
              << analyzer.peakPowerDb() << " dB @ " << formatHz(centerHz + analyzer.peakFrequencyHz())
              << '\n';
}

int run(const Options& options) {
    if (options.sampleRateHz <= 0.0) {
        throw std::invalid_argument("--rate must be > 0");
    }
    if (options.durationSeconds < 0.0) {
        throw std::invalid_argument("--duration must be >= 0");
    }
    if (options.fftSize < 8) {
        throw std::invalid_argument("--fft must be >= 8");
    }

    const sdr::DemodMode mode = modeFromString(options.mode);
    const bool isSynthetic = options.source == "synthetic";
    if (!isSynthetic && options.source != "rtl") {
        throw std::invalid_argument("--source must be 'synthetic' or 'rtl'");
    }

    double offsetHz = options.offsetHz;
    if (!options.offsetExplicit) {
        offsetHz = (mode == sdr::DemodMode::FM) ? -250.0e3 : -50.0e3;
        if (!isSynthetic) {
            offsetHz = 0.0;
        }
    }

    sdr::SourceConfig sourceConfig;
    sourceConfig.centerFrequencyHz = options.frequencyHz;
    sourceConfig.sampleRateHz = options.sampleRateHz;
    sourceConfig.gainDb = options.gainDb;
    sourceConfig.automaticGain = options.automaticGain;

    std::unique_ptr<sdr::ISdrSource> source;
    if (isSynthetic) {
        sdr::SyntheticConfig synthetic;
        synthetic.modulation = (mode == sdr::DemodMode::FM) ? sdr::Modulation::FM
                                                            : sdr::Modulation::AM;
        synthetic.audioFrequencyHz = options.audioFrequencyHz;
        synthetic.fmPeakDeviationHz = options.fmDeviationHz;
        synthetic.carrierOffsetHz = offsetHz;
        synthetic.noiseStdDev = options.noiseStdDev;
        source = std::make_unique<sdr::SyntheticSignalSource>(synthetic);
    } else {
#ifdef SDR_HAVE_RTLSDR
        source = std::make_unique<sdr::RTLSDRSource>(
            static_cast<std::uint32_t>(options.deviceIndex));
#else
        throw std::runtime_error(
            "this build has no librtlsdr support; install librtlsdr and rebuild, "
            "or use --source synthetic");
#endif
    }

    source->open(sourceConfig);

    sdr::SignalProcessorConfig processorConfig =
        sdr::SignalProcessorConfig::forMode(mode, options.sampleRateHz);
    processorConfig.channelOffsetHz = offsetHz;
    if (options.channelBandwidthHz > 0.0) {
        processorConfig.channelBandwidthHz = options.channelBandwidthHz;
    }
    if (options.audioBandwidthHz > 0.0) {
        processorConfig.audioBandwidthHz = options.audioBandwidthHz;
    }
    if (mode == sdr::DemodMode::FM) {
        processorConfig.fmPeakDeviationHz = options.fmDeviationHz;
    }

    sdr::SignalProcessor processor(processorConfig);

    sdr::SpectrumConfig spectrumConfig;
    spectrumConfig.fftSize = options.fftSize;
    spectrumConfig.sampleRateHz = options.sampleRateHz;
    spectrumConfig.averagingAlpha = 0.35;
    spectrumConfig.centered = true;
    sdr::SpectrumAnalyzer analyzer(spectrumConfig);

    std::optional<sdr::WavWriter> wav;
    if (!options.wavPath.empty()) {
        wav.emplace(options.wavPath, processor.actualAudioRateHz(), 1);
    }

    sdr::AudioOutput audio;
    if (options.play) {
        audio.open(processor.actualAudioRateHz());
    }

    std::cout << "Source    : " << source->name() << "  (" << sourceConfig.describe() << ")\n"
              << "Mode      : " << (mode == sdr::DemodMode::FM ? "FM" : "AM") << '\n'
              << "Channel   : offset " << std::fixed << std::setprecision(1) << offsetHz / 1.0e3
              << " kHz, bandwidth " << processorConfig.channelBandwidthHz / 1.0e3 << " kHz\n"
              << "DSP       : RF decimation x" << processor.channelDecimationFactor()
              << " -> " << processor.channelRateHz() / 1.0e3 << " kS/s -> audio "
              << processor.actualAudioRateHz() / 1.0e3 << " kS/s\n"
              << "Output    : " << (wav ? ("WAV " + wav->path()) : std::string("none"));
    if (options.play) {
        std::cout << ", PortAudio playback";
    }
    std::cout << "\n\n";

    const std::size_t blockSize = std::max<std::size_t>(options.fftSize, 8192);
    std::vector<sdr::ComplexSample> iq(blockSize);
    std::vector<sdr::AudioSample> audioBlock;

    const bool realtime = !isSynthetic || options.play || options.durationSeconds <= 0.0;
    const auto wallStart = std::chrono::steady_clock::now();
    const auto targetIq = static_cast<std::uint64_t>(options.durationSeconds *
                                                     options.sampleRateHz);

    std::uint64_t iqSamples = 0;
    std::uint64_t audioFrames = 0;
    std::uint64_t lastStatusFrames = 0;
    double audioPeak = 0.0;
    double audioSumSquares = 0.0;
    std::uint64_t audioSumCount = 0;

    std::signal(SIGINT, handleSignal);
    std::signal(SIGTERM, handleSignal);
    gStopRequested = false;

    while (!gStopRequested) {
        if (options.durationSeconds > 0.0) {
            if (realtime) {
                const double elapsed =
                    std::chrono::duration<double>(std::chrono::steady_clock::now() - wallStart)
                        .count();
                if (elapsed >= options.durationSeconds) {
                    break;
                }
            } else if (iqSamples >= targetIq) {
                break;
            }
        }

        std::size_t request = iq.size();
        if (!realtime && options.durationSeconds > 0.0 && iqSamples < targetIq) {
            request = static_cast<std::size_t>(
                std::min<std::uint64_t>(request, targetIq - iqSamples));
        }

        const std::size_t received = source->read(std::span<sdr::ComplexSample>(iq).first(request));
        if (received == 0) {
            break;
        }
        iqSamples += received;

        processor.process(std::span<const sdr::ComplexSample>(iq).first(received), audioBlock);
        audioFrames += audioBlock.size();

        for (const sdr::AudioSample sample : audioBlock) {
            audioPeak = std::max(audioPeak, static_cast<double>(std::abs(sample)));
            audioSumSquares += static_cast<double>(sample) * static_cast<double>(sample);
            ++audioSumCount;
        }

        if (wav) {
            wav->write(audioBlock);
        }
        if (audio.isOpen()) {
            audio.write(audioBlock);
        }

        if (received >= options.fftSize) {
            analyzer.process(std::span<const sdr::ComplexSample>(iq).first(options.fftSize));
        }

        const double statusPeriod = processor.actualAudioRateHz();
        if (static_cast<double>(audioFrames - lastStatusFrames) >= statusPeriod) {
            const double seconds = static_cast<double>(audioFrames) / processor.actualAudioRateHz();
            std::cout << "t=" << std::fixed << std::setprecision(1) << seconds << " s"
                      << "  peak " << std::setprecision(1) << analyzer.peakPowerDb() << " dB @ "
                      << formatHz(sourceConfig.centerFrequencyHz + analyzer.peakFrequencyHz())
                      << "  audio " << std::setprecision(3) << audioPeak << '\n';
            if (options.spectrum) {
                printSpectrum(analyzer, sourceConfig.centerFrequencyHz);
            }
            lastStatusFrames = audioFrames;
            audioPeak = 0.0;
        }

        if (isSynthetic && !options.play && options.durationSeconds <= 0.0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }

    if (wav) {
        wav->close();
    }
    audio.close();
    source->close();

    const double rms = audioSumCount > 0 ? std::sqrt(audioSumSquares / audioSumCount) : 0.0;
    std::cout << "\nReceived  : " << iqSamples << " IQ samples ("
              << static_cast<double>(iqSamples) / options.sampleRateHz << " s)\n"
              << "Audio     : " << audioFrames << " frames at "
              << processor.actualAudioRateHz() << " Hz, RMS " << std::fixed << std::setprecision(4)
              << rms << '\n';
    if (wav) {
        std::cout << "WAV       : " << wav->path() << " (" << wav->framesWritten()
                  << " frames)\n";
    }
    if (audio.isCompiledIn() && options.play) {
        std::cout << "Audio out : " << audio.framesWritten() << " frames, "
                  << audio.underrunCount() << " underruns\n";
    }
#ifdef SDR_HAVE_RTLSDR
    if (!isSynthetic) {
        auto* rtl = dynamic_cast<sdr::RTLSDRSource*>(source.get());
        if (rtl != nullptr) {
            std::cout << "Dropped   : " << rtl->droppedSamples() << " IQ samples\n";
        }
    }
#endif
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const Options options = parseOptions(argc, argv);
        if (options.version) {
            std::cout << "sdr-receiver " << SDR_VERSION_STRING << '\n';
            return 0;
        }
        if (options.help) {
            printUsage(argv[0]);
            return 0;
        }
        if (options.listDevices) {
#ifdef SDR_HAVE_RTLSDR
            const auto devices = sdr::RTLSDRSource::listDevices();
            if (devices.empty()) {
                std::cout << "No RTL-SDR devices found.\n";
            } else {
                for (const auto& device : devices) {
                    std::cout << "[" << device.index << "] " << device.name;
                    if (!device.serial.empty()) {
                        std::cout << "  serial " << device.serial;
                    }
                    std::cout << '\n';
                }
            }
            return 0;
#else
            std::cout << "This build has no librtlsdr support.\n";
            return 1;
#endif
        }
        return run(options);
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << "\n\n";
        printUsage(argv[0]);
        return 1;
    }
}
