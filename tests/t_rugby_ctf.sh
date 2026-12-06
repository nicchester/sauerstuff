#!/bin/sh
# Rugby mode in insta ctf: passing by shooting a teammate, the cooldown, damage to
# enemies, capturing after passes, the reminders, and turning rugby off.
. "`dirname "$0"`/lib.sh"
need_map hallo

start_server
ctl "rugby on"
ctl "/rugbycooldown 2000"
mark "$LOG"
ctl "map hallo instactf"
expect "$LOG" "game: insta ctf on hallo, rugby on" "the game starts with rugby on"

client A; client B; client C
A=`cn A`; B=`cn B`; C=`cn C`
cmd A "team good"; cmd B "team good"; cmd C "team evil"
nap 1
for c in A B C; do cmd $c spawn; done
nap 0.5
cmd A "pos 500 500 520"; cmd B "pos 520 500 520"; cmd C "pos 540 500 520"
nap 0.3
EVIL=`flagindex evil`; GOOD=`flagindex good`
[ -n "$EVIL" ] && [ -n "$GOOD" ] || { fail "find the flags with status"; finish; }

expect "$W/A.out" 'servmsg: \f6Rugby mode is on:\f7 shoot a teammate' "players are told rugby is on (with colours)" 8

# A steals the evil flag and passes it to B
mark "$LOG"
cmd A "take $EVIL"
expect "$LOG" "flag: A ($A) stole the evil flag" "A steals the evil flag"
mark "$LOG" "$W/A.out" "$W/B.out"
cmd A "shoot $B `lifeseq B`"
expect "$LOG" "pass: A ($A) passed the flag to B ($B)" "shooting a teammate passes the flag"
expect "$W/B.out" "event TAKEFLAG cn $B flag $EVIL" "the receiver now carries the flag"
expect "$W/A.out" 'servmsg: \f2A passed the flag to B' "the pass is announced"
expect_not "$W/B.out" "event DAMAGE target $B" "a pass does no damage" 0.5

# straight back within the cooldown: nothing happens
mark "$LOG" "$W/A.out"
cmd B "shoot $A `lifeseq A`"
expect_not "$LOG" "pass: B" "passing straight back within rugbycooldown is ignored"
expect_not "$W/A.out" "event DAMAGE target $A" "...and does no damage" 0

# after the cooldown (and the rifle's reload) it works
nap 1.5
mark "$LOG"
cmd B "shoot $A `lifeseq A`"
expect "$LOG" "pass: B ($B) passed the flag to A ($A)" "passing back after the cooldown"

mark "$LOG"; ctl status
expect "$LOG" " passes" "status has a passes column"

# shooting an enemy is unchanged
nap 1.6
mark "$LOG" "$W/C.out"
cmd A "shoot $C `lifeseq C`"
expect "$W/C.out" "event DAMAGE target $C actor $A" "shooting an enemy still does damage"
expect "$LOG" "frag: A ($A) fragged C ($C) with the rifle" "and frags them"

# A brings the flag home
mark "$LOG"
cmd A "take $GOOD"
expect "$LOG" "flag: A ($A) captured the evil flag for good (good 1 : evil 0)" "capturing after passes scores"

# a player joining later is told about rugby
client D
expect "$W/D.out" "Rugby mode is on" "a player joining later is told about rugby" 3

# with rugby off a shot teammate is just shot
ctl "rugby off"
mark "$LOG"
cmd A "take $EVIL"
expect "$LOG" "flag: A ($A) stole the evil flag" "A steals the evil flag again"
nap 1.6
mark "$LOG"
cmd A "shoot $B `lifeseq B`"
expect "$LOG" "frag: A ($A) teamkilled B ($B)" "with rugby off, shooting a teammate is a teamkill"
expect_not "$LOG" "pass:" "and passes nothing" 0

finish
