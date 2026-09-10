find_package(GTest REQUIRED)

add_executable(xstring_tests xstring_tests.cpp xml_tests.cpp config_tests.cpp state_tests.cpp)
target_link_libraries(xstring_tests PRIVATE utils GTest::gtest GTest::gtest_main)
set_target_properties(xstring_tests PROPERTIES FOLDER "tests")

add_test(NAME xstring_tests COMMAND xstring_tests)
