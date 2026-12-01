cmake_minimum_required(VERSION 3.16)

project(
  sdr_realtime_am
  VERSION 1.0.0
  DESCRIPTION "Real-time AM/FM software-defined radio receiver"
  LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(SDR_BUILD_TESTS "Build the unit-test suite" ON)
option(SDR_USE_PORTAUDIO "Enable PortAudio audio playback when available" ON)
option(SDR_USE_RTLSDR "Enable the librtlsdr hardware source when available" ON)

# ---------------------------------------------------------------------------
# FFTW3 (single precision). Used only for spectral analysis; all custom DSP
# (FIR filtering, demodulation) is implemented in this project.
# ---------------------------------------------------------------------------
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
  pkg_check_modules(FFTW3F QUIET IMPORTED_TARGET fftw3f)
  pkg_check_modules(PORTAUDIO QUIET IMPORTED_TARGET portaudio-2.0)
  pkg_check_modules(RTLSDR QUIET IMPORTED_TARGET librtlsdr)
endif()

if(TARGET PkgConfig::FFTW3F)
  add_library(sdr_fftw3 ALIAS PkgConfig::FFTW3F)
else()
  find_path(FFTW3F_INCLUDE_DIR NAMES fftw3.h REQUIRED)
  find_library(FFTW3F_LIBRARY NAMES fftw3f REQUIRED)
  add_library(sdr_fftw3 UNKNOWN IMPORTED)
  set_target_properties(sdr_fftw3 PROPERTIES
    IMPORTED_LOCATION "${FFTW3F_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${FFTW3F_INCLUDE_DIR}")
endif()

# ---------------------------------------------------------------------------
# Core library: sample types, signal sources, DSP primitives.
# Deliberately free of GUI, audio-backend and (for now) hardware dependencies.
# ---------------------------------------------------------------------------
add_library(sdr_core
  src/core/SourceConfig.cpp
  src/sources/SyntheticSignalSource.cpp
  src/dsp/SpectrumAnalyzer.cpp
  src/dsp/FirFilter.cpp
  src/dsp/FrequencyShifter.cpp
  src/dsp/Decimator.cpp
  src/dsp/Demodulator.cpp
  src/dsp/AudioProcessor.cpp
  src/dsp/SignalProcessor.cpp
  src/audio/WavWriter.cpp)

add_library(sdr::core ALIAS sdr_core)

target_include_directories(sdr_core
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)

target_link_libraries(sdr_core PUBLIC sdr_fftw3)

target_compile_features(sdr_core PUBLIC cxx_std_20)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(sdr_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ---------------------------------------------------------------------------
# Audio output. PortAudio is optional: without it the library still builds and
# the receiver can record WAV files, but playback reports a clear error.
# ---------------------------------------------------------------------------
add_library(sdr_audio STATIC src/audio/AudioOutput.cpp)
add_library(sdr::audio ALIAS sdr_audio)
target_link_libraries(sdr_audio PUBLIC sdr_core)

if(SDR_USE_PORTAUDIO AND TARGET PkgConfig::PORTAUDIO)
  target_link_libraries(sdr_audio PUBLIC PkgConfig::PORTAUDIO)
  target_compile_definitions(sdr_audio PRIVATE SDR_HAVE_PORTAUDIO=1)
  message(STATUS "PortAudio found: playback enabled")
else()
  message(STATUS "PortAudio not used: playback disabled (WAV recording still available)")
endif()

# ---------------------------------------------------------------------------
# RTL-SDR hardware source. Built only when librtlsdr is available, so the
# DSP core never gains a hard hardware dependency.
# ---------------------------------------------------------------------------
if(SDR_USE_RTLSDR AND TARGET PkgConfig::RTLSDR)
  add_library(sdr_rtlsdr STATIC src/sources/RTLSDRSource.cpp)
  add_library(sdr::rtlsdr ALIAS sdr_rtlsdr)
  target_link_libraries(sdr_rtlsdr PUBLIC sdr_core PkgConfig::RTLSDR)
  target_compile_definitions(sdr_rtlsdr PUBLIC SDR_HAVE_RTLSDR=1)
  message(STATUS "librtlsdr found: RTL-SDR hardware source enabled")
else()
  message(STATUS "librtlsdr not used: RTL-SDR hardware source disabled")
endif()

# ---------------------------------------------------------------------------
# Command-line receiver.
# ---------------------------------------------------------------------------
add_executable(sdr-receiver src/app/main.cpp)
target_link_libraries(sdr-receiver PRIVATE sdr_core sdr_audio)
target_compile_definitions(sdr-receiver PRIVATE
  SDR_VERSION_STRING="${PROJECT_VERSION}")
if(TARGET sdr_rtlsdr)
  target_link_libraries(sdr-receiver PRIVATE sdr_rtlsdr)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(sdr-receiver PRIVATE -Wall -Wextra -Wpedantic)
endif()

include(GNUInstallDirs)
install(TARGETS sdr-receiver RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

if(SDR_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()