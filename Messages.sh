#! /usr/bin/env bash
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Extracts the strings the engine shows (KDE's scripty convention).
$XGETTEXT $(find src -name '*.cpp' -o -name '*.h' | sort) -o $podir/tick-tock-pie-engine.pot
