add_executable(GestureMapTest
  GestureMapTest.cpp
)

target_link_libraries(GestureMapTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(GestureMapTest)
