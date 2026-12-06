#!/bin/sh
# Rugby mode in insta hold: a pass keeps the hold timer running, so the team scores
# 20 seconds after the first pickup, not 20 seconds after the pass.
. "`dirname "$0"`/lib.sh"
need_map urban_c

start_server
ctl "rugby on"
ctl "map hallo instactf"

# the clients join first, so they see the hold flag spawn and learn its version
client A; client B
A=`cn A`; B=`cn B`
mark "$LOG"
ctl "map urban_c instahold"
expect "$LOG" "game: insta hold on urban_c, rugby on" "insta hold starts with rugby on"
cmd A "team good"; cmd B "team good"
nap 1
cmd A spawn; cmd B spawn
nap 0.5
cmd A "pos 500 500 520"; cmd B "pos 520 500 520"
expect "$W/A.out" "event RESETFLAG flag 0" "the hold flag spawns" 10

mark "$LOG"
cmd A "take 0"
expect "$LOG" "flag: A ($A) picked up the flag for good" "A picks up the flag"
T0=`date +%s`

nap 5
mark "$LOG"
cmd A "shoot $B `lifeseq B`"
expect "$LOG" "pass: A ($A) passed the flag to B ($B)" "A passes to B five seconds later"

if wait_for "$LOG" "flag: B ($B) scored for good by holding the flag" 25; then
    secs=$((`date +%s` - T0))
    if [ $secs -le 22 ]; then ok "B scores ${secs}s after A's pickup: the hold time carried over"
    else fail "B scores ${secs}s after A's pickup; the hold timer restarted at the pass (expected about 20s)"; fi
else
    fail "B scores by holding the flag"
fi

finish
