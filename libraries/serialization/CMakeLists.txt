add_library(serialization INTERFACE 
    serialization.h
)

target_include_directories(serialization INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})