add_test([=[UmbrellaHeader.ExposesCoreDspAndSyntheticSource]=]  /home/idil/Documents/sdr-realtime-am/build/tests/test_umbrella_header [==[--gtest_filter=UmbrellaHeader.ExposesCoreDspAndSyntheticSource]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[UmbrellaHeader.ExposesCoreDspAndSyntheticSource]=]  PROPERTIES WORKING_DIRECTORY /home/idil/Documents/sdr-realtime-am/build/tests SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==])
set(  test_umbrella_header_TESTS UmbrellaHeader.ExposesCoreDspAndSyntheticSource)
