QT += core gui qml quick quickcontrols2

CONFIG += c++17 release
TARGET = makase
TEMPLATE = app

HEADERS += \
    src/agents.h \
    src/backend.h \
    src/projects.h \
    src/store.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/agents.cpp \
    src/backend.cpp \
    src/projects.cpp \
    src/store.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
