// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include <ticktock_pieengine.h>

#include <cstdio>

int main()
{
    const auto v = ticktock::pieengine::version();
    std::printf("found tick-tock-pie-engine %.*s\n", int(v.size()), v.data());
    return v.empty() ? 1 : 0;
}
