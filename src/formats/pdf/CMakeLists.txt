qtzettel_add_format(pdf
    SOURCES
        pageimagerequest.cpp pageimagerequest.h
        pdfengine.cpp pdfengine.h
        pdffile.cpp pdffile.h
        pdfformat.cpp pdfformat.h
        pdfimageprovider.cpp pdfimageprovider.h
        pdfpagemodel.cpp pdfpagemodel.h
        pdfselection.cpp pdfselection.h
        pdfview.cpp pdfview.h
    QML_URI QtZettel.Pdf
    QML_FILES
        PdfLinkDialog.qml
        PdfPage.qml
        PdfPages.qml
        PdfPasswordDialog.qml
        PdfView.qml
        PdfViewState.qml
    ICONS
        arrow-clockwise arrows-out-line-horizontal corners-in file-pdf magnifying-glass-minus
        magnifying-glass-plus moon
)
if(TARGET qtzettel_pdf)
    target_link_libraries(qtzettel_pdf PUBLIC Qt6::Pdf)
endif()
