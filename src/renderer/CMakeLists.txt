# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Renderer layer: QML module org.ticktock.pieengine. Depends on Qt and the
# core, never on Plasma.
ecm_add_qml_module(TickTockPieEngineQml URI "org.ticktock.pieengine" VERSION 0.1 GENERATE_PLUGIN_SOURCE)
target_sources(TickTockPieEngineQml PRIVATE
    moduleinfo.cpp moduleinfo.h
    activepie.cpp activepie.h
    animationspeed.cpp animationspeed.h
    contextmenuguard.cpp contextmenuguard.h
    dimmedslices.cpp dimmedslices.h
    piecontroller.cpp piecontroller.h
    rcfilewatch.cpp rcfilewatch.h
    pieicon.cpp pieicon.h
    rememberedzoom.cpp rememberedzoom.h
    triggerwatch.cpp triggerwatch.h
)
# The engine's settings, generated from ticktock-pie.kcfg (KConfigXT,
# decided 2026-12-01): PieSettings, on ticktockrc [Pie][Zoom].
kconfig_add_kcfg_files(TickTockPieEngineQml ticktock-pie.kcfgc)
install(FILES ticktock-pie.kcfg DESTINATION ${KDE_INSTALL_KCFGDIR})
ecm_target_qml_sources(TickTockPieEngineQml SOURCES PieView.qml PlaceholderLook.qml)
target_link_libraries(TickTockPieEngineQml PRIVATE Qt6::Qml Qt6::Quick Qt6::DBus TickTock::PieEngineCore KF6::ConfigCore KF6::I18n)
# Its strings are in this domain (Messages.sh extracts them).
target_compile_definitions(TickTockPieEngineQml PRIVATE TRANSLATION_DOMAIN="tick-tock-pie-engine")
ecm_finalize_qml_module(TickTockPieEngineQml DESTINATION ${KDE_INSTALL_QMLDIR})
