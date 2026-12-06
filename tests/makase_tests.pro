QT += core gui quick quickcontrols2 testlib
CONFIG += c++17 testcase
TARGET = makase_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/agents.h ../src/backend.h ../src/projects.h ../src/store.h ../src/theme.h ../src/translator.h
SOURCES += makase_tests.cpp ../src/agents.cpp ../src/backend.cpp ../src/projects.cpp ../src/store.cpp ../src/theme.cpp ../src/translator.cpp
RESOURCES += ../src/resources.qrc
