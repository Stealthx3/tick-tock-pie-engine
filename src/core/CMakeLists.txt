# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

add_library(tick_tock_pieengine_core STATIC
    version.cpp
    menu.cpp
    menuformat.cpp
    geometry.cpp
    statemachine.cpp
)
add_library(TickTock::PieEngineCore ALIAS tick_tock_pieengine_core)
set_target_properties(tick_tock_pieengine_core PROPERTIES
    EXPORT_NAME PieEngineCore
    POSITION_INDEPENDENT_CODE ON
)
target_include_directories(tick_tock_pieengine_core PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>"
    "$<INSTALL_INTERFACE:${KDE_INSTALL_INCLUDEDIR}/TickTock/PieEngine>"
)
target_compile_features(tick_tock_pieengine_core PUBLIC cxx_std_20)
# Qt Core only, and only inside menuformat.cpp (JSON); the API is standard C++.
target_link_libraries(tick_tock_pieengine_core PRIVATE Qt6::Core)

install(TARGETS tick_tock_pieengine_core EXPORT TickTockPieEngineTargets ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES
    ticktock_pieengine.h
    menu.h
    menuformat.h
    geometry.h
    statemachine.h
    "${CMAKE_CURRENT_BINARY_DIR}/ticktock_pieengine_version.h"
    DESTINATION "${KDE_INSTALL_INCLUDEDIR}/TickTock/PieEngine"
)
