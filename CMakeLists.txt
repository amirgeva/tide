cmake_minimum_required(VERSION 3.16)

project(tide LANGUAGES CXX)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Set C++ standard and enforce it
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Default build type to Release if not set
if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE Release)
endif()

add_compile_options(-Wall -Wextra -Wpedantic)

# Find Boost with the Serialization and JSON components and link them
find_package(Boost REQUIRED COMPONENTS serialization json)
include_directories(${Boost_INCLUDE_DIRS})

# Prefer wide-character ncurses (ncursesw) if available; fall back to regular ncurses
find_library(NCURSESW_LIB ncursesw)

include(CTest)

add_subdirectory(libraries)
add_subdirectory(app)
