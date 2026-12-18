# The format of the tests, which the option QTZETTEL_FORMAT_FAKE leaves out.
add_subdirectory(fakeformat)

qt_add_executable(tst_app tst_app.cpp)
set_target_properties(tst_app PROPERTIES MACOSX_BUNDLE FALSE)
target_link_libraries(tst_app PRIVATE
    qtzettel_formats qtzettel_ui qtzettel_uiplugin
    QtUiLibplugin StorageKit::StorageKit StorageKitplugin
    Qt6::QuickControls2 Qt6::QuickTest Qt6::Sql Qt6::Widgets Qt6::Test git2
)
if(TARGET qtzettel_fake)
    target_link_libraries(tst_app PRIVATE qtzettel_fake qtzettel_fakeplugin)
    target_compile_definitions(tst_app PRIVATE QTZETTEL_FAKE_FORMAT)
endif()
qtzettel_checks(tst_app)
qtzettel_add_test(tst_app)
set_tests_properties(tst_app PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

if(TARGET qtzettel_fake)
    qt_add_executable(tst_documentpane tst_documentpane.cpp)
    set_target_properties(tst_documentpane PROPERTIES MACOSX_BUNDLE FALSE)
    target_link_libraries(tst_documentpane PRIVATE
        qtzettel_fake qtzettel_fakeplugin qtzettel_formats qtzettel_ui qtzettel_uiplugin
        QtUiLibplugin StorageKit::StorageKit StorageKitplugin
        Qt6::QuickControls2 Qt6::QuickTest Qt6::Sql Qt6::Widgets Qt6::Test git2
    )
    qtzettel_checks(tst_documentpane)
    qtzettel_add_test(tst_documentpane)
    set_tests_properties(tst_documentpane PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
endif()

qt_add_executable(tst_screens tst_screens.cpp)
set_target_properties(tst_screens PROPERTIES MACOSX_BUNDLE FALSE)
target_link_libraries(tst_screens PRIVATE
    qtzettel_formats qtzettel_ui qtzettel_uiplugin
    QtUiLibplugin StorageKit::StorageKit StorageKitplugin
    Qt6::QuickControls2 Qt6::QuickTest Qt6::Sql Qt6::Widgets Qt6::Test git2
)
qtzettel_checks(tst_screens)
qtzettel_add_test(tst_screens)
set_tests_properties(tst_screens PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# Not a test: the measures of version 1, which README.md lists. Run it by hand on a release build.
qt_add_executable(bench_core bench_core.cpp)
set_target_properties(bench_core PROPERTIES MACOSX_BUNDLE FALSE)
target_link_libraries(bench_core PRIVATE
    qtzettel_formats qtzettel_ui qtzettel_uiplugin
    QtUiLibplugin StorageKit::StorageKit StorageKitplugin
    Qt6::QuickControls2 Qt6::Sql Qt6::Widgets Qt6::Test git2
)
qtzettel_checks(bench_core)

qt_add_executable(tst_libraries tst_libraries.cpp)
target_link_libraries(tst_libraries PRIVATE qtzettel_core git2 md4c Qt6::Test)
qtzettel_checks(tst_libraries)
qtzettel_add_test(tst_libraries)

qt_add_executable(tst_gitrepository tst_gitrepository.cpp)
target_link_libraries(tst_gitrepository PRIVATE qtzettel_core qtzettel_markdown git2 Qt6::Network Qt6::Test)
qtzettel_checks(tst_gitrepository)
qtzettel_add_test(tst_gitrepository)

# On Android, a program that links Qt Network and no Qt Gui gets no platform plugin in its APK.
# So the two programs below also link Qt Gui.
qt_add_executable(tst_gitcredentials tst_gitcredentials.cpp)
target_link_libraries(tst_gitcredentials PRIVATE qtzettel_core qtzettel_markdown git2 Qt6::Gui Qt6::Network Qt6::Test)
qtzettel_checks(tst_gitcredentials)
qtzettel_add_test(tst_gitcredentials)

qt_add_executable(tst_sshtransport tst_sshtransport.cpp)
target_link_libraries(tst_sshtransport PRIVATE qtzettel_core qtzettel_markdown git2 Qt6::Gui Qt6::Network Qt6::Test)
qtzettel_checks(tst_sshtransport)
qtzettel_add_test(tst_sshtransport)

qt_add_executable(tst_githubclient tst_githubclient.cpp)
target_link_libraries(tst_githubclient PRIVATE qtzettel_core Qt6::Gui Qt6::Network Qt6::Test)
qtzettel_checks(tst_githubclient)
qtzettel_add_test(tst_githubclient)

if(QTZETTEL_LINT)
    qtzettel_lint_file(${CMAKE_CURRENT_SOURCE_DIR}/appdata.h)
    qtzettel_lint_file(${CMAKE_CURRENT_SOURCE_DIR}/appwindow.h)
    qtzettel_lint_file(${CMAKE_CURRENT_SOURCE_DIR}/benchrepository.h)
    qtzettel_lint_file(${CMAKE_CURRENT_SOURCE_DIR}/csvtesting.h)
    qtzettel_lint_file(${CMAKE_CURRENT_SOURCE_DIR}/githubtesting.h)
    qtzettel_lint_file(${CMAKE_CURRENT_SOURCE_DIR}/gittesting.h)
    qtzettel_lint_file(${CMAKE_CURRENT_SOURCE_DIR}/indexfixture.h)
    qtzettel_lint_file(${CMAKE_CURRENT_SOURCE_DIR}/noteformats.h)
    qtzettel_lint_file(${CMAKE_CURRENT_SOURCE_DIR}/sshkeys.h)
    qtzettel_lint_file(${CMAKE_CURRENT_SOURCE_DIR}/sshserver.h)
    qtzettel_lint_file(${CMAKE_CURRENT_SOURCE_DIR}/testhelpers.h)
endif()

function(qtzettel_core_test name)
    qt_add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE qtzettel_core Qt6::Test)
    qtzettel_checks(${name})
    qtzettel_add_test(${name})
endfunction()

function(qtzettel_markdown_test name)
    qtzettel_core_test(${name})
    target_link_libraries(${name} PRIVATE qtzettel_markdown)
endfunction()

# A program that links Qt Quick gets on Android only the plugins of the Qt modules that it links
# itself, so it links Qt Sql for the SQLite of the workspace.
function(qtzettel_ui_test name)
    qt_add_executable(${name} ${name}.cpp)
    set_target_properties(${name} PROPERTIES MACOSX_BUNDLE FALSE)
    target_link_libraries(${name} PRIVATE qtzettel_ui qtzettel_markdown Qt6::Sql Qt6::Test)
    qtzettel_checks(${name})
    qtzettel_add_test(${name})
endfunction()

qtzettel_ui_test(tst_editorcontroller)
qtzettel_ui_test(tst_markdownhighlighter)
qtzettel_ui_test(tst_notedocumentmodel)
qtzettel_ui_test(tst_notelistmodel)
qtzettel_ui_test(tst_repositorylistmodel)
qtzettel_ui_test(tst_rightpanel)
qtzettel_ui_test(tst_pickermodel)
qtzettel_ui_test(tst_searchcontroller)
target_link_libraries(tst_searchcontroller PRIVATE qtzettel_formats)
qtzettel_ui_test(tst_snippetmodel)
qtzettel_ui_test(tst_syncservice)
target_link_libraries(tst_syncservice PRIVATE git2)
qtzettel_ui_test(tst_viewer)
qtzettel_ui_test(tst_workspace)
set_tests_properties(tst_editorcontroller tst_markdownhighlighter tst_notedocumentmodel tst_syncservice
    tst_viewer
    PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.fonts.warning=false")

qtzettel_markdown_test(tst_documentindex)
target_link_libraries(tst_documentindex PRIVATE Qt6::Gui Qt6::Sql)
qtzettel_markdown_test(tst_filenames)
qtzettel_markdown_test(tst_filestore)
qtzettel_markdown_test(tst_formatregistry)
qtzettel_markdown_test(tst_frontmatter)
qtzettel_core_test(tst_importer)
qtzettel_markdown_test(tst_keymanager)
qtzettel_markdown_test(tst_linkformatter)
qtzettel_markdown_test(tst_linkresolver)
qtzettel_markdown_test(tst_markdownparser)
qtzettel_markdown_test(tst_notemetadata)
qtzettel_core_test(tst_recyclebin)
qtzettel_core_test(tst_repositoryconfig)
qtzettel_markdown_test(tst_repositoryregistry)
qtzettel_markdown_test(tst_searchquery)
qtzettel_markdown_test(tst_snippetstore)
qtzettel_core_test(tst_textfile)
qtzettel_markdown_test(tst_textops)
qtzettel_markdown_test(tst_triggerdetector)

if(TARGET qtzettel_csv)
    function(qtzettel_csv_test name)
        qtzettel_core_test(${name})
        target_link_libraries(${name} PRIVATE qtzettel_csv)
    endfunction()

    qtzettel_csv_test(tst_csvdetector)
    qtzettel_csv_test(tst_csvdocumentformat)
    qtzettel_csv_test(tst_csvfilemerge)
    qtzettel_csv_test(tst_csvreader)
    qtzettel_csv_test(tst_csvtable)
    qtzettel_csv_test(tst_csvtablemodel)

    qt_add_executable(tst_csvsession tst_csvsession.cpp)
    set_target_properties(tst_csvsession PROPERTIES MACOSX_BUNDLE FALSE)
    target_link_libraries(tst_csvsession PRIVATE
        qtzettel_csv qtzettel_markdown Qt6::Gui Qt6::Sql Qt6::Test
    )
    qtzettel_checks(tst_csvsession)
    qtzettel_add_test(tst_csvsession)
    set_tests_properties(tst_csvsession PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

    qt_add_executable(tst_csvview tst_csvview.cpp)
    set_target_properties(tst_csvview PROPERTIES MACOSX_BUNDLE FALSE)
    target_link_libraries(tst_csvview PRIVATE
        qtzettel_formats qtzettel_ui qtzettel_uiplugin
        QtUiLibplugin StorageKit::StorageKit StorageKitplugin
        Qt6::QuickControls2 Qt6::QuickTest Qt6::Sql Qt6::Widgets Qt6::Test git2
    )
    qtzettel_checks(tst_csvview)
    qtzettel_add_test(tst_csvview)
    set_tests_properties(tst_csvview PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

    target_link_libraries(tst_gitrepository PRIVATE qtzettel_csv)
    target_compile_definitions(tst_gitrepository PRIVATE QTZETTEL_FORMAT_CSV)
    target_compile_definitions(tst_searchcontroller PRIVATE QTZETTEL_FORMAT_CSV)
    target_compile_definitions(tst_app PRIVATE QTZETTEL_FORMAT_CSV)
    target_compile_definitions(tst_screens PRIVATE QTZETTEL_FORMAT_CSV)
    target_compile_definitions(bench_core PRIVATE QTZETTEL_FORMAT_CSV)
endif()

if(TARGET qtzettel_image)
    target_link_libraries(tst_gitrepository PRIVATE qtzettel_image)
    target_compile_definitions(tst_gitrepository PRIVATE QTZETTEL_FORMAT_IMAGE)
    target_compile_definitions(tst_screens PRIVATE QTZETTEL_FORMAT_IMAGE)
    target_compile_definitions(bench_core PRIVATE QTZETTEL_FORMAT_IMAGE)

    qt_add_executable(tst_imageview tst_imageview.cpp)
    set_target_properties(tst_imageview PROPERTIES MACOSX_BUNDLE FALSE)
    target_link_libraries(tst_imageview PRIVATE
        qtzettel_formats qtzettel_ui qtzettel_uiplugin
        QtUiLibplugin StorageKit::StorageKit StorageKitplugin
        Qt6::QuickControls2 Qt6::QuickTest Qt6::Sql Qt6::Widgets Qt6::Test git2
    )
    qtzettel_checks(tst_imageview)
    qtzettel_add_test(tst_imageview)
    set_tests_properties(tst_imageview PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
endif()

if(TARGET qtzettel_pdf)
    qt_add_executable(tst_pdffile tst_pdffile.cpp)
    set_target_properties(tst_pdffile PROPERTIES MACOSX_BUNDLE FALSE)
    target_link_libraries(tst_pdffile PRIVATE qtzettel_pdf qtzettel_markdown Qt6::Sql Qt6::Test)
    qt_add_resources(tst_pdffile pdfdata PREFIX / FILES
        data/pdf/letters.pdf data/pdf/letters-and-one.pdf data/pdf/locked.pdf
        data/pdf/locked-one-page.pdf data/pdf/marks.pdf
        data/pdf/outline.pdf)
    qtzettel_checks(tst_pdffile)
    qtzettel_add_test(tst_pdffile)
    set_tests_properties(tst_pdffile PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

    target_link_libraries(tst_gitrepository PRIVATE qtzettel_pdf)
    target_compile_definitions(tst_gitrepository PRIVATE QTZETTEL_FORMAT_PDF)
    target_compile_definitions(tst_app PRIVATE QTZETTEL_FORMAT_PDF)
    qt_add_resources(tst_app appdata_pdf PREFIX / FILES data/pdf/outline.pdf)
    target_compile_definitions(tst_screens PRIVATE QTZETTEL_FORMAT_PDF)
    qt_add_resources(tst_screens screensdata_pdf PREFIX / FILES
        data/pdf/letters.pdf data/pdf/locked.pdf data/pdf/outline.pdf
        data/pdf/unsupported.pdf)
    target_compile_definitions(bench_core PRIVATE QTZETTEL_FORMAT_PDF)

    qt_add_executable(tst_pdfview tst_pdfview.cpp)
    set_target_properties(tst_pdfview PROPERTIES MACOSX_BUNDLE FALSE)
    target_link_libraries(tst_pdfview PRIVATE
        qtzettel_formats qtzettel_ui qtzettel_uiplugin
        QtUiLibplugin StorageKit::StorageKit StorageKitplugin
        Qt6::QuickControls2 Qt6::QuickTest Qt6::Sql Qt6::Widgets Qt6::Test git2
    )
    target_link_libraries(tst_pdfview PRIVATE qtzettel_pdf)
    qt_add_resources(tst_pdfview pdfviewdata PREFIX / FILES
        data/pdf/outline.pdf data/pdf/locked.pdf data/pdf/numbered.pdf)
    qtzettel_checks(tst_pdfview)
    qtzettel_add_test(tst_pdfview)
    set_tests_properties(tst_pdfview PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
endif()

# The project of tests/cmake/formatlinks has a format that links another one through a library.
add_test(NAME format-links-a-format COMMAND ${CMAKE_COMMAND} --fresh
    -S ${CMAKE_CURRENT_SOURCE_DIR}/cmake/formatlinks -B ${CMAKE_CURRENT_BINARY_DIR}/formatlinks
    -G ${CMAKE_GENERATOR} -DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}
    -DQTZETTEL_SOURCE_DIR=${PROJECT_SOURCE_DIR})
set_tests_properties(format-links-a-format PROPERTIES
    PASS_REGULAR_EXPRESSION "The format qtzettel_beta links qtzettel_alpha")

add_test(NAME qmlpreview-maps-app-qml COMMAND ${CMAKE_COMMAND}
    -DRSP=$<TARGET_PROPERTY:QtZettel,BINARY_DIR>/.rcc/qmlpreview/$<CONFIG>/QtZettel.rsp
    -DSOURCE_DIR=${PROJECT_SOURCE_DIR}/src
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
    if(TARGET qtzettel_image)
        add_test(NAME app-apk-has-image-plugins COMMAND ${CMAKE_COMMAND}
            -DAPK=${app_apk}
            -DFILES=${abi_libs}/libplugins_imageformats_qwebp_${CMAKE_ANDROID_ARCH_ABI}.so,${abi_libs}/libplugins_imageformats_qtiff_${CMAKE_ANDROID_ARCH_ABI}.so,${abi_libs}/libplugins_imageformats_qjpeg_${CMAKE_ANDROID_ARCH_ABI}.so,${abi_libs}/libplugins_imageformats_qgif_${CMAKE_ANDROID_ARCH_ABI}.so,${abi_libs}/libplugins_imageformats_qsvg_${CMAKE_ANDROID_ARCH_ABI}.so
            -P ${PROJECT_SOURCE_DIR}/cmake/ApkContentsCheck.cmake)
    endif()
    if(TARGET qtzettel_pdf)
        add_test(NAME app-apk-has-qt-pdf COMMAND ${CMAKE_COMMAND}
            -DAPK=${app_apk} -DFILES=${abi_libs}/libQt6Pdf_${CMAKE_ANDROID_ARCH_ABI}.so
            -P ${PROJECT_SOURCE_DIR}/cmake/ApkContentsCheck.cmake)
    endif()

    # The offscreen platform looks for its fonts in a folder of the APK, which has none.
    get_property(tests DIRECTORY PROPERTY TESTS)
    foreach(test IN LISTS tests)
        get_test_property(${test} ENVIRONMENT environment)
        if("QT_QPA_PLATFORM=offscreen" IN_LIST environment)
            set_property(TEST ${test} APPEND PROPERTY ENVIRONMENT QT_QPA_FONTDIR=/system/fonts)
        endif()
    endforeach()
endif()
