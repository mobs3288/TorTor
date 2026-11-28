add_executable(tortor_unit_tests
    support/test_framework.hpp
    unit/test_main.cpp
    unit/sha_test.cpp
    unit/bencode_test.cpp
    unit/path_sanitize_test.cpp
    unit/torrent_meta_test.cpp
    unit/file_map_test.cpp
)
target_link_libraries(tortor_unit_tests PRIVATE tortor_core)
target_include_directories(tortor_unit_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

if(TORTOR_USE_GTEST)
    find_package(GTest REQUIRED)
    target_compile_definitions(tortor_unit_tests PRIVATE TORTOR_USE_GTEST)
    target_link_libraries(tortor_unit_tests PRIVATE GTest::gtest)
else()
    target_compile_definitions(tortor_unit_tests PRIVATE TORTOR_BUILTIN_TESTS)
endif()

if(MSVC)
    target_compile_options(tortor_unit_tests PRIVATE /W4 /GS)
    if(TORTOR_WERROR)
        target_compile_options(tortor_unit_tests PRIVATE /WX)
    endif()
else()
    target_compile_options(tortor_unit_tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion)
    if(TORTOR_WERROR)
        target_compile_options(tortor_unit_tests PRIVATE -Werror)
    endif()
endif()

add_test(NAME M1 COMMAND tortor_unit_tests)
set_tests_properties(M1 PROPERTIES LABELS "M1;unit")
