This is a fork of [NetBSD
make(1)](https://cvsweb.netbsd.org/bsdweb.cgi/src/usr.bin/make/) with an
additional capability of profiling makefiles.

Maybe this will be merged back to NetBSD `make(1)`. Or maybe not.

# How to build

If you are on NetBSD, just run `make`, and copy `make/make` and
`mkprof/mkprof` to somewhere in your `PATH`.

Otherwise, install the portable
[bmake](http://www.crufty.net/help/sjg/bmake.html), run `bmake`, and copy
`make/make` and `mkprof/mkprof`.

# How to use

It is like `gcc -pg` and `gprof`. The `make(1)` command has an additional
option `-p`. When the option `-p` is given, `make(1)` profiles makefiles it
loads, and writes profiling data to a file named `mkprof.out`. The file
will be created in `.OBJDIR`, which is the current directory by default.

Then run `mkprof(1)`. It reads the `mkprof.out` in the current directory,
and writes a profiling report to `stdout`.

When `-p` is in effect, recursively spawned `make(1)` processes will all
collect profiling data and writes them to the same `mkprof.out`. Similarly,
all processes spawned by `make -j` will write data to the same `mkprof.out`
concurrently. As a consequence of this behavior, separate invocations of
`make -p` will not replace an existing `mkprof.out`, but only appends data
to it. So you will need to remove the file before running `make -p` again.
