cmake_minimum_required(VERSION 3.18)
project(mediacontrol VERSION 0.2.0 LANGUAGES CXX)

include(CTest)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

include(GNUInstallDirs)

find_package(Qt6 REQUIRED COMPONENTS Widgets DBus Network)
find_package(Qt6 QUIET COMPONENTS LinguistTools)
find_package(lxqt 2.3 REQUIRED)

add_library(mediacontrol MODULE
    mediacontrol.h
    mediacontrol.cpp
    playerselection.h
)

target_include_directories(mediacontrol PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(mediacontrol PRIVATE
    Qt6::Widgets
    Qt6::DBus
    Qt6::Network
    lxqt
)

if (Qt6LinguistTools_FOUND)
    qt_add_translations(mediacontrol
        TS_FILES i18n/mediacontrol_ja.ts
    )
else()
    message(STATUS "Qt6 LinguistTools not found - building without translations")
endif()

if (BUILD_TESTING)
    find_package(Qt6 QUIET COMPONENTS Test)
    if (TARGET Qt6::Test)
        add_executable(test_playerselection tests/test_playerselection.cpp)
        target_include_directories(test_playerselection PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
        target_link_libraries(test_playerselection PRIVATE Qt6::Test)
        add_test(NAME playerselection COMMAND test_playerselection)
    endif()
endif()

install(TARGETS mediacontrol DESTINATION ${CMAKE_INSTALL_LIBDIR}/lxqt-panel)
install(FILES resources/mediacontrol.desktop DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/lxqt/lxqt-panel)
