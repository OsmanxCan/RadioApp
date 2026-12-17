cmake_minimum_required(VERSION 3.16)

project(RadioApp VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)

find_package(Qt6 REQUIRED COMPONENTS Quick Multimedia Network)

qt_standard_project_setup(REQUIRES 6.10)

qt_add_executable(appRadioApp
    main.cpp
    $<$<BOOL:${WIN32}>:appicon.rc>
    radiomanager.cpp
    icymetadatareader.cpp
    updatechecker.cpp
)

target_compile_definitions(appRadioApp PRIVATE APP_VERSION="${PROJECT_VERSION}")

qt_add_qml_module(appRadioApp
    URI RadioApp
    QML_FILES
        Main.qml
        DiscoverPage.qml
        LibraryPage.qml
        StationLogo.qml
    SOURCES
        radiomanager.h
        updatechecker.h
    RESOURCES
        background.png
        icons/play.svg
        icons/pause.svg
        icons/volume.svg
        icons/search.svg
        icons/library.svg
        icons/appicon.png
)

set_target_properties(appRadioApp PROPERTIES
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

target_link_libraries(appRadioApp
    PRIVATE Qt6::Quick
    Qt6::Multimedia
    Qt6::Network
)

install(TARGETS appRadioApp
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)