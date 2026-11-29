// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// Core layer of tick-tock-pie-engine: C++ standard library only (KDE foundations p. 10).
// Milestone M0 placeholder: the component's model arrives with its milestone.

#pragma once

#include <string_view>

namespace ticktock::pieengine
{
/// Version of this component's core library, for example "0.1.0".
std::string_view version() noexcept;
}
