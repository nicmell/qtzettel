qt_add_library(qtzettel_ui STATIC)
qtuilib_phosphor_icons(phosphor_icons
    archive arrow-bend-up-right arrow-clockwise arrow-counter-clockwise arrow-down arrow-left
    arrow-u-up-left arrow-u-up-right arrow-up arrows-clockwise at bookmark-simple books
    brackets-curly brackets-square caret-down caret-right caret-up caret-up-down chat-centered-dots
    check-square checks clipboard clipboard-text code code-block copy corners-out
    dots-three-vertical eye eye-closed eye-slash file file-plus file-text folder folder-open
    folder-plus gear hash highlighter info lightning link list list-bullets list-numbers
    lock-simple magnifying-glass pencil-simple plus push-pin quotes rows scissors selection-all
    sidebar-simple sort-ascending sort-descending square squares-four table text-aa text-b text-h
    text-h-five text-h-four text-h-one text-h-six text-h-three text-h-two text-italic
    text-strikethrough text-subscript text-superscript text-t text-underline trash x
)
set(phosphor_license ${PROJECT_SOURCE_DIR}/external/qtuilib/node_modules/@phosphor-icons/core/LICENSE)
set_source_files_properties(${phosphor_license} PROPERTIES QT_RESOURCE_ALIAS icons/LICENSE)
qt_add_qml_module(qtzettel_ui
    URI QtZettel
    QML_FILES
        AdaptiveDialog.qml Breadcrumb.qml CloneDialog.qml CodeBlock.qml ConfigurationPage.qml
        ConfirmDialog.qml DestinationPicker.qml EditorToolbar.qml FolderRow.qml GitHubAccountPage.qml
        GitHubRepositoryPicker.qml GitSetupForm.qml HostKeyDialog.qml
        IconButton.qml KeyManagerPage.qml ImageBlock.qml Main.qml MarkdownView.qml NewNoteDialog.qml NoteEditor.qml
        NoteInfoDialog.qml NotePane.qml NoteRow.qml NotesListPane.qml PublishDialog.qml RecycleBinPage.qml
        RenameDialog.qml RepositoriesPage.qml RepositoryForm.qml ResetDialog.qml RightPanel.qml
        SearchResultRow.qml ShellState.qml SshKeyFields.qml Sidebar.qml SnippetsPage.qml SortMenu.qml
        SyncLogPage.qml SyncPage.qml SyncStoppedDialog.qml TableBlock.qml TextBlock.qml
    SOURCES
        appconfiguration.cpp appconfiguration.h
        attributemodel.cpp attributemodel.h
        binmodel.cpp binmodel.h
        codefont.cpp codefont.h
        destinationmodel.cpp destinationmodel.h
        documentsaver.cpp documentsaver.h
        editoractions.cpp editoractions.h
        editorcontroller.cpp editorcontroller.h
        githubcontroller.cpp githubcontroller.h
        githubrepositorymodel.cpp githubrepositorymodel.h
        keylistmodel.cpp keylistmodel.h
        linkrouter.cpp linkrouter.h
        markdownhighlighter.cpp markdownhighlighter.h
        notedocumentmodel.cpp notedocumentmodel.h
        notelinkmodels.cpp notelinkmodels.h
        notelistmodel.cpp notelistmodel.h
        notesession.cpp notesession.h
        opennote.cpp opennote.h
        outlinemodel.cpp outlinemodel.h
        pickermodel.cpp pickermodel.h
        repositoryeditor.cpp repositoryeditor.h
        repositorylistmodel.cpp repositorylistmodel.h
        searchcontroller.cpp searchcontroller.h
        searchresultmodel.cpp searchresultmodel.h
        richtextwriter.cpp richtextwriter.h
        snippetmodel.cpp snippetmodel.h
        synccontroller.cpp synccontroller.h
        workspace.cpp workspace.h
        workspacemodel.cpp workspacemodel.h
    RESOURCES ${phosphor_icons} ${phosphor_license}
)
target_include_directories(qtzettel_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(qtzettel_ui
    PUBLIC Qt6::Quick Qt6::Network QtUiLib::QtUiLib qtzettel_core qtzettel_markdown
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
    qtzettel_core qtzettel_markdown qtzettel_ui qtzettel_uiplugin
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
