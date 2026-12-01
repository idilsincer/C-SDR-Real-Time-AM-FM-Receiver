find_package(GTest CONFIG QUIET)
if(NOT TARGET GTest::gtest_main)
  find_package(GTest REQUIRED)
endif()

include(GoogleTest)

function(sdr_add_test test_name source_file)
  add_executable(${test_name} ${source_file})
  target_link_libraries(${test_name} PRIVATE sdr_core GTest::gtest_main)
  target_include_directories(${test_name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(${test_name} PRIVATE -Wall -Wextra -Wpedantic)
  endif()
  gtest_discover_tests(${test_name})
endfunction()

sdr_add_test(test_synthetic_source test_synthetic_source.cpp)
sdr_add_test(test_spectrum_analyzer test_spectrum_analyzer.cpp)
sdr_add_test(test_dsp_blocks test_dsp_blocks.cpp)
sdr_add_test(test_demodulator test_demodulator.cpp)
sdr_add_test(test_signal_processor test_signal_processor.cpp)
sdr_add_test(test_wav_writer test_wav_writer.cpp)
sdr_add_test(test_umbrella_header test_umbrella_header.cpp)

# End-to-end smoke tests: run the real receiver binary against the synthetic
# source and record audio. A non-zero exit status fails the test.
add_test(NAME receiver_smoke_fm
         COMMAND sdr-receiver --source synthetic --mode fm --duration 1
                 --wav ${CMAKE_CURRENT_BINARY_DIR}/smoke_fm.wav
                 --spectrum)
add_test(NAME receiver_smoke_am
         COMMAND sdr-receiver --source synthetic --mode am --duration 1
                 --wav ${CMAKE_CURRENT_BINARY_DIR}/smoke_am.wav)
add_test(NAME receiver_help COMMAND sdr-receiver --help)
add_test(NAME receiver_version COMMAND sdr-receiver --version)