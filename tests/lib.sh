# lib.sh: helpers for the Sauerstuff server tests, sourced by each tests/t_*.sh script.
# Run the tests through tests/run.sh, which builds the server and the test client first.
#
# Every test gets its own work directory, tests/build/work/<test>, which is kept
# afterwards so a failure can be looked into:
#
#   server.log     the server's log
#   stdout.txt     anything else the server printed
#   ctl            the server's control FIFO; "ctl" writes console commands to it
#   <name>.cmd     commands for test client <name>; "cmd" appends to it
#   <name>.out     everything client <name> saw
#
# The server runs in the work directory, so it reads no server-init.cfg unless a test
# puts one there. It finds maps through -k pointing at tests/build/maps, which holds
# only a link to packages/: pointing -k at the repository root would make the server
# read the repository's server-init.cfg, since package directories are searched first.
#
# Checks: "expect" waits for a line to appear in a file, "expect_not" makes sure one
# doesn't. Both look only at lines added since the file's last "mark", so a test can
# check what a single step caused.

if [ -z "${ROOT:-}" ] || [ -z "${CLIENT:-}" ] || [ -z "${SERVERBIN:-}" ]; then
    echo "run the tests with: sh tests/run.sh" >&2
    exit 2
fi

TEST=`basename "$0" .sh`
TEST=${TEST#t_}
W=$BUILD/work/$TEST
LOG=$W/server.log
PORT=${TESTPORT:-28795}
PASSES=0
FAILS=0
SERVERPID=
CLIENTPIDS=

rm -rf "$W"
mkdir -p "$W" || exit 2

# sleep for a fraction of a second where sleep allows it, a whole second otherwise
nap() { sleep "$1" 2>/dev/null || sleep 1; }

# printf, not echo: some shells' echo turns the \f in colour codes into a form feed
ok()   { PASSES=$((PASSES + 1)); printf '  ok    %s\n' "$*"; }
fail() { FAILS=$((FAILS + 1)); printf '  FAIL  %s\n' "$*"; }

# ---------------------------------------------------------------- file checks

# mark <file...>: later checks on these files only look at lines added after this
mark()
{
    for f in "$@"; do
        if [ -f "$f" ]; then wc -l < "$f" | tr -d ' ' > "$f.mark"; else echo 0 > "$f.mark"; fi
    done
}

# lines of <file> added since its mark (the whole file if it has none)
since()
{
    m=`cat "$1.mark" 2>/dev/null`
    tail -n +$((${m:-0} + 1)) "$1" 2>/dev/null
}

# has <file> <text>: whether <text> (a plain string, not a pattern) is in the new lines
has() { since "$1" | grep -F -e "$2" > /dev/null; }

# wait_for <file> <text> [seconds]: wait until <text> shows up (default 5 s)
wait_for()
{
    n=$((${3:-5} * 10))
    while [ $n -gt 0 ]; do
        has "$1" "$2" && return 0
        nap 0.1
        n=$((n - 1))
    done
    has "$1" "$2"
}

# expect <file> <text> <description> [seconds]
expect()
{
    if wait_for "$1" "$2" "${4:-5}"; then ok "$3"
    else fail "$3"; printf '        ("%s" not found in %s)\n' "$2" "`basename "$1"`"; fi
}

# expect_not <file> <text> <description> [seconds to wait first, default 1]
expect_not()
{
    nap "${4:-1}"
    if has "$1" "$2"; then fail "$3"; printf '        (unexpected "%s" in %s)\n' "$2" "`basename "$1"`"
    else ok "$3"; fi
}

# need_map <name>: skip the test unless packages/base/<name>.ogz exists
need_map()
{
    if [ ! -f "$ROOT/packages/base/$1.ogz" ]; then
        echo "  skipped: needs the map packages/base/$1.ogz (see README.md)"
        exit 77
    fi
}

# ---------------------------------------------------------------- the server

# start_server [options]: start the server in the work directory and wait until it's up
start_server()
{
    (cd "$W" && exec "$SERVERBIN" -m -C -j$PORT -k"$BUILD/maps" -f"$W/ctl" -g"$LOG" "$@" > "$W/stdout.txt" 2>&1) &
    SERVERPID=$!
    if ! wait_for "$LOG" "dedicated server started" 10; then
        fail "the server starts"
        sed 's/^/        /' "$W/stdout.txt" "$LOG" 2>/dev/null
        finish
    fi
    n=50
    while [ ! -p "$W/ctl" ] && [ $n -gt 0 ]; do nap 0.1; n=$((n - 1)); done
}

server_running() { [ -n "$SERVERPID" ] && kill -0 $SERVERPID 2>/dev/null; }

# ctl <command>: type a command at the server's admin console
ctl()
{
    if ! server_running; then fail "console command \"$*\": the server is not running"; return; fi
    echo "$*" > "$W/ctl"
    nap 0.3
}

# flagindex <good|evil>: the number of that team's flag, from the console's status
flagindex()
{
    mark "$LOG"
    ctl status
    wait_for "$LOG" "flag " 2 > /dev/null
    since "$LOG" | sed -n "s/.*flag \([0-9]*\) ($1).*/\1/p" | tail -1
}

# ---------------------------------------------------------------- test clients

# client <name>: connect a test client and wait until it has joined
client()
{
    : > "$W/$1.cmd"
    "$CLIENT" 127.0.0.1 $PORT "$1" "$W/$1.cmd" 900 > "$W/$1.out" 2>&1 &
    CLIENTPIDS="$CLIENTPIDS $!"
    wait_for "$LOG" "join: $1 (" 10 || fail "client $1 joins the server"
}

# cmd <name> <command>: give a client a command (see tests/client/testclient.c)
cmd() { echo "$2" >> "$W/$1.cmd"; }

# cn <name>: a client's client number
cn() { sed -n "s/^\[$1\] cn \([0-9]*\).*/\1/p" "$W/$1.out" | head -1; }

# lifeseq <name>: a client's current life sequence, needed to shoot it
lifeseq()
{
    v=`sed -n "s/^\[$1\] spawnstate ls \([0-9]*\).*/\1/p" "$W/$1.out" | tail -1`
    echo ${v:-1}
}

# ---------------------------------------------------------------- finishing

stop_all()
{
    for p in $CLIENTPIDS; do kill $p 2>/dev/null; done
    CLIENTPIDS=
    if server_running; then kill $SERVERPID 2>/dev/null; wait $SERVERPID 2>/dev/null; fi
    SERVERPID=
}
trap stop_all EXIT
trap 'stop_all; exit 130' INT TERM

# finish: check the server survived, stop everything and exit with the result
finish()
{
    if [ -n "$SERVERPID" ]; then
        if server_running; then ok "the server is still running at the end"
        else fail "the server is still running at the end (it exited or crashed; see stdout.txt)"; fi
    fi
    stop_all
    echo "  $PASSES passed, $FAILS failed"
    [ $FAILS -eq 0 ]
    exit $?
}
