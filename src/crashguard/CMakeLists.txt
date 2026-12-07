# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# The shared KCrash crash-loop guard (audit SH-C2): one header, Qt Core only,
# for every Tick-Tock program. TickTock::CrashGuard; docs/crashguard.md.
add_library(tick_tock_crashguard INTERFACE)
add_library(TickTock::CrashGuard ALIAS tick_tock_crashguard)
set_target_properties(tick_tock_crashguard PROPERTIES EXPORT_NAME CrashGuard)
target_include_directories(tick_tock_crashguard INTERFACE
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<INSTALL_INTERFACE:${KDE_INSTALL_INCLUDEDIR}/TickTock/PieEngine>"
)
target_compile_features(tick_tock_crashguard INTERFACE cxx_std_20)
target_link_libraries(tick_tock_crashguard INTERFACE Qt6::Core)

install(TARGETS tick_tock_crashguard EXPORT TickTockPieEngineTargets ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES crashguard.h DESTINATION "${KDE_INSTALL_INCLUDEDIR}/TickTock/PieEngine")
