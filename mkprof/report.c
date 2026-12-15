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
#  include <sys/cdefs.h>
#  include <err.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hashmap.h"
#include "panic.h"
#include "report.h"
#include "vector.h"

HASHMAP_DEFINE(
	symbols, char *, char *,
	&hashmap__string_equal,
	&hashmap__string_hash,
	&hashmap__string_destroy,
	&hashmap__string_destroy);

typedef struct makefile_stats {
	const char *path;
	size_t num_loaded;
	double incl_load_time;
	double excl_load_time;
} makefile_stats;
VECTOR_DEFINE(mstats, makefile_stats, NULL);

struct report {
	HASHMAP_OF(symbols) *interned;
	VECTOR_OF(mstats) *mstats;
};

static const char *report__intern(report *rep, const char *str);
static void report__fmt_time(FILE *out, double secs);

report *report__new(void)
{
	report *rep = malloc(sizeof(*rep));
	passert(rep != NULL);
	rep->interned = hashmap__new(symbols)(HASHMAP_DEFAULT_LOAD_FACTOR);
	rep->mstats = vector__new(mstats)();
	return rep;
}

void report__free(report *rep)
{
	free(rep);
}

void
report__add_makefile(
	report *rep, const char *path,
	size_t num_loaded, double incl_load_time, double excl_load_time)
{
	makefile_stats mst = {
		.path		= report__intern(rep, path),
		.num_loaded	= num_loaded,
		.incl_load_time	= incl_load_time,
		.excl_load_time	= excl_load_time
	};
	vector__push_back(mstats)(rep->mstats, &mst);
}

void
report__output(const report *rep, const char *path)
{
	FILE *out;
	bool close_out;
	if (path == NULL || !strcmp(path, "-")) {
		out = stdout;
		close_out = false;
	}
	else {
		out = fopen(path, "w");
		if (!out)
			err(1, "Can't open `%s'", path);
		close_out = true;
	}

	fprintf(out, "# Makefile profiling report\n");
	fprintf(out, "\n");
	fprintf(out, "## The most troubled makefiles\n");
	fprintf(out, "\n");

	fprintf(out, "Overall loading time: ");
	double loading_total = 0;
	for (size_t i = 0; i < vector__size(mstats)(rep->mstats); i++) {
		loading_total += vector__get_const(mstats)(rep->mstats, i)->excl_load_time;
	}
	report__fmt_time(out, loading_total);
	fprintf(out, "\n");

	if (close_out)
		fclose(out);
}

static const char *
report__intern(report *rep, const char *str)
{
	const __typeof__(char *) *interned =
	    hashmap__get(symbols)(rep->interned, __UNCONST(&str));
	if (interned) {
		return *interned;
	}
	else {
		char *tmp = strdup(str);
		passert(tmp != NULL);
		return *hashmap__insert(symbols)(rep->interned, &tmp, &tmp);
	}
}

static void
report__fmt_time(FILE *out, double secs)
{
	bool is_first = true;
	if (secs >= 60 * 60) {
		const unsigned hrs = (unsigned)(secs / 60 / 60);
		secs -= hrs * 60 * 60;
		fprintf(out, "%udh", hrs);
		is_first = false;
	}
	if (secs >= 60) {
		const unsigned mins = (unsigned)(secs / 60);
		secs -= mins * 60;
		fprintf(out, "%s%udm", is_first ? "" : " ", mins);
		is_first = false;
	}
	fprintf(out, "%s%.1fs", is_first ? "" : " ", secs);
}
