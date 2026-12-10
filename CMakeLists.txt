cmake_minimum_required(VERSION 3.28)

project(QtZettel VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.12.0 EXACT REQUIRED
    COMPONENTS Core Gui Widgets Qml Quick QuickControls2 Svg Test)
qt_standard_project_setup(REQUIRES 6.12)
set(QT_QML_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml)

option(QTZETTEL_LINT "Register the lints of each source file as tests" OFF)
option(QTZETTEL_GATE "Run clang-tidy in the build" OFF)
include(cmake/QtZettelChecks.cmake)

if(PROJECT_IS_TOP_LEVEL AND EXISTS ${PROJECT_SOURCE_DIR}/.git)
    execute_process(COMMAND git config core.hooksPath .githooks
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
endif()

block()
    set(CMAKE_COMPILE_WARNING_AS_ERROR OFF)
    add_subdirectory(external/qtuilib SYSTEM)
    add_subdirectory(external/storagekit SYSTEM)
endblock()

if(QTZETTEL_GATE)
    set(CMAKE_CXX_CLANG_TIDY ${QTZETTEL_CLANG_TIDY})
endif()

enable_testing()
add_subdirectory(src/app)
add_subdirectory(tests)

if(QTZETTEL_LINT)
    add_test(NAME qmllint COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR}
        --target qtzettel_ui_qmllint)
    add_test(NAME clang-tidy-config COMMAND ${QTZETTEL_CLANG_TIDY} --verify-config
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
    add_test(NAME clang-tidy-config:tests COMMAND ${QTZETTEL_CLANG_TIDY} --verify-config
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}/tests)
endif()
