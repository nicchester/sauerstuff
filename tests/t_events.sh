#!/bin/sh
# The event log (joins, renames, team changes, flags, passes, frags, suicides, leaving),
# then a whole game at 10x speed for the time reminders, the result and the scoreboard.
. "`dirname "$0"`/lib.sh"
need_map hallo

start_server
ctl "rugby on"
ctl "map hallo instactf"

client A; client B; client C
A=`cn A`; B=`cn B`; C=`cn C`
expect "$LOG" "join: A ($A) from 127.0.0.1" "joining is logged" 0

mark "$LOG"
cmd C "name Carl"
expect "$LOG" "rename: C ($C) is now Carl" "renaming is logged"
cmd C "name C"
expect "$LOG" "rename: Carl ($C) is now C" "and renaming back"

cmd A "team good"; cmd B "team good"; cmd C "team evil"
nap 1
for c in A B C; do cmd $c spawn; done
nap 0.5
EVIL=`flagindex evil`; GOOD=`flagindex good`

mark "$LOG"
cmd A "take $EVIL"
expect "$LOG" "flag: A ($A) stole the evil flag" "a flag steal is logged"
cmd A "shoot $B `lifeseq B`"
expect "$LOG" "pass: A ($A) passed the flag to B ($B)" "a pass is logged"
cmd B "take $GOOD"
expect "$LOG" "flag: B ($B) captured the evil flag for good (good 1 : evil 0)" "a capture is logged with the scores"

nap 1.6   # the rifle reloads for 1.5 s after A's pass
cmd A "shoot $C `lifeseq C`"
expect "$LOG" "frag: A ($A) fragged C ($C) with the rifle" "a frag is logged with the weapon"
cmd B suicide
expect "$LOG" "frag: B ($B) suicided" "a suicide is logged"

mark "$LOG"
cmd C "team good"
expect "$LOG" "team: C ($C) switched to good" "a team change is logged"
cmd C quit
expect "$LOG" "leave: C ($C)" "leaving is logged"

# play the rest of the game at 10x speed (the 10 minute game takes about a minute)
mark "$W/A.out" "$LOG"
ctl "admin A"
cmd A "speed 1000"
expect "$W/A.out" 'servmsg: \f2Quarter time:\f7 ' "the quarter time reminder (with colours)" 25
expect "$W/A.out" 'servmsg: \f2Half time:\f7 ' "the half time reminder" 25
expect "$W/A.out" 'servmsg: \f2Three-quarter time:\f7 ' "the three-quarter time reminder" 25
n=`since "$W/A.out" | grep -c "Rugby mode is on"`
if [ "$n" -ge 3 ]; then ok "each time reminder repeats the rugby reminder"; else fail "each time reminder repeats the rugby reminder (seen $n times)"; fi
expect "$LOG" "game over: insta ctf on hallo, good 1 : evil 0, good wins" "the result is logged" 25
expect "$LOG" " 1. B ($B)" "the final scoreboard is logged, flag scorer first" 0
expect_not "$W/A.out" "^f" "no colour codes reach players unconverted" 0

finish
