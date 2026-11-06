QT += core gui widgets network testlib

CONFIG += console c++11
CONFIG -= app_bundle

TARGET = tst_stage3_client

INCLUDEPATH += ../..

SOURCES += \
    tst_stage3_client.cpp \
    ../../mainwindow.cpp \
    ../../tcpdatasource.cpp \
    ../../protocolparser.cpp \
    ../../chartwidget.cpp

HEADERS += \
    ../../mainwindow.h \
    ../../tcpdatasource.h \
    ../../protocolparser.h \
    ../../chartwidget.h

FORMS += ../../mainwindow.ui
