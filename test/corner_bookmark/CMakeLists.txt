add_executable(CornerBookmarkTest
  CornerBookmarkTest.cpp
)

target_link_libraries(CornerBookmarkTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(CornerBookmarkTest)
