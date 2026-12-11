qt_add_executable(tst_app tst_app.cpp)
set_target_properties(tst_app PROPERTIES MACOSX_BUNDLE FALSE)
target_link_libraries(tst_app PRIVATE
    qtzettel_ui qtzettel_uiplugin
    QtUiLibplugin StorageKit::StorageKit StorageKitplugin
    Qt6::QuickControls2 Qt6::Widgets Qt6::Test
)
qtzettel_checks(tst_app)

add_test(NAME tst_app COMMAND tst_app)
set_tests_properties(tst_app PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.fonts.warning=false")

qt_add_executable(tst_libraries tst_libraries.cpp)
target_link_libraries(tst_libraries PRIVATE qtzettel_core git2 md4c Qt6::Test)
qtzettel_checks(tst_libraries)

add_test(NAME tst_libraries COMMAND tst_libraries)

if(QTZETTEL_LINT)
    qtzettel_lint_file(${CMAKE_CURRENT_SOURCE_DIR}/testhelpers.h)
endif()

function(qtzettel_core_test name)
    qt_add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE qtzettel_core Qt6::Test)
    qtzettel_checks(${name})
    add_test(NAME ${name} COMMAND ${name})
endfunction()

qtzettel_core_test(tst_dateformatter)
qtzettel_core_test(tst_filenames)
qtzettel_core_test(tst_notestore)
qtzettel_core_test(tst_recyclebin)
qtzettel_core_test(tst_repositoryconfig)
qtzettel_core_test(tst_repositoryregistry)

add_test(NAME qmlpreview-maps-app-qml COMMAND ${CMAKE_COMMAND}
    -DRSP=$<TARGET_PROPERTY:QtZettel,BINARY_DIR>/.rcc/qmlpreview/$<CONFIG>/QtZettel.rsp
    -DSOURCE_DIR=${PROJECT_SOURCE_DIR}/src/app
    -P ${PROJECT_SOURCE_DIR}/cmake/QmlPreviewMapCheck.cmake)
