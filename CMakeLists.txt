cmake_minimum_required(VERSION 3.21)

set(DEEPSEEK_USAGE_VERSION "0.1.0" CACHE STRING "DeepseekUsage plugin version")

project(DeepseekUsage VERSION "${DEEPSEEK_USAGE_VERSION}" LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/src/DeepseekUsageVersion.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/DeepseekUsageVersion.h"
    @ONLY
)

set(TRAFFICMONITOR_INCLUDE_DIR "" CACHE PATH "Directory containing TrafficMonitor PluginInterface.h")

if(NOT TRAFFICMONITOR_INCLUDE_DIR)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/TrafficMonitor/include/PluginInterface.h")
        set(TRAFFICMONITOR_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/TrafficMonitor/include")
    elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../TrafficMonitor/include/PluginInterface.h")
        set(TRAFFICMONITOR_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../TrafficMonitor/include")
    else()
        message(FATAL_ERROR "PluginInterface.h not found. Set TRAFFICMONITOR_INCLUDE_DIR or checkout TrafficMonitor into this source tree.")
    endif()
endif()

add_library(DeepseekUsageCore STATIC
    src/DeepseekUsageConfig.cpp
    src/DeepseekUsageCore.cpp
    src/JsonLite.cpp
)

target_include_directories(DeepseekUsageCore PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
)

target_compile_definitions(DeepseekUsageCore PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

if(MSVC)
    target_compile_options(DeepseekUsageCore PRIVATE /utf-8)
endif()

add_library(DeepseekUsage SHARED
    src/DeepseekUsagePlugin.cpp
    src/DeepseekUsageFetcher.cpp
)

target_include_directories(DeepseekUsage PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${TRAFFICMONITOR_INCLUDE_DIR}"
)

target_compile_definitions(DeepseekUsage PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

if(MSVC)
    target_compile_options(DeepseekUsage PRIVATE /utf-8)
endif()

target_link_libraries(DeepseekUsage PRIVATE
    DeepseekUsageCore
    shlwapi
    user32
    winhttp
)

set_target_properties(DeepseekUsage PROPERTIES
    PREFIX ""
    OUTPUT_NAME "DeepseekUsage"
)

add_executable(DeepseekUsageTests
    tests/DeepseekUsageCoreTests.cpp
)

target_link_libraries(DeepseekUsageTests PRIVATE DeepseekUsageCore)

if(MSVC)
    target_compile_options(DeepseekUsageTests PRIVATE /utf-8)
endif()

enable_testing()
add_test(NAME DeepseekUsageTests COMMAND DeepseekUsageTests)
