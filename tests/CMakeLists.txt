qt_add_executable(tst_app tst_app.cpp)
set_target_properties(tst_app PROPERTIES MACOSX_BUNDLE FALSE)
target_link_libraries(tst_app PRIVATE
    qtzettel_ui qtzettel_uiplugin
    QtUiLibplugin StorageKit::StorageKit StorageKitplugin
    Qt6::QuickControls2 Qt6::Widgets Qt6::Test
)
qtzettel_checks(tst_app)
qtzettel_add_test(tst_app)
set_tests_properties(tst_app PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.fonts.warning=false")
if(ANDROID)
    # The offscreen platform looks for its fonts in a folder of the APK, which has none.
    set_property(TEST tst_app APPEND PROPERTY ENVIRONMENT QT_QPA_FONTDIR=/system/fonts)
endif()

qt_add_executable(tst_libraries tst_libraries.cpp)
target_link_libraries(tst_libraries PRIVATE qtzettel_core git2 md4c Qt6::Test)
qtzettel_checks(tst_libraries)
qtzettel_add_test(tst_libraries)

if(QTZETTEL_LINT)
    qtzettel_lint_file(${CMAKE_CURRENT_SOURCE_DIR}/testhelpers.h)
endif()

# qtzettel_core_test(<name> [<library>...]) adds the test program <name> of the core, which also
# links each <library>.
function(qtzettel_core_test name)
    qt_add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE qtzettel_core Qt6::Test ${ARGN})
    qtzettel_checks(${name})
    qtzettel_add_test(${name})
endfunction()

qtzettel_core_test(tst_filenames)
qtzettel_core_test(tst_frontmatter)
qtzettel_core_test(tst_linkresolver Qt6::Sql)
qtzettel_core_test(tst_markdownparser)
qtzettel_core_test(tst_noteindex Qt6::Sql)
qtzettel_core_test(tst_notemetadata)
qtzettel_core_test(tst_notestore)
qtzettel_core_test(tst_recyclebin)
qtzettel_core_test(tst_repositoryconfig)
qtzettel_core_test(tst_repositoryregistry)
qtzettel_core_test(tst_searchquery Qt6::Sql)

add_test(NAME qmlpreview-maps-app-qml COMMAND ${CMAKE_COMMAND}
    -DRSP=$<TARGET_PROPERTY:QtZettel,BINARY_DIR>/.rcc/qmlpreview/$<CONFIG>/QtZettel.rsp
    -DSOURCE_DIR=${PROJECT_SOURCE_DIR}/src/app
    -P ${PROJECT_SOURCE_DIR}/cmake/QmlPreviewMapCheck.cmake)

if(ANDROID)
    set(app_apk $<TARGET_PROPERTY:QtZettel,BINARY_DIR>/android-build-QtZettel/QtZettel.apk)
    set(abi_libs lib/${CMAKE_ANDROID_ARCH_ABI})
    add_test(NAME app-apk-has-openssl COMMAND ${CMAKE_COMMAND}
        -DAPK=${app_apk} -DFILES=${abi_libs}/libssl_3.so,${abi_libs}/libcrypto_3.so
        -P ${PROJECT_SOURCE_DIR}/cmake/ApkContentsCheck.cmake)
    add_test(NAME app-apk-has-sqlite-driver COMMAND ${CMAKE_COMMAND}
        -DAPK=${app_apk}
        -DFILES=${abi_libs}/libplugins_sqldrivers_qsqlite_${CMAKE_ANDROID_ARCH_ABI}.so
        -P ${PROJECT_SOURCE_DIR}/cmake/ApkContentsCheck.cmake)
endif()
