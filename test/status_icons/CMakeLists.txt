add_executable(StatusIconsTest
  StatusIconsTest.cpp
)

target_link_libraries(StatusIconsTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(StatusIconsTest)
