# The formats of the build, each with its QML plugin. On Android, each program links the Qt modules
# that it needs itself, so they link publicly.
add_library(qtzettel_formats STATIC formats.cpp formats.h)
target_include_directories(qtzettel_formats PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(qtzettel_formats
    PUBLIC qtzettel_base qtzettel_baseplugin qtzettel_markdown qtzettel_markdownplugin
)
# A build can leave out each of these formats. The ones that it has join the app, and their QML
# modules join the resource map below.
set(format_modules)
foreach(format IN ITEMS csv image pdf)
    if(NOT TARGET qtzettel_${format})
        continue()
    endif()
    string(TOUPPER ${format} format_upper)
    target_link_libraries(qtzettel_formats PUBLIC qtzettel_${format})
    target_compile_definitions(qtzettel_formats PRIVATE QTZETTEL_FORMAT_${format_upper})
    if(TARGET qtzettel_${format}plugin)
        target_link_libraries(qtzettel_formats PUBLIC qtzettel_${format}plugin)
        list(APPEND format_modules qtzettel_${format})
    endif()
endforeach()
qtzettel_checks(qtzettel_formats)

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
    qtzettel_core qtzettel_formats qtzettel_ui qtzettel_uiplugin
    QtUiLibplugin StorageKit::StorageKit StorageKitplugin
    Qt6::QuickControls2 Qt6::Sql Qt6::Widgets
)
qtzettel_checks(QtZettel)

# Qt writes the resource map of qmlpreview only for an executable that owns QML files. It joins the
# resources of each QML module of the project.
set(qrc_files)
foreach(module IN ITEMS qtzettel_ui qtzettel_base qtzettel_markdown ${format_modules})
    list(APPEND qrc_files $<TARGET_PROPERTY:${module},_qt_generated_qrc_files>)
endforeach()
file(GENERATE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/.rcc/qmlpreview/$<CONFIG>/QtZettel.rsp
    CONTENT "--resource\n$<JOIN:${qrc_files},\n--resource\n>\n")

install(TARGETS QtZettel
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
