add_library(keyboard STATIC
	keys.h
	keys.cpp
)

target_include_directories(keyboard PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(keyboard PUBLIC utils serialization)
set_target_properties(keyboard PROPERTIES FOLDER "libraries")