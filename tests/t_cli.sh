#!/bin/sh
# Command line and startup: -v, -h, unknown options, the repository's server-init.cfg,
# and shutting down from the console.
. "`dirname "$0"`/lib.sh"

"$SERVERBIN" -v > "$W/version.txt" 2>&1
expect "$W/version.txt" "Sauerstuff " "-v shows the name and version" 0
expect "$W/version.txt" "platform: " "-v shows the platform" 0

if "$SERVERBIN" -h > "$W/help.txt" 2>&1; then ok "-h exits successfully"; else fail "-h exits successfully"; fi
expect "$W/help.txt" "usage: " "-h shows the usage line" 0
expect "$W/help.txt" "-f<path>" "-h lists the control FIFO option" 0
"$SERVERBIN" --help > "$W/help2.txt" 2>&1
expect "$W/help2.txt" "usage: " "--help works as well" 0

# the repository's config must load from start to finish without errors; the line
# added at the end proves the whole file ran
cp "$ROOT/server-init.cfg" "$W/server-init.cfg"
echo 'rugbycooldown 777 // added by the test' >> "$W/server-init.cfg"
start_server -Zbogus
expect "$LOG" "unknown command-line option: -Zbogus" "an unknown option is reported"
mark "$LOG"
ctl "/rugbycooldown"
expect "$LOG" "rugbycooldown = 777" "server-init.cfg runs to the end"
rm -f "$LOG.mark"   # look at the whole log
expect_not "$LOG" "unknown command:" "server-init.cfg has no unknown commands" 0

# "quit" at the console shuts the server down
ctl quit
n=50
while server_running && [ $n -gt 0 ]; do nap 0.1; n=$((n - 1)); done
if server_running; then fail "\"quit\" stops the server"; else ok "\"quit\" stops the server"; SERVERPID=; fi

finish
