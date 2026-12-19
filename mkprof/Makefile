#	$NetBSD$

PROG=	mkprof
SRCS+=	analyzer.c
SRCS+=	hashmap.c
SRCS+=	hashset.c
SRCS+=	intern.c
SRCS+=	main.c
SRCS+=	options.c
SRCS+=	panic.c
SRCS+=	record.c
SRCS+=	report.c
SRCS+=	str.c
SRCS+=	vector.c
WARNS=	6

CFLAGS+=	-std=gnu11
LDADD+=		-lm

# This program uses the following features that might only be available
# from nbcompat:
#   * getprogname(3), setprogname(3)
#   * cdefs(3)
#
LDADD+=		-lutil

# Setting this variable to "yes" causes mkprof(1) to show a backtrace on
# panic. Depending the implementation of libexecinfo on your platform, it
# might be necessary to add -rdynamic to LDFLAGS.
USE_EXECINFO?=	yes
.if ${USE_EXECINFO:tl} == "yes"
CPPFLAGS+=	-DUSE_EXECINFO
LDADD+=		-lexecinfo
.endif

CPPFLAGS+=	${USER_CPPFLAGS}
CFLAGS+=	${USER_CFLAGS}
LDFLAGS+=	${USER_LDFLAGS}

.include <bsd.prog.mk>
