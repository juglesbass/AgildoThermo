cmake_minimum_required(VERSION 3.16)
project(agildothermo VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Concurrent)

add_executable(agildothermo
    main.cpp
    src/appbootstrap.cpp
    src/sensorsbackend.cpp
    src/sensorstrayicon.cpp
    src/thermoapplication.cpp
    src/configdialog.cpp
)

set(_thermo_icon_svg "${CMAKE_CURRENT_SOURCE_DIR}/data/icons/hicolor/scalable/apps/org.agildosoft.agildothermo.svg")
set_source_files_properties("${_thermo_icon_svg}" PROPERTIES QT_RESOURCE_ALIAS "org.agildosoft.agildothermo.svg")
set(_thermo_desktop "${CMAKE_CURRENT_SOURCE_DIR}/data/org.agildosoft.agildothermo.desktop")
set_source_files_properties("${_thermo_desktop}" PROPERTIES QT_RESOURCE_ALIAS "org.agildosoft.agildothermo.desktop")

qt_add_resources(agildothermo "thermo_icons"
    PREFIX "/icons"
    FILES "${_thermo_icon_svg}"
)
qt_add_resources(agildothermo "thermo_desktop"
    PREFIX "/data"
    FILES "${_thermo_desktop}"
)

target_include_directories(agildothermo PRIVATE src)

target_link_libraries(agildothermo PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Concurrent
)

include(GNUInstallDirs)

set(_icone_id org.agildosoft.agildothermo)

install(TARGETS agildothermo RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

install(FILES data/org.agildosoft.agildothermo.desktop
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications)

# Icone SVG + nome legado (autostart/menu antigo)
install(FILES "data/icons/hicolor/scalable/apps/${_icone_id}.svg"
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/scalable/apps)

# PNGs (gerar antes: bash packaging/gerar-icones.sh)
foreach(_tam IN ITEMS 16 22 24 32 48 64 128 256)
    set(_png "${CMAKE_CURRENT_SOURCE_DIR}/data/icons/hicolor/${_tam}x${_tam}/apps/${_icone_id}.png")
    if(EXISTS "${_png}")
        install(FILES "${_png}"
            DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/${_tam}x${_tam}/apps
            RENAME "${_icone_id}.png")
        install(FILES "${_png}"
            DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/${_tam}x${_tam}/apps
            RENAME "agildothermo.png")
    endif()
endforeach()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/data/pixmaps/${_icone_id}.png")
    install(FILES "data/pixmaps/${_icone_id}.png"
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/pixmaps)
    install(FILES "data/pixmaps/${_icone_id}.png"
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/pixmaps
        RENAME "agildothermo.png")
endif()
