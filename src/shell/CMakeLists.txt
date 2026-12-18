qt_add_library(qtzettel_ui STATIC)
qtuilib_phosphor_icons(phosphor_icons
    archive arrow-bend-up-right arrow-clockwise arrow-counter-clockwise arrow-down arrow-left
    arrow-up arrows-clockwise bookmark-simple books caret-right caret-up-down copy
    dots-three-vertical eye eye-slash file-arrow-down file-plus folder folder-open folder-plus
    gear info lightning list magnifying-glass plus push-pin rows sidebar-simple sort-ascending
    sort-descending trash x
)
set(phosphor_license ${PROJECT_SOURCE_DIR}/external/qtuilib/node_modules/@phosphor-icons/core/LICENSE)
set_source_files_properties(${phosphor_license} PROPERTIES QT_RESOURCE_ALIAS icons/LICENSE)
qt_add_qml_module(qtzettel_ui
    URI QtZettel
    QML_FILES
        Breadcrumb.qml CloneDialog.qml ConfigurationPage.qml DestinationPicker.qml
        DocumentInfoDialog.qml DocumentPane.qml FolderRow.qml GitHubAccountPage.qml
        GitHubRepositoryPicker.qml GitSetupForm.qml HostKeyDialog.qml ImportQuestionDialog.qml
        KeyManagerPage.qml Main.qml NewDocumentDialog.qml NoteRow.qml NotesListPane.qml
        PublishDialog.qml RecycleBinPage.qml RenameDialog.qml RepositoriesPage.qml
        RepositoryForm.qml ResetDialog.qml RightPanel.qml
        SearchResultRow.qml ShellState.qml Sidebar.qml SortMenu.qml SshKeyFields.qml
        SyncLogPage.qml SyncPage.qml SyncStoppedDialog.qml
    SOURCES
        attributemodel.cpp attributemodel.h
        backkey.cpp backkey.h
        binmodel.cpp binmodel.h
        destinationmodel.cpp destinationmodel.h
        documentfile.cpp documentfile.h
        githubcontroller.cpp githubcontroller.h
        githubrepositorymodel.cpp githubrepositorymodel.h
        importcontroller.cpp importcontroller.h
        keylistmodel.cpp keylistmodel.h
        notelistmodel.cpp notelistmodel.h
        opendocument.cpp opendocument.h
        repositoryeditor.cpp repositoryeditor.h
        repositorylistmodel.cpp repositorylistmodel.h
        searchcontroller.cpp searchcontroller.h
        searchresultmodel.cpp searchresultmodel.h
        synccontroller.cpp synccontroller.h
    RESOURCES ${phosphor_icons} ${phosphor_license}
    DEPENDENCIES QtZettel.Base
)
target_include_directories(qtzettel_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(qtzettel_ui
    PUBLIC Qt6::Quick Qt6::Network QtUiLib::QtUiLib qtzettel_base
    PRIVATE Qt6::Concurrent
)
qtzettel_checks(qtzettel_ui)
