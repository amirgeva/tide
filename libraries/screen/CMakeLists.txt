add_library(screen STATIC
	screen.h
	screen.cpp
	screen_buffer.h
	screen_buffer.cpp
	window.h
	window.cpp
	winmgr.h
	winmgr.cpp
	menu.h
	menu.cpp
	dialog.h
	dialog.cpp
	message_box.h
	message_box.cpp
	input_dialog.h
	input_dialog.cpp
	file_dialog.h
	file_dialog.cpp
	find_dialog.h
	find_dialog.cpp
	select_dialog.h
	select_dialog.cpp
	keyboard_dialog.h
	keyboard_dialog.cpp
	colors_dialog.h
	colors_dialog.cpp
	palette_dialog.h
	palette_dialog.cpp
	shortcut.h
	shortcut.cpp
	clipboard.h
	clipboard.cpp
)

target_include_directories(screen PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(screen PUBLIC utils serialization keyboard)
set_target_properties(screen PROPERTIES FOLDER "libraries")

if(NCURSESW_LIB)
    target_link_libraries(screen PUBLIC ${NCURSESW_LIB})
    target_compile_definitions(screen PUBLIC HAVE_NCURSESW=1)
else()
    find_package(Curses REQUIRED)
    target_link_libraries(screen PUBLIC ${CURSES_LIBRARIES})
endif()

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()