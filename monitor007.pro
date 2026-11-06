QT       += core gui network

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++11

DEFINES += QT_DEPRECATED_WARNINGS

SOURCES += \
    main.cpp \
    mainwindow.cpp \
    tcpdatasource.cpp \
    protocolparser.cpp \
    chartwidget.cpp

HEADERS += \
    mainwindow.h \
    tcpdatasource.h \
    protocolparser.h \
    chartwidget.h

FORMS += \
    mainwindow.ui
