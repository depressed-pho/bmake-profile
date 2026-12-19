#!/bin/sh
set -eu
: ${MAKE:=make}
: ${PKGSRCDIR:=/usr/pkgsrc}

${MAKE} -C make realdepend
${MAKE} -C mkprof realdepend
${MAKE} USER_CFLAGS="-O0 -g"

case "${1:-}" in
    run)
        rm -f mkprof.out
        ./make/make -p
        ./mkprof/mkprof
        ;;
    gdb)
        gdb --eval-command="run" ./mkprof/mkprof
        ;;
    pkgsrc)
        rm -f mkprof.out
        MAKE_PROF_OUTPUT="$(pwd)/mkprof.out"; export MAKE_PROF_OUTPUT
        find "$PKGSRCDIR" \( -path "$PKGSRCDIR/wip" -prune \) -o \
             -maxdepth 3 -mindepth 3 -name "Makefile" |
            while read f; do
                dir="${f%/*}"
                printf 'x:\n\t@echo ${PKGPATH:Q}' | \
                    ./make/make -p -C "$dir" -f "Makefile" -f - x
            done
        ./mkprof/mkprof
esac
