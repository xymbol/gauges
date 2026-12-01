QT += core gui quick quickcontrols2 network testlib
CONFIG += c++17 testcase
TARGET = gauges_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/backend.h ../src/dashboard.h ../src/instruments.h ../src/theme.h ../src/translator.h
SOURCES += gauges_tests.cpp ../src/backend.cpp ../src/dashboard.cpp ../src/instruments.cpp ../src/theme.cpp ../src/translator.cpp
DEFINES += SRCDIR=\\\"$$PWD/../src/\\\"
