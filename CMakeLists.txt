cmake_minimum_required(VERSION 3.28)

project(QtZettel VERSION 0.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.12.0 EXACT REQUIRED
    COMPONENTS Core Gui Widgets Qml Quick QuickControls2 Svg Sql Concurrent Network Test)
qt_standard_project_setup(REQUIRES 6.12)
set(QT_QML_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml)

option(QTZETTEL_LINT "Register the lints of each source file as tests" OFF)
option(QTZETTEL_GATE "Run clang-tidy in the build" OFF)
include(cmake/QtZettelChecks.cmake)

if(PROJECT_IS_TOP_LEVEL AND EXISTS ${PROJECT_SOURCE_DIR}/.git)
    execute_process(COMMAND git config core.hooksPath .githooks
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
endif()

find_package(OpenSSL 3...<4 REQUIRED)

block()
    set(CMAKE_COMPILE_WARNING_AS_ERROR OFF)
    set(CMAKE_POLICY_VERSION_MINIMUM 3.10)
    set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
    set(CMAKE_POLICY_DEFAULT_CMP0126 NEW)
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_TESTING OFF)
    add_subdirectory(external/qtuilib SYSTEM)
    add_subdirectory(external/storagekit SYSTEM)

    # The four libraries need no AUTOMOC or AUTOUIC: QtKeychain runs its own moc.
    set(CMAKE_AUTOMOC OFF)
    set(CMAKE_AUTOUIC OFF)
    # libgit2 caches C90 without extensions, which md4c and libssh2 fail to build with.
    set(CMAKE_C_STANDARD 11)
    set(CMAKE_C_EXTENSIONS ON)
    set(BUILD_MD2HTML_EXECUTABLE OFF)
    set(BUILD_HTML_LIBRARY OFF)
    add_subdirectory(external/md4c SYSTEM EXCLUDE_FROM_ALL)

    set(BUILD_EXAMPLES OFF)
    set(BUILD_STATIC_LIBS ON)
    set(CRYPTO_BACKEND OpenSSL)
    set(ENABLE_ZLIB_COMPRESSION OFF)
    add_subdirectory(external/libssh2 SYSTEM EXCLUDE_FROM_ALL)

    unset(CMAKE_C_STANDARD)
    unset(CMAKE_C_EXTENSIONS)
    set(BUILD_TESTS OFF)
    set(BUILD_CLI OFF)
    set(USE_HTTPS SecureTransport)
    set(USE_SSH libssh2)
    set(USE_BUNDLED_ZLIB ON)
    set(REGEX_BACKEND builtin)
    set(USE_NTLMCLIENT OFF)
    set(USE_GSSAPI OFF)
    # libgit2 would find an installed libssh2, and its link test for keys in memory runs before
    # libssh2_static exists.
    set(LIBSSH2_INCLUDE_DIR ${PROJECT_SOURCE_DIR}/external/libssh2/include)
    set(LIBSSH2_LIBRARY libssh2_static)
    set(HAVE_LIBSSH2_MEMORY_CREDENTIALS 1 CACHE INTERNAL "")
    add_subdirectory(external/libgit2 SYSTEM EXCLUDE_FROM_ALL)

    set(BUILD_TRANSLATIONS OFF)
    set(BUILD_TEST_APPLICATION OFF)
    set(BUILD_QTQUICK_DEMO OFF)
    add_subdirectory(external/qtkeychain SYSTEM EXCLUDE_FROM_ALL)
endblock()

# libgit2package has no include folder in the build tree.
add_library(git2 INTERFACE)
target_link_libraries(git2 INTERFACE libgit2package)
target_include_directories(git2 SYSTEM INTERFACE ${PROJECT_SOURCE_DIR}/external/libgit2/include)

if(QTZETTEL_GATE)
    set(CMAKE_CXX_CLANG_TIDY ${QTZETTEL_CLANG_TIDY})
endif()

enable_testing()
add_subdirectory(src/core)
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
