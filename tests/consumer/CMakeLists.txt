# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Checks the installed package from outside: run by CI after `cmake --install`.
cmake_minimum_required(VERSION 3.24)
project(TickTockPieEngineConsumer LANGUAGES CXX)
find_package(TickTockPieEngine 0.1 REQUIRED)
add_executable(consumer main.cpp)
# The installed headers build under the strict Qt casts many KDE projects use.
target_compile_definitions(consumer PRIVATE QT_NO_CAST_FROM_ASCII QT_NO_CAST_TO_ASCII QT_NO_URL_CAST_FROM_STRING)
target_link_libraries(consumer PRIVATE TickTock::PieEngineCore)
