find_package(GTest REQUIRED)

add_executable(serialization_tests serialization_tests.cpp)
target_link_libraries(serialization_tests PRIVATE serialization utils Boost::serialization GTest::gtest GTest::gtest_main)
set_target_properties(serialization_tests PROPERTIES FOLDER "tests")

add_test(NAME serialization_tests COMMAND serialization_tests)
