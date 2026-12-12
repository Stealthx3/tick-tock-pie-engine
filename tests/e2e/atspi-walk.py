#!/usr/bin/env python3
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Walks the AT-SPI tree of a program showing a pie and checks it against the
# slice convention (docs/accessibility.md, plan task 7.1). Prints the tree,
# then one line per check, "ok ..." or "FAIL ...", and exits 1 on a failure.
#
#   atspi-walk.py --app NAME [--listen SECONDS] [--announce] [--fixture]
#
# --app       the application's name on the accessibility bus (a substring,
#             any case; its name or its executable path)
# --listen    keep listening this long for aim announcements and aim states
# --announce  require at least one announcement while listening (the host
#             must move the aim meanwhile)
# --fixture   also check the engine's own test pie (tests/e2e/atspi_app.cpp)
# Any program works: the generic checks need only a pie on screen.
import argparse
import sys
import time

import gi
gi.require_version("Atspi", "2.0")
from gi.repository import Atspi, GLib

parser = argparse.ArgumentParser()
parser.add_argument("--app", required=True)
parser.add_argument("--listen", type=float, default=0)
parser.add_argument("--announce", action="store_true")
parser.add_argument("--fixture", action="store_true")
parser.add_argument("--expect", action="append", default=[], help="ROLE:NAME that must be in the tree (an open control, say dial:Volume)")
parser.add_argument("--no-pie", action="store_true", help="skip the pie checks (a control has replaced the pie)")
parser.add_argument("--faded", action="store_true", help="the host faded the pie to opacity 0: no level or slice may read as visible or showing")
parser.add_argument("--pull", default="", help="NAME: the fixture's gap is the pull slice NAME, aimed while the ring turns under it; nothing else may be announced")
args = parser.parse_args()

failures = []


def check(ok, what):
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        failures.append(what)


STATES = (("focused", Atspi.StateType.FOCUSED), ("selected", Atspi.StateType.SELECTED),
          ("checkable", Atspi.StateType.CHECKABLE), ("checked", Atspi.StateType.CHECKED),
          ("enabled", Atspi.StateType.ENABLED), ("visible", Atspi.StateType.VISIBLE),
          ("showing", Atspi.StateType.SHOWING))


def info(node):
    try:
        st = node.get_state_set()
        return (node.get_role_name(), node.get_name() or "", node.get_description() or "",
                [n for n, s in STATES if st.contains(s)])
    except GLib.Error:
        return None


def find_apps():
    desktop = Atspi.get_desktop(0)
    found = []
    want = args.app.lower()
    for i in range(desktop.get_child_count()):
        a = desktop.get_child_at_index(i)
        if a is None:
            continue
        name = (a.get_name() or "").lower()
        if want in name:
            found.append(a)
    return found


def walk(node, depth, out, parent_menu=None):
    i = info(node)
    if i is None:
        return
    role, name, desc, flags = i
    out.append({"depth": depth, "role": role, "name": name, "desc": desc, "flags": flags, "node": node, "menu": parent_menu})
    print("  " * depth + f"{role} '{name}' '{desc}' {flags}")
    menu = node if role == "popup menu" else parent_menu
    for k in range(node.get_child_count()):
        child = node.get_child_at_index(k)
        if child is not None:
            walk(child, depth + 1, out, menu)


apps = []
for _ in range(40):
    apps = find_apps()
    if apps:
        break
    time.sleep(0.5)
check(bool(apps), f"application '{args.app}' is on the accessibility bus")
if not apps:
    sys.exit(1)

heard = []
listener = Atspi.EventListener.new(lambda e: heard.append((e.type, e.any_data if isinstance(e.any_data, str) else "")))
for kind in ("object:announcement", "object:state-changed:focused"):
    try:
        listener.register(kind)
    except GLib.Error:
        pass

nodes = []
for a in apps:
    walk(a, 0, nodes)

panes = [n for n in nodes if n["name"] == "Pie menu"]
menus = [n for n in nodes if n["role"] == "popup menu" and ("showing" in n["flags"] or "visible" in n["flags"])]
items = [n for n in nodes if n["role"] in ("menu item", "check menu item") and n["menu"] is not None]
backs = [n for n in nodes if n["role"] == "push button" and n["name"].startswith("Back to ")]

for want in args.expect:
    role, _, name = want.partition(":")
    hit = [n for n in nodes if n["role"] == role and (not name or n["name"] == name)]
    check(bool(hit), f"there is a '{role}' named '{name}'" + (f" (value/description '{hit[0]['desc']}')" if hit else ""))
if args.faded:
    seen = [n for n in nodes if n["role"] in ("popup menu", "menu item", "check menu item", "push button")
            and ("showing" in n["flags"] or "visible" in n["flags"])]
    check(not seen, "faded: no pie level or slice reads as visible or showing" + (f" (found {[n['name'] for n in seen]})" if seen else ""))
    print("RESULT", "pass" if not failures else f"fail ({len(failures)})")
    sys.exit(1 if failures else 0)
if args.no_pie:
    print("RESULT", "pass" if not failures else f"fail ({len(failures)})")
    sys.exit(1 if failures else 0)
check(len(panes) >= 1 and all(p["role"] == "panel" for p in panes), "the look's root is a Pane named 'Pie menu'")
check(len(menus) >= 1, "an open pie level is a popup menu")
check(all(m["name"] for m in menus), "every pie level is named (the item that opened it)")
check(len(items) >= 1, "the slices are menu items inside the level")
check(all(it["name"] for it in items), "every slice is named by its label")
both = [it for it in items if "focused" in it["flags"]]
check(all("selected" in it["flags"] for it in both), "an aimed (focused) slice is also selected")
odd = [n for n in nodes if n["menu"] is not None and n["role"] not in ("menu item", "check menu item", "push button", "label", "filler", "panel", "unknown")]
if odd:
    print("note: other roles inside a level:", sorted({n["role"] for n in odd}))

if args.fixture:
    by_name = {n["name"]: n for n in items}
    check(any(m["name"] == "Status" and m["desc"] == "4 on" for m in menus), "fixture: the level is 'Status', described '4 on'")
    check({"Volume", "Mute", "Wi-Fi", "Airplane mode"} <= set(by_name), "fixture: all four slices are present")
    if args.pull:
        check(len(items) == 5 and args.pull in by_name, f"fixture: the pull slice '{args.pull}' is a fifth menu item")
    else:
        check(len(items) == 4, "fixture: a gap is not exposed (four menu items for five slots)")
    if "Volume" in by_name:
        check(by_name["Volume"]["desc"] == "56%", "fixture: a slice's description is its live line")
    if "Mute" in by_name:
        check({"checkable", "checked"} <= set(by_name["Mute"]["flags"]), "fixture: a flip slice is checkable and checked")
    if "Wi-Fi" in by_name:
        check(by_name["Wi-Fi"]["desc"] == "", "fixture: an accessibleDescription of '' says nothing (drawn '…')")
    if "Airplane mode" in by_name:
        check("enabled" not in by_name["Airplane mode"]["flags"], "fixture: a dimmed slice is disabled")

aimed = set()
end = time.time() + args.listen
while time.time() < end:
    GLib.MainContext.default().iteration(False)
    for it in items:
        i = info(it["node"])
        if i and "focused" in i[3] and "selected" in i[3]:
            aimed.add(i[1])
    time.sleep(0.05)
announcements = [text for kind, text in heard if kind == "object:announcement"]
if args.listen:
    print("announcements:", announcements)
    print("aimed:", sorted(aimed))
if args.announce:
    check(len(announcements) > 0, "the aim is announced as it changes (object:announcement)")
    check(len(aimed) > 0, "the aimed slice is selected and focused")
if args.pull:
    check(args.pull in aimed, f"pull: '{args.pull}' is aimed (selected and focused)")
    first = next((k for k, a in enumerate(announcements) if a.split(",")[0] == args.pull), None)
    check(first is not None, f"pull: aiming '{args.pull}' is announced")
    check(first is not None and announcements[first + 1:] == [], "pull: the turn and its end announce nothing more")
    again = []
    for a in apps:
        walk(a, 0, again)
    still = [n for n in again if n["role"] in ("menu item", "check menu item") and n["menu"] is not None]
    check(len(still) == len(items) and all(n["name"] for n in still), "pull: after the turn every slice is still a named menu item")
    check([n["name"] for n in still if "focused" in n["flags"]] == [args.pull], f"pull: after the turn '{args.pull}' is still the one aimed")
if args.fixture and args.announce and not args.pull:
    check("Volume, 56%" in announcements, "fixture: an announcement reads 'name, description'")
    check("Wi-Fi" in announcements and not any(a.startswith("Wi-Fi,") for a in announcements), "fixture: the announcement says the accessible description, not '…'")

print("RESULT", "pass" if not failures else f"fail ({len(failures)})")
sys.exit(1 if failures else 0)
