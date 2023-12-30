
macro(build_test TARGET LIB)
    if("${TARGET}" MATCHES "UString")
        add_executable(UString_T "${CMAKE_CURRENT_SOURCE_DIR}/tests/ustring_tests.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_core.hpp")
        target_include_directories(UString_T PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/common)
        target_include_directories(UString_T PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/external)
        target_link_libraries(UString_T PUBLIC "${LIB}")
    endif()
endmacro()