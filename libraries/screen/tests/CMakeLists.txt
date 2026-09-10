find_package(GTest REQUIRED)

add_executable(screen_buffer_tests screen_buffer_tests.cpp utf8_tests.cpp)
target_link_libraries(screen_buffer_tests PRIVATE screen GTest::gtest GTest::gtest_main)
set_target_properties(screen_buffer_tests PROPERTIES FOLDER "tests")

add_test(NAME screen_buffer_tests COMMAND screen_buffer_tests)

add_executable(winmgr_tests winmgr_tests.cpp)
target_link_libraries(winmgr_tests PRIVATE screen Boost::serialization GTest::gtest GTest::gtest_main)
set_target_properties(winmgr_tests PROPERTIES FOLDER "tests")
add_test(NAME winmgr_tests COMMAND winmgr_tests)

add_executable(keyboard_tests shortcut_tests.cpp keyboard_dialog_tests.cpp colors_dialog_tests.cpp palette_dialog_tests.cpp)
target_link_libraries(keyboard_tests PRIVATE screen Boost::serialization GTest::gtest GTest::gtest_main)
set_target_properties(keyboard_tests PROPERTIES FOLDER "tests")
add_test(NAME keyboard_tests COMMAND keyboard_tests)
