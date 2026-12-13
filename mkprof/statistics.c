/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#if defined(HAVE_NBCOMPAT_H)
#  include <nbcompat/config.h>
#  include <nbcompat/cdefs.h>
#  include <nbcompat/err.h>
#else
#  include <err.h>
#endif
#include <stdlib.h>

#include "fasthash.h"
#include "hashmap.h"
#include "panic.h"
#include "statistics.h"
#include "vector.h"

VECTOR_DEFINE(makefiles, char *, &free);

typedef struct makefile_stats {
} makefile_stats;

static void makefile_stats__init(makefile_stats *msg);
static void makefile_stats__destroy(makefile_stats *mst);

HASHMAP_DEFINE(
	makefiles, char *, makefile_stats,
	&hashmap__string_equal,
	&hashmap__string_hash,
	&free,
	&makefile_stats__destroy);

struct statistics {
	VECTOR_OF(makefiles) *mkstack;
	HASHMAP_OF(makefiles) *mkmap;
};

static void statistics__got_begin_file(statistics *st, record *r);
static void statistics__got_end_file(statistics *st, record *r);

statistics *statistics__new(record_reader* rr)
{
	statistics *st = malloc(sizeof(*st));
	st->mkstack = vector__new(makefiles)();
	st->mkmap = hashmap__new(makefiles)(HASHMAP_DEFAULT_LOAD_FACTOR);

	record* r;
	while ((r = record_reader__next(rr)) != NULL) {
		switch (record__get_type(r)) {
		case RT_BEGIN_FILE:
			statistics__got_begin_file(st, r);
			break;
		case RT_END_FILE:
			statistics__got_end_file(st, r);
			break;
		default:
			//panic("Unknown record type: %d", record__get_type(r));
		}
		record__free(r);
	}

	if (vector__size(makefiles)(st->mkstack) > 0) {
		errx(1, "Unpaired RT_BEGIN_FILE in `%s': possibly a truncated file",
		    record_reader__file_path(rr));
	}

	record_reader__free(rr);
	return st;
}

void statistics__free(statistics *st)
{
	vector__free(makefiles)(st->mkstack);
	hashmap__free(makefiles)(st->mkmap);
	free(st);
}

static void
statistics__got_begin_file(statistics *st, record *r)
{
	const char *path = r->data.begin_file.path;
	char *tmp = strdup(path);
	vector__push_back(makefiles)(st->mkstack, &tmp);
	if (!hashmap__contains(makefiles)(st->mkmap, &tmp)) {
		tmp = strdup(path);
		makefile_stats mst;
		makefile_stats__init(&mst);
		hashmap__insert(makefiles)(st->mkmap, &tmp, &mst);
	}
}

static void
statistics__got_end_file(statistics *st, record *r)
{
	vector__pop_back(makefiles)(st->mkstack);
}

static void makefile_stats__init(makefile_stats *msg)
{
}

static void makefile_stats__destroy(makefile_stats *mst)
{
}
