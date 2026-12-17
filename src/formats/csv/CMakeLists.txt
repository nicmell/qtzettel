qtzettel_add_format(csv
    SOURCES
        csvdetector.cpp csvdetector.h
        csvdocumentformat.cpp csvdocumentformat.h
        csvencoding.cpp csvencoding.h
        csvfilemerge.cpp csvfilemerge.h
        csvformat.cpp csvformat.h
        csvreader.cpp csvreader.h
        csvsession.cpp csvsession.h
        csvtable.cpp csvtable.h
        csvtablemodel.cpp csvtablemodel.h
        csvview.cpp csvview.h
    LIBRARIES Qt6::Gui
    QML_URI QtZettel.Csv
    QML_FILES
        CsvCellEditor.qml CsvConvertDialog.qml CsvFormatControls.qml CsvGrid.qml
        CsvView.qml
    ICONS arrow-clockwise arrow-counter-clockwise table
)
