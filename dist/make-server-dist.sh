#!/bin/sh
# make-server-dist.sh: (modified) package the Sauerstuff server for copying to another machine.
#
# Run by "make server-dist" from the repository root, or by hand:
#     sh dist/make-server-dist.sh bin_unix/sauerstuff
#
# Produces dist/out/sauerstuff-<os>-<arch>.tar.gz containing the stripped
# binary, server-init.cfg, README.md, the example service files and, if the
# game data is present, only the map files (packages/**/*.ogz) the server reads.
# Textures, models and sounds are never needed by the server and are left out.
#
#     DIST_MAPS="complex douze ot" make server-dist    only these maps
#     DIST_MAPS=none make server-dist                  no maps
#
# Sticks to the old Bourne shell (backticks, no $(...)) so it also runs on Solaris 10.

BIN=${1:-bin_unix/sauerstuff}
HERE=`dirname "$0"`
ROOT=`cd "$HERE/.." && pwd`

if [ ! -f "$BIN" ]; then
    echo "make-server-dist: $BIN not found, build it first with: make server" >&2
    exit 1
fi

OS=`uname -s | tr '[A-Z]' '[a-z]'`
ARCH=`uname -m | tr '[A-Z]' '[a-z]'`
NAME="sauerstuff-$OS-$ARCH"
OUT="$ROOT/dist/out"
STAGE="$OUT/$NAME"

rm -rf "$STAGE" "$OUT/$NAME.tar.gz"
mkdir -p "$STAGE/examples" || exit 1

cp "$BIN" "$STAGE/sauerstuff" || exit 1
strip "$STAGE/sauerstuff" 2>/dev/null || echo "make-server-dist: strip not available, binary left unstripped"
cp "$ROOT/server-init.cfg" "$STAGE/" || exit 1
[ -f "$ROOT/README.md" ] && cp "$ROOT/README.md" "$STAGE/"
for f in sauerstuff.service sauerstuff.init sauerstuff.xml; do
    [ -f "$ROOT/dist/$f" ] && cp "$ROOT/dist/$f" "$STAGE/examples/"
done

# DIST_MAPS limits which maps are packed: "none", or a list of map names such as
# "complex douze ot". All 300+ maps come to roughly 500 MB, so a small server is
# better off with just the maps in its rotation.
MAPS=0
if [ -d "$ROOT/packages" ] && [ "$DIST_MAPS" != "none" ]; then
    for map in `cd "$ROOT" && find packages -name '*.ogz' -type f`; do
        if [ -n "$DIST_MAPS" ]; then
            base=`basename $map .ogz`
            case " $DIST_MAPS " in *" $base "*) ;; *) continue ;; esac
        fi
        mkdir -p "$STAGE/`dirname $map`"
        cp "$ROOT/$map" "$STAGE/$map"
        MAPS=`expr $MAPS + 1`
    done
fi
if [ "$MAPS" -eq 0 ]; then
    echo "make-server-dist: no maps found in $ROOT/packages; the server will take item"
    echo "                  positions from players' copies and cannot detect modified maps."
fi

# plain tar + gzip: Solaris 10 tar has no z flag
(cd "$OUT" && tar cf - "$NAME" | gzip -9 > "$NAME.tar.gz") || exit 1
rm -rf "$STAGE"
SIZE=`du -k "$OUT/$NAME.tar.gz" | cut -f1`
echo "make-server-dist: wrote dist/out/$NAME.tar.gz (${SIZE} KB, $MAPS maps)"
