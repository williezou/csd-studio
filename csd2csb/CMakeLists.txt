cmake_minimum_required(VERSION 3.16)
project(csd2csb LANGUAGES CXX)

if(NOT DEFINED CMAKE_CXX_STANDARD)
    set(CMAKE_CXX_STANDARD 17)
endif()
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

get_filename_component(DEFAULT_ENGINE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../engine" ABSOLUTE)
set(ENGINE_ROOT "${DEFAULT_ENGINE_ROOT}" CACHE PATH "Path to engine repository")
set(COCOS2DX_ROOT "${ENGINE_ROOT}/frameworks/cocos2d-x")
if(NOT EXISTS "${COCOS2DX_ROOT}/cocos/editor-support/cocostudio/CSParseBinary_generated.h")
    message(FATAL_ERROR "Cannot find cocos2d-x headers at ${COCOS2DX_ROOT}. Pass -DENGINE_ROOT=<path/to/engine>.")
endif()

add_library(csd2csb_lib STATIC
    src/XmlUtils.cpp
    src/SerializeContext.cpp
    src/TimelineSerializer.cpp
    src/CsdSerializer.cpp
    src/CsdLinter.cpp
    src/readers/BaseReaders.cpp
    src/readers/NodeReaders.cpp
    src/readers/BasicWidgetReaders.cpp
    src/readers/TextWidgetReaders.cpp
    src/readers/ContainerReaders.cpp
    "${COCOS2DX_ROOT}/external/tinyxml2/tinyxml2.cpp"
)

target_include_directories(csd2csb_lib PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${COCOS2DX_ROOT}/cocos"
    "${COCOS2DX_ROOT}/cocos/editor-support/cocostudio"
    "${COCOS2DX_ROOT}/external"
    "${COCOS2DX_ROOT}/external/tinyxml2"
)

target_compile_options(csd2csb_lib PRIVATE
    -Wall
    -Wextra
    -Wstrict-aliasing
    -Wno-unused-parameter
)

add_executable(csd2csb
    src/main.cpp
)

target_link_libraries(csd2csb PRIVATE csd2csb_lib)

target_compile_options(csd2csb PRIVATE
    -Wall
    -Wextra
    -Wstrict-aliasing
    -Wno-unused-parameter
)
