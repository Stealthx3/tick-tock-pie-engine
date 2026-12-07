<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# The crash-loop guard (`TickTock::CrashGuard`)

KCrash restarts a program that crashes, and with `KCrash::AutoRestart` it does so forever, so a crash loop never ends. Every Tick-Tock program with KCrash uses this one guard (integration decision of 2026-12-06, Phase 7.2; audit SH-C2 found five different ones).

- **The rule:** each run that KCrash restarted (`KCRASH_AUTO_RESTARTED` is set) records its start time. When 3 restarts fall within 60 s, the run starts without `AutoRestart`, so the next crash stays down. DrKonqi still reports it.
- **The file:** `$XDG_RUNTIME_DIR/tick-tock/tick-tock-<app>.crashes`, one start time in seconds per line, only those inside the window kept. `<app>` is the program's short name (`home`, `notifications`, `windows`, `timepiece`, `context-pies`); a name that already starts with `tick-tock-` is used as it is. In the runtime directory, it survives a restart but not a logout.
- **No `XDG_RUNTIME_DIR`:** Qt's runtime location (`/run/user/<uid>`, or a private folder Qt makes under the temporary directory), never `/tick-tock/`.
- **Tests** never touch the live file: run them with a private `XDG_RUNTIME_DIR` (`mktemp -d`) and a private bus (`dbus-run-session`).

## Use

Header only, on Qt Core; it does not link KCrash, the program sets the flag.

```cmake
target_link_libraries(myapp PRIVATE TickTock::CrashGuard)   # find_package(TickTockPieEngine 0.1), or the engine fetched
```

```cpp
#include <crashguard.h>

KCrash::initialize();
if (TickTock::CrashGuard::allowAutoRestart(QStringLiteral("home"))) {
    KCrash::setFlags(KCrash::AutoRestart);
} else {
    qWarning("tick-tock-home: restarted 3 times within 60 s; the next crash stays down");
}
```

`crashFile(app)` gives the path, and `allowAutoRestart(file, nowSecs, restarted, maxRestarts, windowSecs)` the rule itself, for tests.
