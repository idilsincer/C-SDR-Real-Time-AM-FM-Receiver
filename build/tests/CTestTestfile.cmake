# CMake generated Testfile for 
# Source directory: /home/idil/Documents/sdr-realtime-am/tests
# Build directory: /home/idil/Documents/sdr-realtime-am/build/tests
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
include("/home/idil/Documents/sdr-realtime-am/build/tests/test_synthetic_source[1]_include.cmake")
include("/home/idil/Documents/sdr-realtime-am/build/tests/test_spectrum_analyzer[1]_include.cmake")
include("/home/idil/Documents/sdr-realtime-am/build/tests/test_dsp_blocks[1]_include.cmake")
include("/home/idil/Documents/sdr-realtime-am/build/tests/test_demodulator[1]_include.cmake")
include("/home/idil/Documents/sdr-realtime-am/build/tests/test_signal_processor[1]_include.cmake")
include("/home/idil/Documents/sdr-realtime-am/build/tests/test_wav_writer[1]_include.cmake")
include("/home/idil/Documents/sdr-realtime-am/build/tests/test_umbrella_header[1]_include.cmake")
add_test(receiver_smoke_fm "/home/idil/Documents/sdr-realtime-am/build/sdr-receiver" "--source" "synthetic" "--mode" "fm" "--duration" "1" "--wav" "/home/idil/Documents/sdr-realtime-am/build/tests/smoke_fm.wav" "--spectrum")
set_tests_properties(receiver_smoke_fm PROPERTIES  _BACKTRACE_TRIPLES "/home/idil/Documents/sdr-realtime-am/tests/CMakeLists.txt;28;add_test;/home/idil/Documents/sdr-realtime-am/tests/CMakeLists.txt;0;")
add_test(receiver_smoke_am "/home/idil/Documents/sdr-realtime-am/build/sdr-receiver" "--source" "synthetic" "--mode" "am" "--duration" "1" "--wav" "/home/idil/Documents/sdr-realtime-am/build/tests/smoke_am.wav")
set_tests_properties(receiver_smoke_am PROPERTIES  _BACKTRACE_TRIPLES "/home/idil/Documents/sdr-realtime-am/tests/CMakeLists.txt;32;add_test;/home/idil/Documents/sdr-realtime-am/tests/CMakeLists.txt;0;")
add_test(receiver_help "/home/idil/Documents/sdr-realtime-am/build/sdr-receiver" "--help")
set_tests_properties(receiver_help PROPERTIES  _BACKTRACE_TRIPLES "/home/idil/Documents/sdr-realtime-am/tests/CMakeLists.txt;35;add_test;/home/idil/Documents/sdr-realtime-am/tests/CMakeLists.txt;0;")
add_test(receiver_version "/home/idil/Documents/sdr-realtime-am/build/sdr-receiver" "--version")
set_tests_properties(receiver_version PROPERTIES  _BACKTRACE_TRIPLES "/home/idil/Documents/sdr-realtime-am/tests/CMakeLists.txt;36;add_test;/home/idil/Documents/sdr-realtime-am/tests/CMakeLists.txt;0;")
