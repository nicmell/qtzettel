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
