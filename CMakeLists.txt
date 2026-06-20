cmake_minimum_required(VERSION 3.16)
project(DocumentScanner LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Sql)
find_package(OpenCV REQUIRED)

include_directories(${OpenCV_INCLUDE_DIRS})
include_directories(${CMAKE_SOURCE_DIR}/src)

set(PROJECT_SOURCES
    src/main.cpp
    src/mainwindow.cpp
    src/mainwindow.h
    src/mainwindow.ui
    src/imagescanner.cpp
    src/imagescanner.h
    src/ocrexporter.cpp
    src/ocrexporter.h
    src/historydatabase.cpp
    src/historydatabase.h
    src/historydialog.cpp
    src/historydialog.h
    src/historydialog.ui
)

add_executable(DocumentScanner ${PROJECT_SOURCES})

target_link_libraries(DocumentScanner PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Sql
    ${OpenCV_LIBS}
)

if(WIN32)
    set_target_properties(DocumentScanner PROPERTIES
        WIN32_EXECUTABLE TRUE
    )
endif()
