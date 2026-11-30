cmake_minimum_required(VERSION 3.21)
project(CSDStudio VERSION 1.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Auto-detect Homebrew Qt 6 on Apple Silicon / Intel macOS if CMAKE_PREFIX_PATH is not set
if(APPLE AND NOT CMAKE_PREFIX_PATH)
    if(EXISTS "/opt/homebrew/opt/qt")
        list(APPEND CMAKE_PREFIX_PATH "/opt/homebrew/opt/qt")
    elseif(EXISTS "/usr/local/opt/qt")
        list(APPEND CMAKE_PREFIX_PATH "/usr/local/opt/qt")
    endif()
endif()

# 1. Stage 1 native CSD -> CSB serializer & linter (csd2csb_lib + csd2csb CLI)
add_subdirectory(csd2csb)

# 2. Pure C++17 Core Library (byte-exact XML patcher + pure SceneNode model + UndoStack)
add_library(csdstudio_core STATIC
    src/core/xml/AttributeCodec.cpp
    src/core/xml/XmlDocument.cpp
    src/core/command/UndoStack.cpp
    src/core/scene/SceneModel.cpp
    src/core/scene/CsdTemplates.cpp
    src/core/workspace/WorkspacePaths.cpp
)

target_include_directories(csdstudio_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_compile_options(csdstudio_core PRIVATE
    -Wall
    -Wextra
)

# 3. Qt 6 Native Desktop Workbench (CSDStudio)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

add_executable(CSDStudio
    src/app/main.cpp
    src/app/EditorDocument.h
    src/app/EditorDocument.cpp
    src/app/DragDrop.h
    src/app/Theme.h
    src/app/WidgetTypes.h
    src/app/MainWindow.h
    src/app/MainWindow.cpp
    src/app/viewport/SceneViewport.h
    src/app/viewport/SceneViewport.cpp
    src/app/panels/HierarchyPanel.h
    src/app/panels/HierarchyPanel.cpp
    src/app/panels/WidgetBoxPanel.h
    src/app/panels/WidgetBoxPanel.cpp
    src/app/panels/ResourcePanel.h
    src/app/panels/ResourcePanel.cpp
    src/app/panels/InspectorPanel.h
    src/app/panels/InspectorPanel.cpp
    src/app/panels/OutputPanel.h
    src/app/panels/OutputPanel.cpp
    src/renderer/AssetCache.h
    src/renderer/AssetCache.cpp
)

target_include_directories(CSDStudio PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(CSDStudio PRIVATE
    csdstudio_core
    csd2csb_lib
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
)

target_compile_options(CSDStudio PRIVATE
    -Wall
    -Wextra
)

target_compile_definitions(CSDStudio PRIVATE
    CSDSTUDIO_APP_VERSION="${PROJECT_VERSION}"
)

# 4. Unit tests
enable_testing()
add_executable(test_csdstudio_core
    tests/test_csdstudio_core.cpp
)
target_link_libraries(test_csdstudio_core PRIVATE csdstudio_core csd2csb_lib)
add_test(NAME test_csdstudio_core COMMAND test_csdstudio_core)
