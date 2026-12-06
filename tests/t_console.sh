#!/bin/sh
# The admin console: help, status, CubeScript, map changes, rugby on/off, say, kick, bans.
. "`dirname "$0"`/lib.sh"
need_map hallo

start_server

mark "$LOG"; ctl help
expect "$LOG" "rugby [on|off]" "help lists the commands"

mark "$LOG"; ctl status
expect "$LOG" "no players connected" "status with nobody connected"

mark "$LOG"; ctl frobnicate
expect "$LOG" 'unknown command "frobnicate"' "an unknown command is reported"

mark "$LOG"; ctl "/rugbycooldown 700"; ctl "/rugbycooldown"
expect "$LOG" "rugbycooldown = 700" "CubeScript after / sets and shows variables"

mark "$LOG"; ctl rugby
expect "$LOG" "rugby mode is off" "rugby is off by default"
mark "$LOG"; ctl "rugby on"; ctl rugby
expect "$LOG" "rugby mode is on (takes effect in ctf and hold modes)" "rugby on, outside a flag mode"

mark "$LOG"; ctl "map hallo instactf"
expect "$LOG" "game: insta ctf on hallo, rugby on" "map changes the map and mode and logs it"
expect_not "$LOG" "WARNING" "no missing-map warning for a map the server has" 0
mark "$LOG"; ctl status
expect "$LOG" "map hallo, mode insta ctf" "status shows the map and mode"
expect "$LOG" ", rugby" "status shows rugby" 0

mark "$LOG"; ctl "map nosuchmap_xyz instactf"
expect "$LOG" "WARNING" "a map the server doesn't have is warned about"
ctl "map hallo instactf"

client A
A=`cn A`
mark "$LOG"; ctl status
expect "$LOG" "127.0.0.1" "status lists a connected player"

mark "$W/A.out"; ctl "say hello there"
expect "$W/A.out" 'server:\fr hello there' "say reaches the players"

mark "$LOG"; ctl "ban 10.1.2.3"; ctl bans
expect "$LOG" "banned 10.1.2.3 permanently" "ban an IP"
expect "$LOG" "10.1.2.3" "bans lists it" 0
mark "$LOG"; ctl "unban 10.1.2.3"; ctl bans
expect_not "$LOG" "10.1.2.3 " "unban removes it" 0.5

mark "$LOG"; ctl "kick A"
expect "$W/A.out" "disconnected" "kick disconnects the player"
expect "$LOG" "leave: A ($A)" "the kicked player's leaving is logged"

mark "$LOG"; ctl "rugby off"; ctl status
wait_for "$LOG" "map hallo" 2
expect_not "$LOG" ", rugby" "rugby off" 0

finish
