qt_add_library(qtzettel_ui STATIC)
qt_add_qml_module(qtzettel_ui
    URI QtZettel
    QML_FILES Main.qml
)
target_link_libraries(qtzettel_ui PUBLIC Qt6::Quick QtUiLib::QtUiLib)
qtzettel_checks(qtzettel_ui)

qt_add_executable(QtZettel main.cpp)
set_target_properties(QtZettel PROPERTIES
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE_COPYRIGHT ""
    MACOSX_BUNDLE_ICON_FILE ""
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)
target_link_libraries(QtZettel PRIVATE
    qtzettel_ui qtzettel_uiplugin
    QtUiLibplugin StorageKit::StorageKit StorageKitplugin
    Qt6::QuickControls2 Qt6::Widgets
)
qtzettel_checks(QtZettel)

install(TARGETS QtZettel
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
