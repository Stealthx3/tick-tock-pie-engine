#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# AT-SPI survey of every pie host (plan task 7.1): for each host, a headless
# nested KWin with its own session and accessibility buses runs the host from
# a tick-tock-shell integration build, opens one of its pies, sweeps the
# pointer round it (KWin fake input) so the aim moves, and walks the tree
# with atspi-walk.py. Lab only (kwin_wayland, at-spi2-core, python-gobject).
# Usage: atspi-hosts.sh <nested-session.sh> <shell build dir> <atspi-walk.py> [host...]
# Hosts: home context timepiece notifications table windows (default: all)
# A build made from local checkouts (TICKTOCK_LOCAL_SOURCES) has neither the
# input matrix under _deps nor the input test driver: set
# TICKTOCK_INPUT_MATRIX and TICKTOCK_FAKE_INPUT. Without them the pies never
# see the pointer and the aim checks fail.
set -u
NESTED=$(realpath "$1"); B=$(realpath "$2"); WALK=$(realpath "$3"); shift 3
MATRIX=${TICKTOCK_INPUT_MATRIX:-$B/_deps/ticktockinput-src/data/desktop-release1.json}
FAKE=${TICKTOCK_FAKE_INPUT:-$B/bin/ticktock-fake-input}
[ -r "$MATRIX" ] || echo "warning: no input matrix at $MATRIX (set TICKTOCK_INPUT_MATRIX)" >&2
[ -x "$FAKE" ] || echo "warning: no fake input at $FAKE (set TICKTOCK_FAKE_INPUT)" >&2
HERE=$(dirname "$(realpath "$0")")
[ $# -gt 0 ] || set -- home context timepiece notifications table windows
out=${TICKTOCK_ATSPI_OUT:-$(mktemp -d)}
mkdir -p "$out"
export KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 QT_FORCE_STDERR_LOGGING=1

sweep() { # cx cy r: fake-input moves round a circle, twice
    cmds=""
    for a in 0 30 60 90 120 150 180 210 240 270 300 330 0 45 90 135 180 225 270 315; do
        x=$(python3 -c "import math;print(round($1+$3*math.sin(math.radians($a))))")
        y=$(python3 -c "import math;print(round($2-$3*math.cos(math.radians($a))))")
        cmds="$cmds move $x $y sleep 250"
    done
    echo "$cmds"
}

for host in "$@"; do
    h="$out/$host"; rm -rf "$h"; mkdir -p "$h"
    walkargs=""
    case $host in
    home)
        app=tick-tock-home; bus=org.ticktock.Home
        start="TICKTOCK_HOME_DRY_RUN=1 $B/bin/tick-tock-home"
        open="dbus-send --session --print-reply --dest=org.ticktock.Home /Home org.ticktock.Home.SummonAt int32:640 int32:400"
        aim=$(sweep 640 400 120) ;;
    context)
        app=tick-tock-context-pies; bus=org.ticktock.ContextPies
        start="$B/bin/tick-tock-context-pies"
        open="dbus-send --session --print-reply --dest=org.ticktock.ContextPies /ContextPies org.ticktock.ContextPies.ShowFileActions array:string:file:///etc/hostname int32:640 int32:400"
        aim=$(sweep 640 400 120) ;;
    timepiece)
        app=tick-tock-timepiece; bus=org.ticktock.Timepiece
        start="$B/bin/tick-tock-timepiece --motion 0"
        open="dbus-send --session --print-reply --dest=org.ticktock.Timepiece /Timepiece org.ticktock.Timepiece.OpenFan string:status"
        aim=$(sweep 640 700 140) ;;
    notifications)
        app=tick-tock-notifications; bus=org.ticktock.Notifications
        start="$B/bin/tick-tock-notifications --motion 0"
        open="notify-send -a Survey Hello AT-SPI; sleep 1; dbus-send --session --print-reply --dest=org.ticktock.Notifications /Notifications org.ticktock.Notifications.OpenHistory"
        aim=$(sweep 640 700 140) ;;
    table)
        app=plasmashell; bus=org.kde.plasmashell
        start="plasmashell --no-respawn -p org.ticktock.desktop"
        open="sleep 4; $FAKE move 400 300 sleep 200 click right"
        aim=$(sweep 400 300 120) ;;
    timepiece-dial)
        app=tick-tock-timepiece; bus=org.ticktock.Timepiece
        start="$B/bin/tick-tock-timepiece --motion 0"
        open="dbus-send --session --print-reply --dest=org.ticktock.Timepiece /Timepiece org.ticktock.Timepiece.OpenFan string:status; sleep 3; sh $HERE/atspi-open-slice.sh $FAKE org.ticktock.Timepiece /Timepiece org.ticktock.Timepiece Volume"
        walkargs="--no-pie --expect dial:Volume"
        aim="" ;;
    windows)
        app=kwin; bus=""
        start="true"
        open="true"
        aim="" ;;
    *) echo "unknown host $host"; continue ;;
    esac
    cat >"$h/probe.sh" <<PROBE
#!/bin/sh
WALKARGS="$walkargs"
export QML_IMPORT_PATH="$B/bin" TICKTOCK_INPUT_MATRIX="$MATRIX" QT_LINUX_ACCESSIBILITY_ALWAYS_ON=1
for l in /usr/lib/at-spi-bus-launcher /usr/libexec/at-spi-bus-launcher; do [ -x "\$l" ] && { "\$l" --launch-immediately >"$h/atspi.log" 2>&1 & break; }; done
# One fake input device for the whole session, as a computer keeps its mouse:
# the nested KWin has none of its own, and each fake-input call adds one and
# takes it away again, so the seat would gain and lose its pointer with every
# call (tick-tock-table#141, tick-tock-home-search#130).
"$FAKE" sleep 600000 >/dev/null 2>&1 &
input_holder=\$!
trap 'kill \$input_holder 2>/dev/null' EXIT
sleep 1
sh -c '$start' >"$h/host.log" 2>&1 &
if [ -n "$bus" ]; then
    for i in \$(seq 1 60); do dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner string:$bus 2>/dev/null | grep -q 'boolean true' && break; sleep 0.5; done
fi
sleep 2
sh -c "$open" >"$h/open.log" 2>&1
sleep 1
[ -n "$aim" ] && (sleep 1.5; "$FAKE" $aim) >"$h/aim.log" 2>&1 &
python3 "$WALK" --app "$app" \${WALKARGS:---listen 6 --announce} >"$h/walk.log" 2>&1
echo "walk=\$?" >"$h/result"
exit 0
PROBE
    TICKTOCK_NESTED_HOME="$h/nested" timeout 150 sh "$NESTED" --virtual --size 1280x800 --data "$B/share" -- sh "$h/probe.sh" >"$h/kwin.log" 2>&1
    echo "=== $host: $(cat "$h/result" 2>/dev/null || echo 'no result')"
    grep -E "^(ok|FAIL|note|RESULT|announcements|aimed)" "$h/walk.log" 2>/dev/null
done
echo "logs: $out"
