add_library(utils STATIC
    xstring.h
    xml.h
    config.h
    config.cpp
    state.h
    state.cpp
)

target_include_directories(utils PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(utils PROPERTIES FOLDER "libraries")