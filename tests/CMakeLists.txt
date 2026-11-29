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
foreach(_test menu_format geometry statemachine)
    ecm_add_test(${_test}_test.cpp
        TEST_NAME tick-tock-pie-engine.core.${_test}
        LINK_LIBRARIES TickTock::PieEngineCore Qt6::Test)
endforeach()
target_compile_definitions(tick-tock-pie-engine.core.menu_format PRIVATE
    EXAMPLE_MENU="${PROJECT_SOURCE_DIR}/docs/examples/window-list.json")
