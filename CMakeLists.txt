# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

cmake_minimum_required(VERSION 3.24)

project(TickTockPieEngine VERSION 0.1.0 LANGUAGES CXX)

# Minimums: the oldest stack the supported Plasma range can bring (see
# tick-tock-shell/docs/status.md, "Toolchain minimums", an open point).
set(QT_MIN_VERSION "6.8.0")
set(KF_MIN_VERSION "6.13.0")

find_package(ECM ${KF_MIN_VERSION} REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs6)
include(KDECompilerSettings NO_POLICY_SCOPE)
if(PROJECT_IS_TOP_LEVEL)
    # Global settings (uninstall target, output folders) belong to the top level
    # only; tick-tock-shell includes this project with FetchContent.
    include(KDECMakeSettings)
endif()
include(ECMSetupVersion)
include(ECMQmlModule)
include(CMakePackageConfigHelpers)
include(FeatureSummary)

set(CMAKE_CXX_STANDARD 20)
# Strict Qt string casts on every target, tests included: Debian 13's ECM sets
# them and Arch's did not, so only the Debian leg caught a C string passed as
# a QString (pie-engine#100, timepiece#125). Set here, every CI leg does.
add_compile_definitions(QT_NO_CAST_FROM_ASCII QT_NO_CAST_TO_ASCII QT_NO_URL_CAST_FROM_STRING)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(TICKTOCK_BUILD_RENDERER "Build the renderer layer (QML module on Qt Quick)" ON)
option(TICKTOCK_BUILD_HOST "Build the Plasma host layer where a component has one" ON)

ecm_setup_version(PROJECT
    VARIABLE_PREFIX TICKTOCK_PIEENGINE
    VERSION_HEADER "${CMAKE_CURRENT_BINARY_DIR}/src/core/ticktock_pieengine_version.h"
    PACKAGE_VERSION_FILE "${CMAKE_CURRENT_BINARY_DIR}/TickTockPieEngineConfigVersion.cmake"
    COMPATIBILITY SameMinorVersion
)

# Core layer: the C++ standard library, and Qt Core inside the format reader
# only; no Qt GUI and no Plasma (KDE foundations p. 10).
find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core)
add_subdirectory(src/core)
# The shared crash-loop guard: a header on Qt Core (docs/crashguard.md).
add_subdirectory(src/crashguard)

# Renderer layer: a QML module on Qt 6 and KDE Frameworks (KConfig keeps the
# remembered zoom, src/renderer/rememberedzoom.h; KI18n translates the few
# words the engine itself shows, such as the hub's "N on").
if(TICKTOCK_BUILD_RENDERER)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core Qml Quick DBus)
    find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS Config I18n)
    add_subdirectory(src/renderer)
endif()

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

# Exported, versioned CMake package: find_package(TickTockPieEngine 0.1 REQUIRED)
set(CMAKECONFIG_INSTALL_DIR "${KDE_INSTALL_CMAKEPACKAGEDIR}/TickTockPieEngine")
configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/TickTockPieEngineConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/TickTockPieEngineConfig.cmake"
    INSTALL_DESTINATION "${CMAKECONFIG_INSTALL_DIR}"
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/TickTockPieEngineConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/TickTockPieEngineConfigVersion.cmake"
    DESTINATION "${CMAKECONFIG_INSTALL_DIR}"
)
install(EXPORT TickTockPieEngineTargets
    NAMESPACE TickTock::
    FILE TickTockPieEngineTargets.cmake
    DESTINATION "${CMAKECONFIG_INSTALL_DIR}"
)

if(PROJECT_IS_TOP_LEVEL)
    feature_summary(WHAT ALL INCLUDE_QUIET_PACKAGES FATAL_ON_MISSING_REQUIRED_PACKAGES)
endif()
