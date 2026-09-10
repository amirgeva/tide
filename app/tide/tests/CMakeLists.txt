find_package(GTest REQUIRED)

add_executable(syntax_tests syntax_tests.cpp type_ahead_tests.cpp)
target_link_libraries(syntax_tests PRIVATE tide_syntax GTest::gtest GTest::gtest_main)
set_target_properties(syntax_tests PROPERTIES FOLDER "tests")

add_test(NAME syntax_tests COMMAND syntax_tests)
