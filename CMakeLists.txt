cmake_minimum_required(VERSION 3.20)
project(AuraGram VERSION 0.2.0 LANGUAGES CXX)

if(POLICY CMP0167)
    cmake_policy(SET CMP0167 NEW)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Boost REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(ZLIB REQUIRED)
find_package(SQLite3 REQUIRED)
if(TARGET SQLite3::SQLite3)
    set(AURAGRAM_SQLITE_TARGET SQLite3::SQLite3)
else()
    set(AURAGRAM_SQLITE_TARGET SQLite::SQLite3)
endif()

# Compiled core library (SRP, EVP crypto helpers, generated TL codecs, client & media engines)
add_library(auragram_core STATIC
    src/srp.cpp
    src/crypto.cpp
    src/client.cpp
    src/file_manager.cpp
    src/api_types_0.cpp
    src/api_types_1.cpp
    src/api_types_2.cpp
    src/api_types_3.cpp
    src/api_factory.cpp
    src/mtproto_types.cpp
    src/mtproto_factory.cpp
)
target_include_directories(auragram_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(auragram_core PUBLIC
    Boost::headers
    OpenSSL::SSL
    OpenSSL::Crypto
    ZLIB::ZLIB
    ${AURAGRAM_SQLITE_TARGET}
)
if(WIN32)
    target_link_libraries(auragram_core PUBLIC advapi32)
endif()
target_compile_options(auragram_core PRIVATE -Wall -Wextra)

option(AURAGRAM_GC_SECTIONS "Enable section garbage collection in Release/MinSizeRel builds" ON)
option(AURAGRAM_SLIM_BOT "Strip symbols from executables linked against AuraGram in Release builds" OFF)

if(AURAGRAM_GC_SECTIONS AND NOT WIN32 AND NOT APPLE)
    target_compile_options(auragram_core PRIVATE
        $<$<CONFIG:Release,MinSizeRel>:-ffunction-sections -fdata-sections>
    )
endif()

# Backwards-compatible alias for SRP users
add_library(auragram_srp ALIAS auragram_core)

# Main library target consumed by downstream applications
add_library(auragram INTERFACE)
add_library(auragram::auragram ALIAS auragram)
target_include_directories(auragram INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(auragram INTERFACE
    auragram_core
    Boost::headers
    OpenSSL::SSL
    OpenSSL::Crypto
    ZLIB::ZLIB
    ${AURAGRAM_SQLITE_TARGET}
)
if(AURAGRAM_GC_SECTIONS AND NOT WIN32 AND NOT APPLE)
    target_compile_options(auragram INTERFACE
        $<$<CONFIG:Release,MinSizeRel>:-ffunction-sections -fdata-sections>
    )
    target_link_options(auragram INTERFACE
        $<$<CONFIG:Release,MinSizeRel>:-Wl,--gc-sections>
    )
endif()
if(AURAGRAM_SLIM_BOT AND NOT WIN32 AND NOT APPLE)
    target_link_options(auragram INTERFACE
        $<$<CONFIG:Release,MinSizeRel>:-Wl,-s>
    )
endif()

if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    set(AURAGRAM_DEFAULT_BUILD_TESTS ON)
else()
    set(AURAGRAM_DEFAULT_BUILD_TESTS OFF)
endif()

option(AURAGRAM_BUILD_TESTS "Build AuraGram test executables" ${AURAGRAM_DEFAULT_BUILD_TESTS})
option(AURAGRAM_BUILD_EXAMPLES "Build AuraGram example executables" OFF)
option(AURAGRAM_BUILD_BENCHMARKS "Build AuraGram benchmark executables" OFF)

if(AURAGRAM_BUILD_TESTS)
    add_executable(auragram_srp_test src/srp_test.cpp)
    target_link_libraries(auragram_srp_test PRIVATE auragram_srp)
    target_compile_options(auragram_srp_test PRIVATE -Wall -Wextra)

    add_executable(auragram_proxy_test src/proxy_test.cpp)
    target_link_libraries(auragram_proxy_test PRIVATE auragram pthread)
    target_compile_options(auragram_proxy_test PRIVATE -Wall -Wextra)

    add_executable(auragram_entity_test src/entity_test.cpp)
    target_link_libraries(auragram_entity_test PRIVATE auragram pthread)
    target_compile_options(auragram_entity_test PRIVATE -Wall -Wextra)

    add_executable(auragram_tl_test src/tl_test.cpp)
    target_link_libraries(auragram_tl_test PRIVATE auragram pthread)
    target_compile_options(auragram_tl_test PRIVATE -Wall -Wextra)

    add_executable(auragram_session_test src/session_test.cpp)
    target_link_libraries(auragram_session_test PRIVATE auragram pthread)
    target_compile_options(auragram_session_test PRIVATE -Wall -Wextra)

    add_executable(auragram_bot_dx_test src/bot_dx_test.cpp)
    target_link_libraries(auragram_bot_dx_test PRIVATE auragram pthread)
    target_compile_options(auragram_bot_dx_test PRIVATE -Wall -Wextra)
endif()

if(AURAGRAM_BUILD_EXAMPLES)
    add_executable(auragram_example_echo_bot examples/echo_bot.cpp)
    target_link_libraries(auragram_example_echo_bot PRIVATE auragram pthread)
    target_compile_options(auragram_example_echo_bot PRIVATE -Wall -Wextra)

    add_executable(auragram_example_userbot examples/userbot_tools.cpp)
    target_link_libraries(auragram_example_userbot PRIVATE auragram pthread)
    target_compile_options(auragram_example_userbot PRIVATE -Wall -Wextra)

    add_executable(auragram_example_layer237 examples/layer237_and_builders.cpp)
    target_link_libraries(auragram_example_layer237 PRIVATE auragram pthread)
    target_compile_options(auragram_example_layer237 PRIVATE -Wall -Wextra)
endif()

if(AURAGRAM_BUILD_BENCHMARKS)
    add_executable(auragram_bench benchmarks/auragram_bench.cpp)
    target_link_libraries(auragram_bench PRIVATE auragram pthread)
    target_compile_options(auragram_bench PRIVATE -Wall -Wextra)
endif()

include(GNUInstallDirs)
install(TARGETS auragram_core auragram EXPORT AuraGramTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
)
install(DIRECTORY include/auragram DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT AuraGramTargets
    FILE AuraGramTargets.cmake
    NAMESPACE AuraGram::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/AuraGram
)

# --- ANDROID SPECIFIC COMPATIBILITY ---
if(ANDROID)
    message(STATUS "Configuring AuraGram for Android...")
    add_link_options("-Wl,-z,max-page-size=16384")
endif()
