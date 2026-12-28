cmake_minimum_required(VERSION 3.21)
project(BodyExposure VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_VR OFF CACHE BOOL "" FORCE)
add_subdirectory(extern/CommonLibSSE EXCLUDE_FROM_ALL)
include(extern/CommonLibSSE/cmake/CommonLibSSE.cmake)

add_commonlibsse_plugin(${PROJECT_NAME} SOURCES src/main.cpp)
target_precompile_headers(${PROJECT_NAME} PRIVATE <RE/Skyrim.h> <SKSE/SKSE.h>)
