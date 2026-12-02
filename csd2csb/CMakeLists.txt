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

# cocos2d-x headers (cocos/editor-support/cocostudio) and external libs (tinyxml2, flatbuffers).
# The required subset is vendored under third_party/cocos2d-x so the project is
# self-contained. Resolution order:
#   1. -DCOCOS2DX_ROOT=<path>             (explicit CMake cache variable)
#   2. COCOS2DX_ROOT environment variable
#   3. bundled third_party/cocos2d-x      (default, no external checkout required)
#   4. auto-detect a sibling "<engine>/frameworks/cocos2d-x" checkout
#   5. <repo>/../cocos2d-x
if(NOT COCOS2DX_ROOT AND DEFINED ENV{COCOS2DX_ROOT})
    set(COCOS2DX_ROOT "$ENV{COCOS2DX_ROOT}")
endif()
if(NOT COCOS2DX_ROOT)
    set(_BUNDLED_COCOS2DX_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/cocos2d-x")
    if(EXISTS "${_BUNDLED_COCOS2DX_ROOT}/cocos/editor-support/cocostudio/CSParseBinary_generated.h")
        set(COCOS2DX_ROOT "${_BUNDLED_COCOS2DX_ROOT}")
    endif()
endif()
if(NOT COCOS2DX_ROOT)
    file(GLOB _COCOS2DX_CANDIDATES "${CMAKE_CURRENT_SOURCE_DIR}/../../*/frameworks/cocos2d-x")
    list(SORT _COCOS2DX_CANDIDATES)
    if(_COCOS2DX_CANDIDATES)
        list(GET _COCOS2DX_CANDIDATES 0 COCOS2DX_ROOT)
    endif()
endif()
if(NOT COCOS2DX_ROOT)
    set(COCOS2DX_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../cocos2d-x")
endif()
set(COCOS2DX_ROOT "${COCOS2DX_ROOT}" CACHE PATH "Path to a cocos2d-x checkout (cocos/, external/)")
if(NOT EXISTS "${COCOS2DX_ROOT}/cocos/editor-support/cocostudio/CSParseBinary_generated.h")
    message(FATAL_ERROR "Cannot find cocos2d-x headers at ${COCOS2DX_ROOT}. Pass -DCOCOS2DX_ROOT=<path/to/cocos2d-x> (or set the COCOS2DX_ROOT environment variable).")
endif()

add_library(csd2csb_lib STATIC
    src/XmlUtils.cpp
    src/SerializeContext.cpp
    src/TimelineSerializer.cpp
    src/CsdSerializer.cpp
    src/CsdJsonSerializer.cpp
    src/CsdLinter.cpp
    src/BatchRunner.cpp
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

if(MSVC)
    target_compile_options(csd2csb_lib PRIVATE /W4 /permissive-)
    target_compile_definitions(csd2csb_lib PRIVATE NOMINMAX _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(csd2csb_lib PRIVATE
        -Wall
        -Wextra
        -Wstrict-aliasing
        -Wno-unused-parameter
    )
endif()

add_executable(csd2csb
    src/main.cpp
)

target_link_libraries(csd2csb PRIVATE csd2csb_lib)

if(MSVC)
    target_compile_options(csd2csb PRIVATE /W4 /permissive-)
else()
    target_compile_options(csd2csb PRIVATE
        -Wall
        -Wextra
        -Wstrict-aliasing
        -Wno-unused-parameter
    )
endif()
