# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Test)
include(ECMAddTests)

add_executable(pieengine_core_version_test core_version_test.cpp)
target_link_libraries(pieengine_core_version_test PRIVATE TickTock::PieEngineCore)
target_compile_definitions(pieengine_core_version_test PRIVATE EXPECTED_VERSION="${PROJECT_VERSION}")
add_test(NAME tick-tock-pie-engine.core.version COMMAND pieengine_core_version_test)

# Unit tests of the core: the menu format, layout and hit testing, and the
# state machine tables (README, "Done when").
foreach(_test menu_format geometry statemachine controls robustness liveitems)
    ecm_add_test(${_test}_test.cpp
        TEST_NAME tick-tock-pie-engine.core.${_test}
        LINK_LIBRARIES TickTock::PieEngineCore Qt6::Test)
endforeach()
# The shared crash-loop guard (docs/crashguard.md).
ecm_add_test(crashguard_test.cpp
    TEST_NAME tick-tock-pie-engine.core.crashguard
    LINK_LIBRARIES TickTock::CrashGuard Qt6::Test)
target_compile_definitions(tick-tock-pie-engine.core.menu_format PRIVATE
    EXAMPLE_MENU="${PROJECT_SOURCE_DIR}/docs/examples/window-list.json")
target_compile_definitions(tick-tock-pie-engine.core.controls PRIVATE
    EXAMPLE_CONTROLS="${PROJECT_SOURCE_DIR}/docs/examples/controls.json")
target_compile_definitions(tick-tock-pie-engine.core.robustness PRIVATE
    EXAMPLE_CONTROLS="${PROJECT_SOURCE_DIR}/docs/examples/controls.json")

# The renderer: PieView and PieController from the built QML module.
if(TICKTOCK_BUILD_RENDERER)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Quick)
    # On a session bus of its own where dbus-run-session is there: its pies
    # claim the one-pie name (docs/one-pie.md), and a pie from another
    # process on a shared bus would close them mid-test.
    add_executable(tick-tock-pie-engine.renderer.pieview renderer_test.cpp)
    target_link_libraries(tick-tock-pie-engine.renderer.pieview PRIVATE Qt6::Quick Qt6::Test)
    find_program(DBUS_RUN_SESSION dbus-run-session)
    if(DBUS_RUN_SESSION)
        add_test(NAME tick-tock-pie-engine.renderer.pieview
            COMMAND ${DBUS_RUN_SESSION} -- $<TARGET_FILE:tick-tock-pie-engine.renderer.pieview>)
    else()
        # Never on the bus it was started from: its pies would close a real
        # open pie there (audit PE-17). Built, not run.
        message(STATUS "tick-tock-pie-engine.renderer.pieview is not run: it needs dbus-run-session for a bus of its own")
    endif()
    target_compile_definitions(tick-tock-pie-engine.renderer.pieview PRIVATE
        QML_IMPORT_DIR="${CMAKE_BINARY_DIR}/bin"
        EXAMPLE_MENU="${PROJECT_SOURCE_DIR}/docs/examples/window-list.json"
        EXAMPLE_CONTROLS="${PROJECT_SOURCE_DIR}/docs/examples/controls.json")
    if(TEST tick-tock-pie-engine.renderer.pieview)
        set_tests_properties(tick-tock-pie-engine.renderer.pieview PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()
    add_dependencies(tick-tock-pie-engine.renderer.pieview TickTockPieEngineQml)

    # The context-menu guard (src/renderer/contextmenuguard.h): importing the
    # module guards every Qt Quick window against Qt 6.11/6.12's crash on a
    # context-menu event at (0, 0). `--unguarded` shows the crash (not run).
    add_executable(pieengine_contextmenuguard_test contextmenuguard_test.cpp)
    target_link_libraries(pieengine_contextmenuguard_test PRIVATE Qt6::Quick Qt6::Qml Qt6::Test)
    target_compile_definitions(pieengine_contextmenuguard_test PRIVATE QML_IMPORT_DIR="${CMAKE_BINARY_DIR}/bin")
    add_dependencies(pieengine_contextmenuguard_test TickTockPieEngineQml)
    add_test(NAME tick-tock-pie-engine.renderer.context-menu-guard COMMAND pieengine_contextmenuguard_test)

    # The remembered zoom (src/renderer/rememberedzoom.h), through the built
    # QML module. It runs under its own D-Bus session where dbus-run-session
    # exists, so the cross-process KConfigWatcher path is tested too.
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS DBus)
    add_executable(pieengine_rememberedzoom_test rememberedzoom_test.cpp)
    target_link_libraries(pieengine_rememberedzoom_test PRIVATE KF6::ConfigCore Qt6::Qml Qt6::DBus Qt6::Test)
    target_compile_definitions(pieengine_rememberedzoom_test PRIVATE
        QML_IMPORT_DIR="${CMAKE_BINARY_DIR}/bin"
        EXAMPLE_MENU="${PROJECT_SOURCE_DIR}/docs/examples/window-list.json"
        KCFG_FILE="${PROJECT_SOURCE_DIR}/src/renderer/ticktock-pie.kcfg"
        ZOOM_DOC="${PROJECT_SOURCE_DIR}/docs/zoom.md")
    add_dependencies(pieengine_rememberedzoom_test TickTockPieEngineQml)
    find_program(DBUS_RUN_SESSION dbus-run-session)
    if(DBUS_RUN_SESSION)
        add_test(NAME tick-tock-pie-engine.renderer.rememberedzoom
            COMMAND ${DBUS_RUN_SESSION} -- $<TARGET_FILE:pieengine_rememberedzoom_test>)
    else()
        add_test(NAME tick-tock-pie-engine.renderer.rememberedzoom COMMAND pieengine_rememberedzoom_test)
    endif()
    set_tests_properties(tick-tock-pie-engine.renderer.rememberedzoom PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    # Audit LW-40: what a live pie dims, for the Pies settings preview
    # (src/renderer/dimmedslices.h), through the built QML module.
    add_executable(pieengine_dimmedslices_test dimmedslices_test.cpp)
    target_link_libraries(pieengine_dimmedslices_test PRIVATE Qt6::Qml Qt6::Test)
    target_compile_definitions(pieengine_dimmedslices_test PRIVATE QML_IMPORT_DIR="${CMAKE_BINARY_DIR}/bin")
    add_dependencies(pieengine_dimmedslices_test TickTockPieEngineQml)
    add_test(NAME tick-tock-pie-engine.renderer.dimmed-slices COMMAND pieengine_dimmedslices_test)
    set_tests_properties(tick-tock-pie-engine.renderer.dimmed-slices PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    # The morph from a pie to a control: PieController.controlState.
    add_executable(pieengine_controlstate_test controlstate_test.cpp)
    target_link_libraries(pieengine_controlstate_test PRIVATE Qt6::Qml Qt6::Test)
    target_compile_definitions(pieengine_controlstate_test PRIVATE QML_IMPORT_DIR="${CMAKE_BINARY_DIR}/bin")
    add_dependencies(pieengine_controlstate_test TickTockPieEngineQml)
    add_test(NAME tick-tock-pie-engine.renderer.control-state COMMAND pieengine_controlstate_test)
    set_tests_properties(tick-tock-pie-engine.renderer.control-state PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    # One slice replaced and an action that stays, through PieController and a
    # drawn look: setItem(), done(error), pendingPath.
    add_executable(pieengine_livepie_test livepie_test.cpp)
    target_link_libraries(pieengine_livepie_test PRIVATE Qt6::Quick Qt6::Qml Qt6::Test)
    target_compile_definitions(pieengine_livepie_test PRIVATE QML_IMPORT_DIR="${CMAKE_BINARY_DIR}/bin")
    add_dependencies(pieengine_livepie_test TickTockPieEngineQml)
    add_test(NAME tick-tock-pie-engine.renderer.live-pie COMMAND pieengine_livepie_test)
    set_tests_properties(tick-tock-pie-engine.renderer.live-pie PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    # The pie at fractional scales (the workstation's 1.25 screen, 2026-12-13):
    # even slices, anti-aliased borders and text, the hub on the wedges' centre.
    add_executable(pieengine_fractionalscale_test fractionalscale_test.cpp)
    target_link_libraries(pieengine_fractionalscale_test PRIVATE Qt6::Quick Qt6::Qml Qt6::Test)
    target_compile_definitions(pieengine_fractionalscale_test PRIVATE QML_IMPORT_DIR="${CMAKE_BINARY_DIR}/bin")
    add_dependencies(pieengine_fractionalscale_test TickTockPieEngineQml)
    foreach(scale 1 1.25 1.5 1.75)
        add_test(NAME tick-tock-pie-engine.renderer.fractional-scale-${scale} COMMAND pieengine_fractionalscale_test)
        set_tests_properties(tick-tock-pie-engine.renderer.fractional-scale-${scale} PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=${scale}")
    endforeach()

    # One pie at a time (src/renderer/activepie.h): two pies in this process
    # and one in a second process (the test runs itself with --child), on a
    # session bus of its own.
    add_executable(pieengine_onepie_test onepie_test.cpp)
    target_link_libraries(pieengine_onepie_test PRIVATE Qt6::Gui Qt6::Qml Qt6::DBus Qt6::Test)
    target_compile_definitions(pieengine_onepie_test PRIVATE
        QML_IMPORT_DIR="${CMAKE_BINARY_DIR}/bin"
        EXAMPLE_MENU="${PROJECT_SOURCE_DIR}/docs/examples/window-list.json")
    add_dependencies(pieengine_onepie_test TickTockPieEngineQml)
    if(DBUS_RUN_SESSION)
        add_test(NAME tick-tock-pie-engine.renderer.one-pie
            COMMAND ${DBUS_RUN_SESSION} -- $<TARGET_FILE:pieengine_onepie_test>)
    else()
        add_test(NAME tick-tock-pie-engine.renderer.one-pie COMMAND pieengine_onepie_test)
    endif()
endif()

if(TICKTOCK_BUILD_RENDERER)
    # AT-SPI end-to-end check of the slice convention (plan task 7.1;
    # docs/accessibility.md): a pie on a real Wayland surface in a headless
    # nested KWin, walked with pyatspi. Opt in: it needs kwin_wayland, an
    # accessibility bus (at-spi2-core) and python-gobject with Atspi; pass the
    # integration project's nested session script.
    add_executable(pieengine_atspi_app e2e/atspi_app.cpp)
    target_link_libraries(pieengine_atspi_app PRIVATE Qt6::Gui Qt6::Qml Qt6::Quick)
    target_compile_definitions(pieengine_atspi_app PRIVATE QML_IMPORT_DIR="${CMAKE_BINARY_DIR}/bin")
    add_dependencies(pieengine_atspi_app TickTockPieEngineQml)
    set(TICKTOCK_NESTED_SESSION "" CACHE FILEPATH "tick-tock-shell's scripts/nested-session.sh, for the AT-SPI end-to-end check")
    if(TICKTOCK_NESTED_SESSION)
        add_test(NAME tick-tock-pie-engine.e2e.atspi
            COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/e2e/run-atspi.sh ${TICKTOCK_NESTED_SESSION}
                $<TARGET_FILE:pieengine_atspi_app> ${CMAKE_CURRENT_SOURCE_DIR}/e2e/atspi-walk.py)
        set_tests_properties(tick-tock-pie-engine.e2e.atspi PROPERTIES LABELS e2e TIMEOUT 240)
    endif()
endif()
