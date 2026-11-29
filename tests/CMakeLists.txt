# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Milestone M0 placeholder test: the core reports the project version.
add_executable(pieengine_core_version_test core_version_test.cpp)
target_link_libraries(pieengine_core_version_test PRIVATE TickTock::PieEngineCore)
target_compile_definitions(pieengine_core_version_test PRIVATE EXPECTED_VERSION="${PROJECT_VERSION}")
add_test(NAME tick-tock-pie-engine.core.version COMMAND pieengine_core_version_test)
