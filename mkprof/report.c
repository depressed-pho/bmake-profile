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
#  include <sys/cdefs.h>
#endif
#include <inttypes.h>
#include <math.h>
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
static int makefile_stats__cmp_excl_desc(const makefile_stats *a, const makefile_stats *b);
VECTOR_DEFINE(mstats, makefile_stats, NULL);

struct report {
	HASHMAP_OF(symbols) *interned;
	VECTOR_OF(mstats) *mstats;
	size_t num_procs;
	double mstats_excl_total;
	double mstats_excl_avg;
	double mstats_excl_stddev;
};

static const char *report__intern(report *rep, const char *str);
static double report__mstats_excl_total(const report *rep) __attribute__((__pure__));
static double report__mstats_excl_avg(const report *rep)  __attribute__((__pure__));
static double report__mstats_excl_stddev(const report *rep)  __attribute__((__pure__));
static void report__fmt_time(FILE *out, double secs);

report *report__new(void)
{
	report *rep = malloc(sizeof(*rep));
	passert(rep != NULL);
	rep->interned = hashmap__new(symbols)(HASHMAP_DEFAULT_LOAD_FACTOR);
	rep->mstats = vector__new(mstats)();
	rep->num_procs = 0;
	rep->mstats_excl_total = nan("");
	rep->mstats_excl_avg = nan("");
	rep->mstats_excl_stddev = nan("");
	return rep;
}

void report__free(report *rep)
{
	free(rep);
}

void report__add_process(report *rep, double _total_spent)
{
	assert(rep);
	rep->num_procs++;
}

void
report__add_makefile(
	report *rep, const char *path,
	size_t num_loaded, double incl_load_time, double excl_load_time)
{
	assert(rep);
	assert(path);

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
	assert(rep);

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
	fprintf(out, "Number of makefiles involved: %"PRIuMAX"\n",
	    (uintmax_t)vector__size(mstats)(rep->mstats));
	fprintf(out, "\n");
	fprintf(out, "Number of `make(1)` processes participated in profiling: %"PRIuMAX"\n",
	    (uintmax_t)rep->num_procs);
	fprintf(out, "\n");
	fprintf(out, "## The most troubled makefiles\n");
	fprintf(out, "\n");
	fprintf(out, "Overall loading time: ");
	report__fmt_time(out, report__mstats_excl_total(rep));
	fprintf(out, "\n");
	fprintf(out, "\n");
	fprintf(out, "The loading time includes makefile parsing, variable assignments and\n");
	fprintf(out, "expansions. It doesn't include running time of jobs. Inclusive time\n");
	fprintf(out, "means its own loading time plus any child makefiles it includes.\n");
	fprintf(out, "\n");
	vector__sort(mstats)(rep->mstats, &makefile_stats__cmp_excl_desc);
	size_t omitted_mstats = 0;
	for (size_t i = 0; i < vector__size(mstats)(rep->mstats); i++) {
		const makefile_stats *mst = vector__get_const(mstats)(rep->mstats, i);
		if (mst->excl_load_time <
		    report__mstats_excl_avg(rep) + 0.5 * report__mstats_excl_stddev(rep)) {
			/* It's too boring to show from now on. Omit these. */
			omitted_mstats++;
			continue;
		}
		fprintf(out, "* `%s`: loaded %"PRIuMAX" %s, spent ",
		    mst->path, (uintmax_t)(mst->num_loaded), mst->num_loaded == 1 ? "time" : "times");
		report__fmt_time(out, mst->incl_load_time);
		fprintf(out, " (%.1f%%) incl., ",
		    (mst->incl_load_time / report__mstats_excl_total(rep)) * 100);
		report__fmt_time(out, mst->excl_load_time);
		fprintf(out, " (%.1f%%) excl.\n",
		    (mst->excl_load_time / report__mstats_excl_total(rep)) * 100);
	}
	if (omitted_mstats > 0)
		fprintf(out, "* (%"PRIuMAX" makefiles omitted)\n", omitted_mstats);

	if (close_out)
		fclose(out);
}

static int
makefile_stats__cmp_excl_desc(const makefile_stats *a, const makefile_stats *b)
{
	if (a->excl_load_time < b->excl_load_time)
		return 1;
	else if (a->excl_load_time == b->excl_load_time)
		return 0;
	else
		return -1;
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

static double
report__mstats_excl_total(const report *rep)
{
	if (isnan(rep->mstats_excl_total)) {
		double total = 0;
		for (size_t i = 0; i < vector__size(mstats)(rep->mstats); i++) {
			total += vector__get_const(mstats)(rep->mstats, i)->excl_load_time;
		}
		((report *)__UNCONST(rep))->mstats_excl_total = total;
	}
	return rep->mstats_excl_total;
}

static double
report__mstats_excl_avg(const report *rep)
{
	if (isnan(rep->mstats_excl_avg)) {
		((report *)__UNCONST(rep))->mstats_excl_avg =
		    report__mstats_excl_total(rep) / (double)vector__size(mstats)(rep->mstats);
	}
	return rep->mstats_excl_avg;
}

static double
report__mstats_excl_stddev(const report *rep)
{
	if (isnan(rep->mstats_excl_stddev)) {
		double avg = report__mstats_excl_avg(rep);
		double dev2s = 0;
		for (size_t i = 0; i < vector__size(mstats)(rep->mstats); i++) {
			dev2s += pow(
				vector__get_const(mstats)(rep->mstats, i)->excl_load_time - avg, 2);
		}
		((report *)__UNCONST(rep))->mstats_excl_stddev =
		    sqrt(dev2s / (double)vector__size(mstats)(rep->mstats));
	}
	return rep->mstats_excl_stddev;
}

static void
report__fmt_time(FILE *out, double secs)
{
	if (secs >= 60 * 60) {
		const unsigned h = (unsigned)(secs / 60 / 60);
		secs -= h * 60 * 60;
		fprintf(out, "%uh", h);
	}
	if (secs >= 60) {
		const unsigned m = (unsigned)(secs / 60);
		secs -= m * 60;
		fprintf(out, "%um", m);
	}

	if (secs >= 1) {
		fprintf(out, "%.1fs", secs);
	}
	else if (secs >= 1.0 / 1000.0) {
		fprintf(out, "%.1fms", secs * 1000);
	}
	else {
		fprintf(out, "%.1fus", secs * 1000 * 1000);
	}
}
