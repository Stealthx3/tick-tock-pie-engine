#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# For atspi-hosts.sh: click the slice named LABEL of a host's open pie, found
# through the host's SlicePoint test method ("x,y").
# Usage: atspi-open-slice.sh <fake-input> <bus name> <object path> <interface> <label>
FAKE="$1"; BUS="$2"; OBJ="$3"; IFACE="$4"; LABEL="$5"
pt=$(dbus-send --session --print-reply --dest="$BUS" "$OBJ" "$IFACE.SlicePoint" string:"$LABEL" | sed -n 's/.*string "\(.*\)"/\1/p' | tr ',' ' ')
echo "point $LABEL: $pt"
[ -n "$pt" ] || exit 1
# shellcheck disable=SC2086
"$FAKE" move $pt sleep 200 click left
