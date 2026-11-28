cmake_minimum_required(VERSION 3.25)
project(TorTor VERSION 0.2.11 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(TORTOR_WERROR "Treat warnings as errors" ON)
option(TORTOR_USE_GTEST "Use GoogleTest instead of the built-in test harness" OFF)
option(TORTOR_BUILD_GUI "Build the Qt 6 Widgets GUI" ON)

add_library(tortor_core STATIC
    src/crypto/sha1.cpp
    src/crypto/sha256.cpp
    src/bencode/decode.cpp
    src/bencode/encode.cpp
    src/metainfo/torrent_meta.cpp
    src/metainfo/path_sanitize.cpp
)
target_include_directories(tortor_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(tortor_core PUBLIC cxx_std_20)

if(MSVC)
    target_compile_options(tortor_core PRIVATE /W4 /GS /guard:cf)
else()
    target_compile_options(tortor_core PRIVATE
        -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion
        -fstack-protector-strong)
endif()
if(TORTOR_WERROR)
    if(MSVC)
        target_compile_options(tortor_core PRIVATE /WX)
    else()
        target_compile_options(tortor_core PRIVATE -Werror)
    endif()
endif()

enable_testing()
add_subdirectory(tests)

if(TORTOR_BUILD_GUI)
    if(WIN32)
        enable_language(RC)
        set(TORTOR_RC_FILE src/ui/tortor.rc)
    endif()
    set(CMAKE_AUTOMOC ON)
    set(CMAKE_AUTORCC ON)
    find_package(Qt6 REQUIRED COMPONENTS Core Widgets Network)
    add_subdirectory(tests/security)

    add_executable(tortor WIN32
        src/common/user_data.cpp
        src/main.cpp
        src/engine/engine.cpp
        src/crypto/win_secret.cpp
        src/storage/safe_file.cpp
        src/net/policy.cpp
        src/net/identity.cpp
        src/ui/torrentmodel.cpp
        src/ui/mainwindow.cpp
        src/ui/addtorrentdialog.cpp
        src/ui/settingsdialog.cpp
        src/ui/theme.cpp
        src/ui/resources.qrc
        ${TORTOR_RC_FILE}
    )
    target_include_directories(tortor PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(tortor PRIVATE tortor_core Qt6::Core Qt6::Widgets Qt6::Network)
    if(WIN32)
        target_link_libraries(tortor PRIVATE crypt32)
    endif()

    if(MSVC)
        target_compile_options(tortor PRIVATE /W4 /GS /guard:cf)
        if(TORTOR_WERROR)
            target_compile_options(tortor PRIVATE /WX)
        endif()
    else()
        target_compile_options(tortor PRIVATE -Wall -Wextra -Wpedantic -fstack-protector-strong)
        if(TORTOR_WERROR)
            target_compile_options(tortor PRIVATE -Werror)
        endif()
    endif()
endif()
