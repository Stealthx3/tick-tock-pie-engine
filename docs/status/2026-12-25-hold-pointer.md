# The AT-SPI survey's session keeps one fake input device (2026-12-25, branch `test/hold-pointer`)

tick-tock-table#141 and tick-tock-home-search#130 fixed two flakes with one cause: the nested KWin has no input device of its own. Each fake-input call adds a fake device (pointer, keyboard and touch) and removes it about 100 ms after its last event, so the seat gains and loses its pointer with every call. Qt then destroys and makes again its `wl_pointer` each time. It may drop an event it has not handed on yet (#141), and KWin sends the new pointer an old enter serial (#130).

- **Change (test only):** `tests/e2e/atspi-hosts.sh` (the lab-only survey of every pie host, not in CTest) opens and sweeps pies with fake-input calls. Its probe session now starts one fake-input `sleep 600000` before the host, and kills it when it exits. `e2e.atspi` sends no input and is unchanged.
- **Runs:** the whole-shell build (tick-tock-shell main, each component at its main with this branch), in the shell CI's Ubuntu 26.04 and 26.10 images. The survey of home, context, timepiece, notifications, table and timepiece-dial: 2 of 2 runs pass in each image, every host with `walk=0` and `RESULT pass`. The windows host fails its walk with and without this change ("application 'kwin' is on the accessibility bus"; it sends no input).
- **Users:** not affected.

Open points: none. Interface needs: none.
