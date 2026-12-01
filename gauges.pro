QT += core gui qml quick quickcontrols2 network

CONFIG += c++17 release
TARGET = gauges
TEMPLATE = app

HEADERS += \
    src/backend.h \
    src/dashboard.h \
    src/instruments.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/dashboard.cpp \
    src/instruments.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
