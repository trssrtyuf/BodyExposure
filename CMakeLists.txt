cmake_minimum_required(VERSION 3.21)
project(BodyExposure VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# compile several files at once, the library has hundreds
if(MSVC)
  add_compile_options(/MP)
endif()

set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_VR OFF CACHE BOOL "" FORCE)
add_subdirectory(extern/CommonLibSSE EXCLUDE_FROM_ALL)
include(extern/CommonLibSSE/cmake/CommonLibSSE.cmake)

add_commonlibsse_plugin(${PROJECT_NAME} SOURCES src/main.cpp)
target_precompile_headers(${PROJECT_NAME} PRIVATE src/PCH.h)

find_package(nlohmann_json CONFIG REQUIRED)
target_link_libraries(${PROJECT_NAME} PUBLIC nlohmann_json::nlohmann_json)
