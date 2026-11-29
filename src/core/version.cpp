// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ticktock_pieengine.h"
#include "ticktock_pieengine_version.h"

namespace ticktock::pieengine
{
std::string_view version() noexcept
{
    return TICKTOCK_PIEENGINE_VERSION_STRING;
}
}
