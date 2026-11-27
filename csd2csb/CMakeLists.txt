cmake_minimum_required(VERSION 3.16)
project(csd2csb LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(ENGINE_ROOT "engine" CACHE PATH "Path to engine repository")
set(COCOS2DX_ROOT "${ENGINE_ROOT}/frameworks/cocos2d-x")

add_executable(csd2csb
    src/csd2csb.cpp
    "${COCOS2DX_ROOT}/external/tinyxml2/tinyxml2.cpp"
)

target_include_directories(csd2csb PRIVATE
    "${COCOS2DX_ROOT}/cocos"
    "${COCOS2DX_ROOT}/cocos/editor-support/cocostudio"
    "${COCOS2DX_ROOT}/external"
    "${COCOS2DX_ROOT}/external/tinyxml2"
)

target_compile_options(csd2csb PRIVATE
    -Wall
    -Wextra
    -Wno-unused-parameter
)
