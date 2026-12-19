cmake_minimum_required(VERSION 3.16)
project(Capricorn VERSION 0.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets)

add_executable(Capricorn
    main.cpp
    mainwindow.cpp
    mainwindow.h
    codeeditor.cpp
    codeeditor.h
    cpphighlighter.cpp
    cpphighlighter.h
    mainwindow.ui
)
target_link_libraries(Capricorn PRIVATE Qt${QT_VERSION_MAJOR}::Widgets)

# Optional bundled GitHub CLI. Place the platform-specific executable at
# <application directory>/tools/gh before packaging; no separate system install is needed.
install(TARGETS Capricorn RUNTIME DESTINATION .)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tools/gh")
    install(PROGRAMS "${CMAKE_CURRENT_SOURCE_DIR}/tools/gh" DESTINATION tools)
endif()
