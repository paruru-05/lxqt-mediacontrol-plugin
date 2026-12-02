cmake_minimum_required(VERSION 3.18)
project(mediacontrol LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets DBus Network)
find_package(lxqt 2.3 REQUIRED)

add_library(mediacontrol MODULE
    mediacontrol.h
    mediacontrol.cpp
)

target_include_directories(mediacontrol PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(mediacontrol PRIVATE
    Qt6::Widgets
    Qt6::DBus
    Qt6::Network
    lxqt
)

install(TARGETS mediacontrol DESTINATION ${CMAKE_INSTALL_LIBDIR}/lxqt-panel)
install(FILES resources/mediacontrol.desktop DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/lxqt/lxqt-panel)
