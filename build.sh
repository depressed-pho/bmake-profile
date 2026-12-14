#!/bin/sh
set -eu
: ${MAKE:=make}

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
esac
