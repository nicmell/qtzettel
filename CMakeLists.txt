cmake_minimum_required(VERSION 3.28)

project(QtZettel VERSION 0.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.12.0 EXACT REQUIRED
    COMPONENTS Core Gui Widgets Qml Quick QuickControls2 QuickTest Svg Sql Concurrent Network Test)
# qtzettel_add_format() makes the option later, ON by default.
if(NOT DEFINED QTZETTEL_FORMAT_PDF OR QTZETTEL_FORMAT_PDF)
    find_package(Qt6 6.12.0 EXACT REQUIRED COMPONENTS Pdf)
endif()
qt_standard_project_setup(REQUIRES 6.12)
set(QT_QML_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml)

option(QTZETTEL_LINT "Register the lints of each source file as tests" OFF)
option(QTZETTEL_GATE "Run clang-tidy in the build" OFF)
include(cmake/QtZettelChecks.cmake)
include(cmake/QtZettelFormats.cmake)

if(PROJECT_IS_TOP_LEVEL AND EXISTS ${PROJECT_SOURCE_DIR}/.git)
    execute_process(COMMAND git config core.hooksPath .githooks
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
endif()

if(ANDROID)
    set(android_openssl ${ANDROID_SDK_ROOT}/android_openssl/ssl_3)
    set(OPENSSL_INCLUDE_DIR ${android_openssl}/include CACHE PATH "")
    set(OPENSSL_CRYPTO_LIBRARY ${android_openssl}/${CMAKE_ANDROID_ARCH_ABI}/libcrypto_3.so
        CACHE FILEPATH "")
    set(OPENSSL_SSL_LIBRARY ${android_openssl}/${CMAKE_ANDROID_ARCH_ABI}/libssl_3.so
        CACHE FILEPATH "")
    add_library(OpenSSL::Crypto SHARED IMPORTED)
    set_target_properties(OpenSSL::Crypto PROPERTIES
        IMPORTED_LOCATION ${OPENSSL_CRYPTO_LIBRARY}
        INTERFACE_INCLUDE_DIRECTORIES ${OPENSSL_INCLUDE_DIR})
    add_library(OpenSSL::SSL SHARED IMPORTED)
    set_target_properties(OpenSSL::SSL PROPERTIES
        IMPORTED_LOCATION ${OPENSSL_SSL_LIBRARY}
        INTERFACE_LINK_LIBRARIES OpenSSL::Crypto)
endif()
find_package(OpenSSL 3...<4 REQUIRED)

block()
    set(CMAKE_COMPILE_WARNING_AS_ERROR OFF)
    set(CMAKE_POLICY_VERSION_MINIMUM 3.10)
    set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
    set(CMAKE_POLICY_DEFAULT_CMP0126 NEW)
    # On Android, Qt leaves CMAKE_REQUIRED_LIBRARIES set, and the include checks of libssh2 then
    # warn about CMP0075.
    set(CMAKE_POLICY_DEFAULT_CMP0075 NEW)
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
    if(APPLE)
        set(USE_HTTPS SecureTransport)
    else()
        set(USE_HTTPS OpenSSL)
    endif()
    set(USE_SSH libssh2)
    set(USE_BUNDLED_ZLIB ON)
    set(REGEX_BACKEND builtin)
    set(USE_NTLMCLIENT OFF)
    set(USE_GSSAPI OFF)
    # The libssh2 of external/ for libgit2, and the result of its link test of keys in memory, which
    # fails before libssh2_static is built.
    set(LIBSSH2_INCLUDE_DIR ${PROJECT_SOURCE_DIR}/external/libssh2/include)
    set(LIBSSH2_LIBRARY libssh2_static)
    set(HAVE_LIBSSH2_MEMORY_CREDENTIALS 1 CACHE INTERNAL "")
    add_subdirectory(external/libgit2 SYSTEM EXCLUDE_FROM_ALL)
    get_target_property(libgit2_libraries libgit2package LINK_LIBRARIES)
    if(NOT libssh2_static IN_LIST libgit2_libraries)
        list(FILTER libgit2_libraries INCLUDE REGEX ssh2)
        message(FATAL_ERROR "libgit2 links the libssh2 that pkg-config found, "
            "${libgit2_libraries}, in place of libssh2_static of external/libssh2. Take its "
            "libssh2.pc out of the search path of pkg-config.")
    endif()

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
add_subdirectory(src/base)
add_subdirectory(src/formats/markdown)
add_subdirectory(src/shell)
add_subdirectory(src/formats/csv)
add_subdirectory(src/formats/image)
add_subdirectory(src/formats/pdf)
add_subdirectory(src/app)
add_subdirectory(tests)

if(QTZETTEL_LINT)
    # Each module of the project, and not the submodules of all_qmllint.
    add_test(NAME qmllint:base COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR}
        --target qtzettel_base_qmllint)
    add_test(NAME qmllint:shell COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR}
        --target qtzettel_ui_qmllint)
    add_test(NAME clang-tidy-config COMMAND ${QTZETTEL_CLANG_TIDY} --verify-config
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
    add_test(NAME clang-tidy-config:tests COMMAND ${QTZETTEL_CLANG_TIDY} --verify-config
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}/tests)
endif()
