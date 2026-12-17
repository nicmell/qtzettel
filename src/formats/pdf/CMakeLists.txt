qtzettel_add_format(pdf
    SOURCES
        pageimagerequest.cpp pageimagerequest.h
        pdfengine.cpp pdfengine.h
        pdffile.cpp pdffile.h
        pdffinder.cpp pdffinder.h
        pdfformat.cpp pdfformat.h
        pdfimageprovider.cpp pdfimageprovider.h
        pdflastplace.cpp pdflastplace.h
        pdfoutlinemodel.cpp pdfoutlinemodel.h
        pdfpagemodel.cpp pdfpagemodel.h
        pdfselection.cpp pdfselection.h
        pdfview.cpp pdfview.h
    QML_URI QtZettel.Pdf
    QML_FILES
        PdfLinkDialog.qml
        PdfOutlinePanel.qml
        PdfPage.qml
        PdfPages.qml
        PdfPagesPanel.qml
        PdfPasswordDialog.qml
        PdfView.qml
        PdfViewState.qml
    ICONS
        arrow-clockwise arrows-out-line-horizontal caret-down caret-up corners-in file-pdf
        magnifying-glass magnifying-glass-minus magnifying-glass-plus moon x
)
if(TARGET qtzettel_pdf)
    target_link_libraries(qtzettel_pdf PUBLIC Qt6::Pdf)
endif()
