qt_add_library(qtzettel_base STATIC)
qt_add_qml_module(qtzettel_base
    URI QtZettel.Base
    QML_FILES
        AdaptiveDialog.qml BacklinksPanel.qml ConfigurationSection.qml ConfirmDialog.qml
        DocumentAction.qml DocumentPanel.qml DocumentView.qml FormatPage.qml IconButton.qml
        PanelList.qml
    SOURCES
        appconfiguration.cpp appconfiguration.h
        documentlinkmodels.cpp documentlinkmodels.h
        documentsaver.cpp documentsaver.h
        formatviews.cpp formatviews.h
        workspace.cpp workspace.h
        workspacemodel.cpp workspacemodel.h
)
target_include_directories(qtzettel_base PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(qtzettel_base
    PUBLIC Qt6::Quick Qt6::Network QtUiLib::QtUiLib qtzettel_core
    PRIVATE Qt6::Concurrent
)
qtzettel_checks(qtzettel_base)
