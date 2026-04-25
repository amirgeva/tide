find_package(GTest REQUIRED)

add_executable(screen_buffer_tests screen_buffer_tests.cpp)
target_link_libraries(screen_buffer_tests PRIVATE screen GTest::gtest GTest::gtest_main)
set_target_properties(screen_buffer_tests PROPERTIES FOLDER "tests")

add_test(NAME screen_buffer_tests COMMAND screen_buffer_tests)
