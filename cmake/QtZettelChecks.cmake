set(QTZETTEL_WARNINGS
    -Weverything
    -Wno-c++98-compat -Wno-c++98-compat-pedantic
    -Wno-pre-c++14-compat -Wno-pre-c++17-compat -Wno-pre-c++20-compat -Wno-pre-c++23-compat
    -Wno-padded -Wno-switch-default -Wno-switch-enum -Wno-thread-safety-negative
    -Wno-poison-system-directories
    -Wno-ctad-maybe-unsupported -Wno-exit-time-destructors -Wno-weak-vtables
)

if(QTZETTEL_LINT)
    cmake_path(SET llvm_tools NORMALIZE
        "${QT6_INSTALL_PREFIX}/../../Qt Creator.app/Contents/Resources/libexec/clang/bin")
    foreach(tool IN ITEMS clang-format clang-tidy clazy-standalone)
        string(MAKE_C_IDENTIFIER "QTZETTEL_${tool}" variable)
        string(TOUPPER "${variable}" variable)
        find_program(${variable} ${tool} HINTS "${llvm_tools}" REQUIRED)
        execute_process(COMMAND ${${variable}} --version OUTPUT_VARIABLE version)
        if(NOT version MATCHES "version 22\\.")
            message(FATAL_ERROR "${${variable}} is not from LLVM 22:\n${version}")
        endif()
    endforeach()
    file(STRINGS ${PROJECT_SOURCE_DIR}/clazy-checks.txt QTZETTEL_CLAZY_CHECKS)
endif()

if(ANDROID)
    # Without it, the APK targets of one folder share android-build/ and mix their libraries.
    set(QT_USE_TARGET_ANDROID_BUILD_DIR TRUE CACHE BOOL "Build each APK in android-build-<target>")
endif()

function(qtzettel_lint_file path)
    cmake_path(RELATIVE_PATH path BASE_DIRECTORY ${PROJECT_SOURCE_DIR} OUTPUT_VARIABLE name)
    if(path MATCHES "\\.(cpp|h)$")
        add_test(NAME format:${name} COMMAND ${QTZETTEL_CLANG_FORMAT} --dry-run --Werror ${path})
    endif()
    if(path MATCHES "\\.cpp$")
        set(checks ${QTZETTEL_CLAZY_CHECKS})
        if(name MATCHES "^tests/")
            string(APPEND checks ",no-ctor-missing-parent-argument")
        endif()
        add_test(NAME clazy:${name}
            COMMAND ${QTZETTEL_CLAZY_STANDALONE} -p ${CMAKE_BINARY_DIR} --checks=${checks} ${path})
        set_tests_properties(clazy:${name} PROPERTIES FAIL_REGULAR_EXPRESSION "Invalid check")
    endif()
    if(path MATCHES "\\.qml$")
        add_test(NAME qmlformat:${name} COMMAND ${CMAKE_COMMAND}
            -DQMLFORMAT=$<TARGET_FILE:Qt6::qmlformat> -DFILE=${path}
            -P ${PROJECT_SOURCE_DIR}/cmake/QmlFormatCheck.cmake)
    endif()
endfunction()

function(qtzettel_checks target)
    target_compile_definitions(${target} PRIVATE
        QT_ENABLE_STRICT_MODE_UP_TO=0x060C00 QT_NO_CAST_FROM_ASCII QT_NO_KEYWORDS)
    get_target_property(sources ${target} SOURCES)
    get_target_property(source_dir ${target} SOURCE_DIR)
    foreach(source IN LISTS sources)
        if(source MATCHES "^\\$<")
            continue()
        endif()
        cmake_path(ABSOLUTE_PATH source BASE_DIRECTORY ${source_dir} OUTPUT_VARIABLE path)
        cmake_path(IS_PREFIX PROJECT_BINARY_DIR ${path} generated)
        if(generated)
            continue()
        endif()
        set_property(SOURCE ${path} TARGET_DIRECTORY ${target}
            APPEND PROPERTY COMPILE_OPTIONS ${QTZETTEL_WARNINGS})
        if(QTZETTEL_LINT)
            qtzettel_lint_file(${path})
        endif()
    endforeach()
endfunction()

# qtzettel_add_test(<target>) registers the test program <target>. On Android, androidtestrunner
# runs its APK on the device that adb reaches, and the test has the label device.
function(qtzettel_add_test target)
    if(NOT ANDROID)
        add_test(NAME ${target} COMMAND ${target})
        return()
    endif()
    set(apk_dir ${CMAKE_CURRENT_BINARY_DIR}/android-build-${target})
    add_test(NAME ${target} COMMAND ${QT_HOST_PATH}/bin/androidtestrunner
        --path ${apk_dir}
        --adb ${ANDROID_SDK_ROOT}/platform-tools/adb
        --make "${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target ${target}_make_apk"
        --apk ${apk_dir}/${target}.apk)
    set_tests_properties(${target} PROPERTIES LABELS device)
endfunction()
