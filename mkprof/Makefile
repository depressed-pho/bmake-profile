#	$NetBSD$

PROG=	mkprof
SRCS+=	err.c
SRCS+=	main.c
SRCS+=	options.c
SRCS+=	record.c
WARNS=	6

CFLAGS+=	-std=gnu18
LDADD+=		-lutil

CPPFLAGS+=	${USER_CPPFLAGS}
CFLAGS+=	${USER_CFLAGS}

.include <bsd.prog.mk>
