cmake_minimum_required(VERSION 3.12)
project(BunnyGet_Server)

include("${CMAKE_CURRENT_SOURCE_DIR}/common/build.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/tests/build.cmake")

file(GLOB srcs *.cpp)
file(GLOB hdrs *.hpp)

add_executable(bunny_srv ${srcs} ${hdrs})
#build_common_lib_dynamic(bunny_common)
build_bunny_bax(bappxt "SHARED")
target_link_libraries(bunny_srv PRIVATE bappxt)
set_property(TARGET bunny_srv PROPERTY CXX_STANDARD 20)


# BUILD TESTS
build_test(UString bappxt)