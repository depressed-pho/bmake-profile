#	$NetBSD$

PROG=	mkprof
SRCS+=	statistics.c
SRCS+=	err.c
SRCS+=	hashmap.c
SRCS+=	main.c
SRCS+=	options.c
SRCS+=	record.c
SRCS+=	vector.c
WARNS=	6

CFLAGS+=	-std=gnu11

# Set this to "yes" to show a backtrace on panic.
USE_EXECINFO?=	yes
.if ${USE_EXECINFO:tl} == "yes"
CPPFLAGS+=	-DUSE_EXECINFO=1
LDADD+=		-lexecinfo
.endif

CPPFLAGS+=	${USER_CPPFLAGS}
CFLAGS+=	${USER_CFLAGS}
LDFLAGS+=	${USER_LDFLAGS}

.include <bsd.prog.mk>
