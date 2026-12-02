#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# AT-SPI end-to-end check of the slice convention (plan task 7.1;
# docs/accessibility.md): in a headless nested KWin with its own session and
# accessibility buses, open a pie and walk its tree.
# Usage: run-atspi.sh <nested-session.sh> <atspi_app> <atspi-walk.py>
set -u
NESTED=$(realpath "$1")
APP=$(realpath "$2")
WALK=$(realpath "$3")
home=$(mktemp -d)
trap 'rm -rf "$home"' EXIT
cat >"$home/probe.sh" <<PROBE
#!/bin/sh
# Inside the nested session: an accessibility bus, the pie, then the walker.
for launcher in /usr/lib/at-spi-bus-launcher /usr/libexec/at-spi-bus-launcher /usr/lib/at-spi2-core/at-spi-bus-launcher; do
    [ -x "\$launcher" ] && { "\$launcher" --launch-immediately >"$home/atspi.log" 2>&1 & break; }
done
sleep 1
QT_LINUX_ACCESSIBILITY_ALWAYS_ON=1 "$APP" >"$home/app.log" 2>&1 &
app=\$!
for i in \$(seq 1 40); do grep -q ready "$home/app.log" && break; sleep 0.5; done
python3 "$WALK" --app ticktock-atspi-pie --listen 6 --announce --fixture >"$home/walk.log" 2>&1
echo "walk=\$?" >"$home/result"
kill \$app 2>/dev/null
exit 0
PROBE
TICKTOCK_NESTED_HOME="$home/nested" timeout 120 sh "$NESTED" --virtual --size 1000x700 -- sh "$home/probe.sh" >"$home/kwin.log" 2>&1
cat "$home/walk.log" 2>/dev/null
if ! grep -q 'walk=0' "$home/result" 2>/dev/null; then
    echo "--- app log"; tail -15 "$home/app.log" 2>/dev/null
    echo "--- kwin log"; tail -25 "$home/kwin.log" 2>/dev/null
    echo "--- at-spi log"; tail -5 "$home/atspi.log" 2>/dev/null
    exit 1
fi
