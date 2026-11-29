// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include <ticktock_pieengine.h>

#include <cstdio>
#include <string_view>

int main()
{
    const std::string_view got = ticktock::pieengine::version();
    const std::string_view want = EXPECTED_VERSION;
    if (got != want) {
        std::fprintf(stderr, "version mismatch: core says %.*s, CMake says %.*s\n",
                     int(got.size()), got.data(), int(want.size()), want.data());
        return 1;
    }
    std::printf("tick-tock-pie-engine core %.*s\n", int(got.size()), got.data());
    return 0;
}
