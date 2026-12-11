cmake_minimum_required(VERSION 3.20)
project(ktorrentsearch-qt VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(QT_MIN_VERSION "6.7.0")
set(KF_MIN_VERSION "6.0.0")
set(QT_MAJOR_VERSION 6)

find_package(ECM ${KF_MIN_VERSION} REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(FeatureSummary)

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS
    Core
    Gui
    Widgets
    Network
    Test
)

find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS
    CoreAddons
    I18n
    KIO
    WidgetsAddons
)

add_library(ktorrentsearch_qt_core STATIC
    src/torrentmodel.h
    src/torrentmodel.cpp
    src/torrentenginemanager.h
    src/torrentenginemanager.cpp
    src/torrentclientlauncher.h
    src/torrentclientlauncher.cpp
    src/torrentsearchbackend.h
    src/torrentsearchbackend.cpp
    src/enginesettingsdialog.h
    src/enginesettingsdialog.cpp
    src/mainwindow.h
    src/mainwindow.cpp
)

target_include_directories(ktorrentsearch_qt_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(ktorrentsearch_qt_core PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    KF6::CoreAddons
    KF6::I18n
    KF6::KIOGui
    KF6::WidgetsAddons
)

add_executable(ktorrentsearch-qt
    src/main.cpp
)

target_link_libraries(ktorrentsearch-qt PRIVATE
    ktorrentsearch_qt_core
)

install(TARGETS ktorrentsearch-qt ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(DIRECTORY data/nova3
    DESTINATION ${KDE_INSTALL_DATADIR}/ktorrentsearch-qt
    PATTERN "__pycache__" EXCLUDE
    PATTERN "*.pyc" EXCLUDE
    PATTERN "*.pyo" EXCLUDE
)
# Generar el .desktop con la ruta absoluta del binario: así funciona desde el
# lanzador aunque el prefijo sea ~/.local y ~/.local/bin no esté en el PATH
# de la sesión gráfica.
configure_file(data/org.cesar.ktorrentsearch-qt.desktop
    ${CMAKE_CURRENT_BINARY_DIR}/org.cesar.ktorrentsearch-qt.desktop @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.cesar.ktorrentsearch-qt.desktop
    DESTINATION ${KDE_INSTALL_APPDIR})
install(FILES data/org.cesar.ktorrentsearch-qt.svg
    DESTINATION ${KDE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

feature_summary(WHAT ALL FATAL_ON_MISSING_REQUIRED_PACKAGES)
