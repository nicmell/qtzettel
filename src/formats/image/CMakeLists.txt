qtzettel_add_format(image
    SOURCES
        imagefile.cpp imagefile.h
        imageformat.cpp imageformat.h
        imageheader.cpp imageheader.h
        imageview.cpp imageview.h
    LIBRARIES Qt6::Gui Qt6::Concurrent
    QML_URI QtZettel.Images
    QML_FILES ImageView.qml
    ICONS arrow-clockwise corners-in image magnifying-glass-minus magnifying-glass-plus
)
