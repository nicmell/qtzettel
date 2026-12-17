qtzettel_add_format(pdf
    SOURCES
        pageimagerequest.cpp pageimagerequest.h
        pdfengine.cpp pdfengine.h
        pdffile.cpp pdffile.h
        pdfformat.cpp pdfformat.h
        pdfimageprovider.cpp pdfimageprovider.h
        pdfpagemodel.cpp pdfpagemodel.h
    QML_URI QtZettel.Pdf
)
if(TARGET qtzettel_pdf)
    target_link_libraries(qtzettel_pdf PUBLIC Qt6::Pdf)
endif()
