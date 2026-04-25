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

find_package(SDL2 REQUIRED)

target_link_libraries(tide PRIVATE
	screen
	utils
	serialization
	keyboard
	SDL2::SDL2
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
