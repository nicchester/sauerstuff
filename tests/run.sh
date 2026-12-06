#!/bin/sh
# run.sh: build Sauerstuff and the test client, then run the server tests.
#
#   sh tests/run.sh                  run every test (also: make test)
#   sh tests/run.sh rugby events     run only the tests whose names contain these words
#   SERVERBIN=path sh tests/run.sh   test an existing server binary instead of building one
#
# Each test starts its own server on port 28795 (TESTPORT changes it) and drives it with
# scripted clients and the admin console. Needs a Unix-like system (the console is
# reached through the server's control FIFO), a C and a C++ compiler, and for most
# tests the maps hallo and urban_c in packages/base. Output of each test is kept in
# tests/build/work/<test>/.

cd "`dirname "$0"`/.." || exit 1
ROOT=`pwd`
BUILD=$ROOT/tests/build
mkdir -p "$BUILD" || exit 1

# ---- the server
if [ -z "${SERVERBIN:-}" ]; then
    echo "building the server (log: tests/build/make.log)"
    if ! make server > "$BUILD/make.log" 2>&1; then
        echo "the server build failed:"; tail -20 "$BUILD/make.log"; exit 1
    fi
    SERVERBIN=$ROOT/bin_unix/sauerstuff
else
    # the test client still needs ENet
    make libenet > "$BUILD/make.log" 2>&1 || { echo "building ENet failed:"; tail -20 "$BUILD/make.log"; exit 1; }
fi
case "$SERVERBIN" in /*) ;; *) SERVERBIN=$ROOT/$SERVERBIN ;; esac
[ -x "$SERVERBIN" ] || { echo "no server binary at $SERVERBIN"; exit 1; }

# ---- the test client, with protocol numbers taken from the server's game.h
echo "building the test client"
CC=${CC:-cc}
CXX=${CXX:-g++}
if ! $CXX -DSTANDALONE -Isrc/shared -Isrc/engine -Isrc/fpsgame -Isrc/enet/include \
        tests/client/genids.cpp -o "$BUILD/genids" > "$BUILD/client.log" 2>&1 \
    || ! "$BUILD/genids" > "$BUILD/ids.h" \
    || ! $CC -O1 -Isrc/enet/include -I"$BUILD" tests/client/testclient.c src/enet/libenet.a \
        ${NET_LIBS:-} -o "$BUILD/testclient" >> "$BUILD/client.log" 2>&1; then
    echo "building the test client failed:"; cat "$BUILD/client.log"; exit 1
fi
CLIENT=$BUILD/testclient

# a package directory with nothing but the maps (see tests/lib.sh)
rm -rf "$BUILD/maps"
mkdir -p "$BUILD/maps"
[ -d "$ROOT/packages" ] && ln -s "$ROOT/packages" "$BUILD/maps/packages"

export ROOT BUILD SERVERBIN CLIENT
"$SERVERBIN" -v | head -3

# ---- the tests
total=0; passed=0; skipped=""; failed=""
for t in tests/t_*.sh; do
    name=`basename "$t" .sh`
    name=${name#t_}
    if [ $# -gt 0 ]; then
        match=0
        for word in "$@"; do case "$name" in *"$word"*) match=1 ;; esac; done
        [ $match = 1 ] || continue
    fi
    echo
    echo "== $name"
    total=$((total + 1))
    sh "$t"
    case $? in
        0) passed=$((passed + 1)) ;;
        77) skipped="$skipped $name" ;;
        *) failed="$failed $name" ;;
    esac
done

echo
[ $total -eq 0 ] && { echo "no tests matched: $*"; exit 1; }
echo "$passed of $total tests passed"
[ -n "$skipped" ] && echo "skipped:$skipped"
if [ -n "$failed" ]; then
    echo "FAILED:$failed (details in tests/build/work/)"
    exit 1
fi
exit 0
