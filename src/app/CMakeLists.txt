qt_add_library(qtzettel_ui STATIC)
qtuilib_phosphor_icons(phosphor_icons
    arrow-clockwise arrow-left caret-right file file-text folder list magnifying-glass rows
    sort-ascending sort-descending
)
set(phosphor_license ${PROJECT_SOURCE_DIR}/external/qtuilib/node_modules/@phosphor-icons/core/LICENSE)
set_source_files_properties(${phosphor_license} PROPERTIES QT_RESOURCE_ALIAS icons/LICENSE)
qt_add_qml_module(qtzettel_ui
    URI QtZettel
    QML_FILES
        Breadcrumb.qml FolderRow.qml Main.qml NotePane.qml NoteRow.qml NotesListPane.qml
        RightPanel.qml ShellState.qml Sidebar.qml
    SOURCES
        appconfiguration.cpp appconfiguration.h
        notelistmodel.cpp notelistmodel.h
        workspace.cpp workspace.h
    RESOURCES ${phosphor_icons} ${phosphor_license}
)
target_include_directories(qtzettel_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(qtzettel_ui
    PUBLIC Qt6::Quick QtUiLib::QtUiLib qtzettel_core
    PRIVATE Qt6::Concurrent
)
qtzettel_checks(qtzettel_ui)

qt_add_executable(QtZettel main.cpp)
set_target_properties(QtZettel PROPERTIES
    MACOSX_BUNDLE_GUI_IDENTIFIER io.github.nicmell.qtzettel
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE_COPYRIGHT ""
    MACOSX_BUNDLE_ICON_FILE ""
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)
target_link_libraries(QtZettel PRIVATE
    qtzettel_core qtzettel_ui qtzettel_uiplugin
    QtUiLibplugin StorageKit::StorageKit StorageKitplugin
    Qt6::QuickControls2 Qt6::Sql Qt6::Widgets
)
qtzettel_checks(QtZettel)

# Qt writes the resource map of qmlpreview only for an executable that owns QML files.
set(qrc_files $<TARGET_PROPERTY:qtzettel_ui,_qt_generated_qrc_files>)
file(GENERATE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/.rcc/qmlpreview/$<CONFIG>/QtZettel.rsp
    CONTENT "--resource\n$<JOIN:${qrc_files},\n--resource\n>\n")

install(TARGETS QtZettel
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
