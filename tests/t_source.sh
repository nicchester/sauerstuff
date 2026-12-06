#!/bin/sh
# The source tree itself: files that are compiled or read on Unix must have LF line
# endings. GCC 2.95.2 (PlayStation 2 Linux) doesn't see a backslash followed by CR LF as
# a line continuation, so a CRLF header breaks every multi-line macro in it. .gitattributes
# keeps checkouts LF; this catches files that got CRLF some other way.
. "`dirname "$0"`/lib.sh"

CR=`printf '\r'`
cd "$ROOT" || exit 2
bad=`find src tests dist Makefile config.mk.example server-init.cfg \
        \( -name '*.c' -o -name '*.cpp' -o -name '*.h' -o -name '*.sh' -o -name '*.cfg' \
           -o -name 'Makefile' -o -name '*.example' -o -name '*.service' -o -name '*.init' -o -name '*.xml' \) \
        -type f ! -path 'tests/build/*' 2>/dev/null | xargs grep -l "$CR" 2>/dev/null`
if [ -z "$bad" ]; then
    ok "source files, scripts and configs have LF line endings"
else
    fail "source files, scripts and configs have LF line endings"
    for f in $bad; do echo "        CRLF: $f"; done
fi

finish
