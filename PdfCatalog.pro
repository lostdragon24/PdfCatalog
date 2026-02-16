QT += core widgets sql webenginewidgets
CONFIG += c++11

TARGET = PdfCatalog
TEMPLATE = app

SOURCES += \
    main.cpp \
    mainwindow.cpp \
    pdfmanager.cpp \
    database.cpp \
    compressdialog.cpp

HEADERS += \
    mainwindow.h \
    pdfmanager.h \
    database.h \
    compressdialog.h

FORMS += \
    mainwindow.ui \
    compressdialog.ui

DEFINES += QT_DEPRECATED_WARNINGS
INCLUDEPATH += .
