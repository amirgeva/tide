# Lexical highlighter kept as its own library so it can be unit-tested
# without dragging in ncurses / the LSP client.
add_library(tide_syntax STATIC syntax.h syntax.cpp type_ahead.h)
target_include_directories(tide_syntax PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(tide_syntax PROPERTIES FOLDER "libraries")

add_executable(tide
	main.cpp
	doc.h
	doc.cpp
	view.h
	view.cpp
	cmake_project.h
	cmake_project.cpp
	project_pane.h
	project_pane.cpp
	output_view.h
	output_view.cpp
	build_job.h
	build_job.cpp
	lsp_client.h
	lsp_client.cpp
)

target_link_libraries(tide PRIVATE
	tide_syntax
	screen
	utils
	serialization
	keyboard
)

# Prefer imported target when available; otherwise fall back to ${Boost_LIBRARIES}
if(TARGET Boost::serialization)
	target_link_libraries(tide PRIVATE Boost::serialization)
else()
	target_link_libraries(tide PRIVATE ${Boost_LIBRARIES})
endif()
if(TARGET Boost::json)
	target_link_libraries(tide PRIVATE Boost::json)
else()
	target_link_libraries(tide PRIVATE ${Boost_LIBRARIES})
endif()


if(NCURSESW_LIB)
	message(STATUS "Linking against ncursesw: ${NCURSESW_LIB}")
else()
	message(STATUS "ncursesw not found; falling back to system curses")
endif()

if(BUILD_TESTING)
	add_subdirectory(tests)
endif()
