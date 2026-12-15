#	$NetBSD$

PROG=	mkprof
SRCS+=	analyzer.c
SRCS+=	hashmap.c
SRCS+=	main.c
SRCS+=	options.c
SRCS+=	panic.c
SRCS+=	record.c
SRCS+=	report.c
SRCS+=	vector.c
WARNS=	6

CFLAGS+=	-std=gnu11

# This program uses the following features that might only be available
# from nbcompat:
#   * getprogname(3), setprogname(3)
#   * cdefs(3)
#
LDADD+=		-lutil

# This program uses libexecinfo to show a backtrace on panic. Depending the
# implementation of libexecinfo on your platform, it might be necessary to
# add -rdynamic to LDFLAGS.
LDADD+=		-lexecinfo

CPPFLAGS+=	${USER_CPPFLAGS}
CFLAGS+=	${USER_CFLAGS}
LDFLAGS+=	${USER_LDFLAGS}

.include <bsd.prog.mk>
